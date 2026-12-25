// The two-process check (unity/tests/demo.mjs --only two, mixed, refused): two machines play one match as two people
// would. A built player started with `-demo-check host` hosts through the panel's Host; with `-demo-check join` it
// joins through the panel's Join. In the editor a PlayMode test starts it (Begin, Tests/Mixed): the editor's debug
// build and a player's release are one simulation, so either hosts and the other joins. Both check what a person would
// see: two bodies, the host's the first (Blue) and the joiner's the second (Red), the joiner's keys moving its body on
// both machines, and the world of each tick the joiner verified hashing as the host's. It does nothing in a player
// started without -demo-check.
//
// `refuse` and `refused` are two builds that differ (the editor's game edited, the player not built again): the one
// that hosts (refuse) turns the other's Join away, says so once in its Console and plays on; the joiner (refused) is
// left out of the match, and its panel says which part of the simulation differs and what to do
//
// The two sides talk through two files the environment names (DEMO_OUT, which this side writes, and DEMO_PEER, the
// other's), a line at a time; the host's port is DEMO_PORT. Whatever goes wrong is one line, "failed: <why>", and the
// player ends with 3.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;

public sealed class DemoCheck : MonoBehaviour
{
    const float Patience = 240; // Seconds this side waits for the other, which may still be starting

    // What a host says in its Console when it turns away a join of another build, once a joiner, as a warning
    // (purr/host.h, purr/embed.h's PURR_EMBED_LOG_NOTICE)
    public const string RefusedLine = "purr: a join was refused: the joiner's build of the game is not this one";

    // ...and what the joiner reads, when the code is what differs
    public const string CodeDiffers = "Different simulation: the host's game (its simulated code, scenes or settings) is not this " +
                                      "machine's. Build both from the same sources.";

    static readonly string[] Roles = { "host", "join", "refuse", "refused" };

    string output, peer, port, role;
    bool hosts => role == "host" || role == "refuse";
    int refusalsSaid, refusalsAsOther;
    PurrRunner runner;
    Hud found;
    UDPTransport udp;

    // The scene's panel, found again once the one found before is gone: the arena's scene is the match's, and joining
    // another match shows it in a new instance of the scene (the old instance goes some frames after the new one came)
    Hud hud => found != null ? found : (found = FindAnyObjectByType<Hud>());
    bool holding, over;

    // Whether it has ended, and why it failed (null: it passed), for a PlayMode test to read
    public bool Over => over;
    public string Failure { get; private set; }

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    static void FromCommandLine()
    {
        var args = Environment.GetCommandLineArgs();
        var at = Array.IndexOf(args, "-demo-check");
        if (Application.isEditor || at < 0) return;
        Begin(at + 1 < args.Length ? args[at + 1] : "");
    }

    // This side of the check (`role`: host, join, refuse or refused), its files and port as the environment names them
    // (DEMO_OUT, DEMO_PEER, DEMO_PORT)
    public static DemoCheck Begin(string role)
    {
        var made = new GameObject("Demo check");
        DontDestroyOnLoad(made);
        var check = made.AddComponent<DemoCheck>();
        check.role = role;
        check.output = Environment.GetEnvironmentVariable("DEMO_OUT") ?? "";
        check.peer = Environment.GetEnvironmentVariable("DEMO_PEER") ?? "";
        check.port = Environment.GetEnvironmentVariable("DEMO_PORT") ?? "";
        return check;
    }

    void Start()
    {
        if (Array.IndexOf(Roles, role) < 0 || output.Length == 0 || peer.Length == 0 || (hosts && port.Length == 0))
        {
            Failure = Array.IndexOf(Roles, role) < 0
                ? $"-demo-check takes host, join, refuse or refused, and it was given \"{role}\""
                : "DEMO_OUT and DEMO_PEER name the two sides' files, and DEMO_PORT the host's port, and this side was started without them";
            over = true;
            Debug.LogError("Demo check: " + Failure);
            Application.Quit(3);
            return;
        }
        File.WriteAllText(output, "");
        Application.logMessageReceived += Heard;
        StartCoroutine(Guarded(role == "host" ? Hosts() : role == "join" ? Joins() : role == "refuse" ? Refuses() : Refused()));
    }

    void OnDestroy() => Application.logMessageReceived -= Heard;

    // The Console's lines: the host's word that it refused a join, a warning (an error is counted apart, and fails)
    void Heard(string line, string stack, LogType type)
    {
        if (line != RefusedLine) return;
        if (type == LogType.Warning) refusalsSaid++;
        else refusalsAsOther++;
    }

    void Write(string line) => File.AppendAllText(output, line + "\n");

    // Every line of the other side's that begins with `key`, what follows the key in each
    List<string> PeerAll(string key)
    {
        var all = new List<string>();
        try
        {
            using var stream = new FileStream(peer, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            using var reader = new StreamReader(stream);
            foreach (var line in reader.ReadToEnd().Split('\n'))
            {
                if (line.StartsWith("failed: ", StringComparison.Ordinal)) throw new Wrong("the other side " + line);
                if (line == key) all.Add("");
                else if (line.StartsWith(key + " ", StringComparison.Ordinal)) all.Add(line.Substring(key.Length + 1).Trim());
            }
        }
        catch (IOException)
        {
            // Not written yet, or being written now
        }
        return all;
    }

    // The first such line, or null for none yet
    string Peer(string key)
    {
        var all = PeerAll(key);
        return all.Count > 0 ? all[0] : null;
    }

    sealed class Wrong : Exception
    {
        public Wrong(string why) : base(why) { }
    }

    static void Check(bool holds, string what)
    {
        if (!holds) throw new Wrong(what);
    }

    IEnumerator Until(Func<bool> done, float seconds, string what) => Until(done, seconds, () => what);

    // ...with what it waited for said as it gave up, so that it says how things were then; a failure the other
    // side wrote meanwhile ends it
    IEnumerator Until(Func<bool> done, float seconds, Func<string> what)
    {
        var from = Time.realtimeSinceStartup;
        var looked = from;
        while (!done())
        {
            if (Time.realtimeSinceStartup - from > seconds) throw new Wrong($"waited {seconds} seconds for {what()}");
            if (Time.realtimeSinceStartup - looked > 0.5f)
            {
                PeerAll("failed:");
                looked = Time.realtimeSinceStartup;
            }
            yield return null;
        }
    }

    static IEnumerator Seconds(float seconds)
    {
        var from = Time.realtimeSinceStartup;
        while (Time.realtimeSinceStartup - from < seconds) yield return null;
    }

    void Hold(ref PurrEmbedInput input)
    {
        if (holding) input.Hold("w");
    }

    static List<Player> Bodies()
    {
        var shown = new List<Player>();
        foreach (var player in SceneObjects.All<Player>())
        {
            if (player.TryGetComponent<PurrEntity>(out var view) && view.showing) shown.Add(player);
        }
        return shown;
    }

    // What the panel says, and every body as it is now, shown or not
    string Panel()
    {
        var said = new StringBuilder($"it says \"{hud.Scores.Replace("\n", "; ")}\" ({(hud == null ? "destroyed" : hud.isActiveAndEnabled ? "running" : "asleep")}, " +
                                     $"{SceneObjects.All<Hud>().Length} panel(s)) at frame {Time.frameCount}; the bodies:");
        foreach (var player in SceneObjects.All<Player>(inactive: true))
        {
            var view = player.GetComponent<PurrEntity>();
            said.Append($" {player.name} number {player.number}, isOwner {player.isOwner}, {player.score} points, {player.hp} hp, " +
                        $"{(player.gameObject.activeInHierarchy ? "active" : "inactive")}, {(view == null ? "no view" : view.showing ? "showing" : "not showing")};");
        }
        return said.ToString();
    }

    // The session as the runner and PurrNet have it now
    string Said()
    {
        var status = runner.status;
        return $"the panel says \"{(hud == null ? "(there is no panel)" : hud.Status)}\"; the runner is {runner.state}, server {status.server}, open {status.open}, player {status.player}, " +
               $"reason {status.reason}, room \"{runner.room}\", message \"{runner.message}\"; {Bodies().Count} bodies shown; " +
               $"PurrNet's client is {udp.clientState}, its socket at \"{LoopbackTransport.Bound(udp, false)}\", its server's at \"{LoopbackTransport.Bound(udp, true)}\"";
    }

    // Both sides: the scene's game runs on the arena's transport, keeping the ticks the two compare, and plays
    // this machine's own match, as a person sees it before pressing Host or Join
    IEnumerator Begins()
    {
        yield return Until(() => (runner = FindAnyObjectByType<PurrRunner>()) != null && runner.running, 60, "the scene's runner to start the game");
        Check(hud != null, "the scene has its panel");
        udp = FindAnyObjectByType<UDPTransport>();
        Check(udp != null && runner.network is LoopbackTransport, $"the runner's network is the arena's LoopbackTransport on PurrNet's UDP Transport: it is {(runner.network == null ? "none" : runner.network.GetType().Name)}");
        // A player keeps no ticks unless its game asks: this one hashes the worlds of the ticks the two sides compare
        runner.timeTravel = PurrTimeTravel.EditorAndPlayers;
        runner.keepSeconds = 300;
        runner.KeepTicks();
        yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server != 0, 60, () => "this machine's own match to start: " + Said());
    }

    // Host, as a person presses it, on the port the test was given (a person's is the Server Port, 5000), and say where
    IEnumerator Opens()
    {
        yield return Begins();
        udp.serverPort = ushort.Parse(port, CultureInfo.InvariantCulture);
        hud.Host();
        yield return Until(() => runner.status.server != 0 && runner.status.open != 0 && runner.room.Length > 0, 30, () => "the match to be open: " + Said());
        var bound = LoopbackTransport.Bound(udp, true);
        Check(bound == "127.0.0.1:" + port, $"the host listens on 127.0.0.1 and nowhere else: {bound}");
        Check(hud.Status.Contains("Hosting. Others join with 127.0.0.1:" + port), $"the panel says where to join: {hud.Status}");
        Write("room " + runner.room);
    }

    IEnumerator Hosts()
    {
        yield return Opens();

        // The other joins: two bodies, the host's (Blue) its own, the joiner's (Red) not
        Player mine = null, theirs = null;
        yield return Until(() =>
        {
            var bodies = Bodies();
            mine = bodies.Find(body => body.isOwner);
            theirs = bodies.Find(body => !body.isOwner);
            return bodies.Count == 2 && mine != null && theirs != null;
        }, Patience, () => "the other player to join and its body to be shown: " + Said());
        Check(mine.number == 0 && theirs.number == 1, $"the host's body is the first (Blue) and the joiner's the second (Red): {mine.number} and {theirs.number}");
        yield return Until(() => hud.Scores.Contains("Blue (you): 0 points") && hud.Scores.Contains("Red: 0 points"), 5, () => "the panel to count both players: " + Panel());
        Write("players 2");

        // The joiner's W moves its body here too
        yield return Until(() => Peer("moved") != null, 60, "the joiner to move its body");
        var home = theirs.home;
        yield return Until(() => theirs.transform.position.z - home.z > 2, 10, () => $"the joiner's body to go up the arena here too: it is at {theirs.transform.position}, from {home}");
        Write("seen");

        // Restart, the panel's button: the arena's [Command] loads the scene again on both machines at one tick
        // (SceneManager.LoadScene of the active scene), and each player joins the new arena, which gives them a body in
        // their corner again: the joiner's moved one goes with the old arena
        var beforePanel = hud;
        hud.Restart();
        yield return Restarted(beforePanel);
        Write("restarted");
        yield return Until(() => Peer("restarted seen") != null, 60, "the joiner to see the restart");

        // The worlds of the ticks the joiner verified, each hashed here as there
        yield return Until(() => Peer("hashed") != null, Patience, "the joiner to hash its last verified ticks");
        Check(runner.Pause(), $"time travel pauses what's shown to show kept ticks: {runner.travel.state}");
        var same = 0;
        uint first = 0, last = 0;
        foreach (var line in PeerAll("hash"))
        {
            var parts = line.Split(' ');
            var tick = uint.Parse(parts[0], CultureInfo.InvariantCulture);
            var theirsHash = ulong.Parse(parts[1], NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            Check(runner.ShowTick(tick), $"tick {tick} is kept here ({runner.travel.kept} to {runner.travel.last})");
            Check(runner.travel.hash == theirsHash, $"tick {tick}'s world hashes the same on both machines: {theirsHash:x16} there, {runner.travel.hash:x16} here");
            if (same == 0) first = tick;
            last = tick;
            same++;
        }
        Check(runner.Resume(), "what's shown goes on from where it was paused");
        Check(same >= 20, $"the joiner hashed its last verified ticks: {same} of them");
        Write($"same {same} from {first} to {last}");

        // The joiner leaves through its panel: its body goes here
        yield return Until(() => Bodies().Count == 1, 60, () => "the joiner's body to go when it leaves: " + Said());
        Write("left");
        yield return Until(() => Peer("done") != null, 30, "the joiner to end");
    }

    // After a Restart: one arena and one panel (the old ones went with the old copy of the scene, `before` among them),
    // two bodies, each its player's own in its corner (Blue's, the host's, the first): the one moved up the arena is
    // back where it began, a body of the new arena's (an object the pool gives out again may be the old one's)
    IEnumerator Restarted(Hud before)
    {
        yield return Until(() =>
        {
            if (before != null || SceneObjects.All<Hud>().Length != 1 || SceneObjects.All<Arena>().Length != 1) return false;
            var bodies = Bodies();
            if (bodies.Count != 2) return false;
            foreach (var body in bodies)
            {
                if ((body.transform.position - body.home).magnitude > 0.05f) return false;
            }
            return bodies.Exists(body => body.number == 0) && bodies.Exists(body => body.number == 1);
        }, 30, () => "the restart to show one arena, one panel and two bodies in their corners: " + Panel());
        var mine = Bodies().Find(body => body.isOwner);
        Check(mine != null && mine.number == (hosts ? 0 : 1), $"this machine's body is its own, the {(hosts ? "first" : "second")} again: " + Panel());
        yield return Until(() => hud.Scores.Contains(hosts ? "Blue (you): 0 points" : "Red (you): 0 points"), 5, () => "the new panel to count both players: " + Panel());
    }

    IEnumerator Joins()
    {
#if !UNITY_EDITOR
        QualitySettings.vSyncCount = 0;
        Application.targetFrameRate = -1;
#endif
        yield return Begins();
        runner.editInput += Hold;
        string room = null;
        yield return Until(() => (room = Peer("room")) != null, Patience, "the other player to host and say its room");
        var before = hud;
        hud.address = room;
        hud.Join(); // The panel's Join, as a person presses it
        yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, () => $"to be in the match at {room}: " + Said());
        var bound = LoopbackTransport.Bound(udp, false);
        Check(bound.StartsWith("127.0.0.1:", StringComparison.Ordinal) && !bound.Contains(" and "), $"its socket is on 127.0.0.1 and nowhere else: {bound}");

        // Two bodies: the host's (Blue) and its own (Red), which it owns and the host's it doesn't
        Player mine = null, theirs = null;
        yield return Until(() =>
        {
            var bodies = Bodies();
            mine = bodies.Find(body => body.isOwner);
            theirs = bodies.Find(body => !body.isOwner);
            return bodies.Count == 2 && mine != null && theirs != null;
        }, 60, () => "the match's world to show two bodies, one of them this machine's: " + Said());
        Check(mine.number == 1 && theirs.number == 0, $"its body is the second to join (Red) and the host's the first: {mine.number} and {theirs.number}");
        // The scene it played alone in goes (Unity's == says its panel was destroyed): a Join shows the joined match in
        // a new instance of the scene, as PurrRunner's scenesKept says. The new panel still has the address typed.
        yield return Until(() => before == null && SceneObjects.All<Hud>().Length == 1, 10,
            () => "the scene it played alone in to go, as a Join shows the joined match in a new instance of it: " + Panel());
        Check(hud.address == room, $"the panel still has the address it joined: {hud.address}");
        yield return Until(() => hud.Scores.Contains("Blue: 0 points") && hud.Scores.Contains("Red (you): 0 points"), 5, () => "its panel to count both players: " + Panel());
        Write($"players 2 mine {mine.number}");

        // W, held for a second: its body goes up the arena, here and on the host
        var home = mine.home;
        holding = true;
        yield return Seconds(1);
        holding = false;
        Check(mine.transform.position.z - home.z > 2, $"W moved its body up: it is at {mine.transform.position}, from {home}");
        var joinedMatch = runner.status.match;
        var panel = hud; // Before the host's Restart, which takes it with the old copy of the scene
        Write($"moved {mine.transform.position.z.ToString(CultureInfo.InvariantCulture)}");
        yield return Until(() => Peer("seen") != null, 60, "the host to see its body move");

        // The host's Restart: the arena again here too, a new panel, and its body back in its corner
        yield return Until(() => Peer("restarted") != null, 60, "the host to restart the arena");
        yield return Restarted(panel);
        var restartedAt = Time.frameCount;
        Write("restarted seen");

        // The match goes on: ticks the server confirmed, each checked against its hash as it came
        var from = runner.status.verifiedTick;
        yield return Until(() => runner.status.verifiedTick >= from + 150, 120, "150 more ticks to be verified");
        Check(Time.frameCount > restartedAt && runner.status.match == joinedMatch && runner.state == PurrSessionState.Connected,
            $"the joiner kept running in match {joinedMatch} after restart, frames {restartedAt} to {Time.frameCount}: {Said()}");
        Write($"restart frames {restartedAt} to {Time.frameCount} match {joinedMatch}");
        Check(runner.status.resyncs == 0, $"no tick the server confirmed came out otherwise here: {runner.status.resyncs} resyncs");
        Check(runner.status.worldResends == 0, $"this player kept up with the match: {runner.status.worldResends} world resends");

        // The worlds of its last verified ticks, hashed for the host to compare with its own
        Check(runner.Pause(), $"time travel pauses what's shown to show kept ticks: {runner.travel.state}");
        var travel = runner.travel;
        var count = 0;
        for (var tick = travel.last >= travel.kept + 39 ? travel.last - 39 : travel.kept; tick <= travel.last; tick++)
        {
            Check(runner.ShowTick(tick), $"tick {tick} of {travel.kept} to {travel.last} shows");
            Write($"hash {tick} {runner.travel.hash:x16}");
            count++;
        }
        Check(runner.Resume(), "what's shown goes on from where it was paused");
        Check(count >= 20, $"its last verified ticks were kept: {count} of them");
        Write("hashed");
        yield return Until(() => Peer("same") != null, 60, "the host to compare the hashes");

        // It leaves through the panel: the host sees its body go
        hud.Leave();
        yield return Until(() => runner.state != PurrSessionState.Connected || runner.status.server != 0, 15, () => "to be out of the host's match: " + Said());
        yield return Until(() => Peer("left") != null, 60, "the host to see this player leave");
    }

    // The other's build is another: its Join is turned away, this machine says so once in its Console, and its match
    // goes on, open, with its one body
    IEnumerator Refuses()
    {
        yield return Opens();
        yield return Until(() => Peer("refused") != null, Patience, () => "the other player to be turned away: " + Said());
        yield return Until(() => refusalsSaid + refusalsAsOther > 0, 10, () => $"this machine to say in its Console that it refused a join (\"{RefusedLine}\"): " + Said());
        yield return Seconds(2); // The joiner's HELLOs, sent again until the refusal came, are one join
        Check(refusalsAsOther == 0, $"it said so as a warning, never as an error or a log: {refusalsAsOther} times otherwise");
        Check(refusalsSaid == 1, $"it said so once: {refusalsSaid} times");
        Check(runner.state == PurrSessionState.Connected && runner.status.server != 0 && runner.status.open != 0, "its match goes on, open: " + Said());
        Check(Bodies().Count == 1 && hud.Status.Contains("Hosting."), "nobody joined it: " + Said());
        Write("said once");
        yield return Until(() => Peer("done") != null, 30, "the other player to end");
    }

    // This machine's build is another than the host's: its Join is turned away, and the panel says which part differs
    // and what to do, the whole sentence
    IEnumerator Refused()
    {
        yield return Begins();
        string room = null;
        yield return Until(() => (room = Peer("room")) != null, Patience, "the other player to host and say its room");
        hud.address = room;
        hud.Join(); // The panel's Join, as a person presses it
        yield return Until(() => runner.state == PurrSessionState.Offline, 60, () => $"the host at {room} to turn this build away: " + Said());
        Check(runner.status.reason == (uint)PurrDisconnect.WrongBuild, $"the host refused it: " + Said());
        Check(runner.message == CodeDiffers, $"the runner has the whole sentence, \"{CodeDiffers}\": " + Said());
        yield return Until(() => hud != null && hud.Status == CodeDiffers, 10, () => "the panel to say it: " + Said());
        Write("refused " + hud.Status);
        yield return Until(() => Peer("said once") != null, 60, "the host to say once that it refused the join");
    }

    // Runs `all` a frame at a time and hears what it throws: Unity's own coroutines would log it and go on
    IEnumerator Guarded(IEnumerator all)
    {
        var stack = new Stack<IEnumerator>();
        stack.Push(all);
        while (!over && stack.Count > 0)
        {
            var top = stack.Peek();
            bool more;
            try
            {
                more = top.MoveNext();
            }
            catch (Exception error)
            {
                Fail(error is Wrong ? error.Message : error.ToString());
                yield break;
            }
            if (!more)
            {
                stack.Pop();
                continue;
            }
            // A routine of its own (Begins, Until, Seconds): run through the same guard
            if (top.Current is IEnumerator inner) stack.Push(inner);
            else yield return top.Current;
        }
        if (over) yield break;
        Write("done");
        over = true;
        Application.Quit(0);
    }

    void Fail(string why)
    {
        if (over) return;
        over = true;
        why = why.Replace("\r", "").Replace("\n", " | ");
        Failure = why;
        Debug.LogError("Demo check: " + why);
        try
        {
            Write("failed: " + why);
        }
        catch (IOException)
        {
            // The log has it
        }
        Application.Quit(3);
    }
}
