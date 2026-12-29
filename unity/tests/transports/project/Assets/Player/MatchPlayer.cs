// A built player's part in a match on PurrNet's UDP Transport: what one editor does in TwoEditorsTests.cs (HostsAMatch
// or JoinsIt), done by a player started with -purr-match host or -purr-match client, with no test framework in it.
// It reads the same environment (PURR_MATCH_PORT, PURR_MATCH_OUT, PURR_MATCH_PEER) and writes and reads the same
// lines, so the other side of its match is another player or an editor running the test of the other role, and
// neither knows which. unity/tests/transports.mjs starts both and reads what they wrote.
//
// Plain C# in a runtime assembly, as a game's own code is: what a player's build strips or can't compile ahead of
// time (IL2CPP, managed stripping at its highest) of PurrNet's transport, of the package's adapter to it or of what
// reads the game's simulated classes fails here, in words.
//
// Whatever goes wrong is one line, "failed: <why>", in the file this player writes and in its log, and the player
// ends with 3; a match played through ends "done" and 0. The sockets are on 127.0.0.1 and nowhere else
// (LoopbackMatchTransport), which the player checks of its own.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using Identities;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace MatchTransportTests
{
    public sealed class MatchPlayer : MonoBehaviour
    {
        const string Arena = "Assets/Scenes/Arena.unity";
        const float Patience = 240;      // Seconds one side waits for the other, which may still be starting
        const float LimitSeconds = 600;  // ...and the whole match at the most

        string role, output, peer, seen;
        ushort port;
        UDPTransport udp;
        LoopbackMatchTransport carrier;
        PurrRunner runner;
        float started;
        bool over;
        readonly List<string> said = new List<string>();

        ITransport Net => udp.transport;

        // Before the first scene, so the match's network is there as the runner starts, as a game's own is that
        // keeps it on an object of its first scene: PurrNet's UDP Transport and the Match Transport beside it
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.BeforeSceneLoad)]
        static void FromCommandLine()
        {
            if (Application.isEditor) return;
            var args = Environment.GetCommandLineArgs();
            var at = Array.IndexOf(args, "-purr-match");
            if (at < 0 || at + 1 >= args.Length) return;
            var made = new GameObject("Match player");
            DontDestroyOnLoad(made);
            var player = made.AddComponent<MatchPlayer>();
            player.role = args[at + 1];
            player.output = Environment.GetEnvironmentVariable("PURR_MATCH_OUT") ?? "";
            player.peer = Environment.GetEnvironmentVariable("PURR_MATCH_PEER") ?? "";
            player.seen = Environment.GetEnvironmentVariable("PURR_MATCH_SEEN") ?? "";
            ushort.TryParse(Environment.GetEnvironmentVariable("PURR_MATCH_PORT"), NumberStyles.None, CultureInfo.InvariantCulture, out player.port);
            player.udp = made.AddComponent<UDPTransport>();
            if (player.role == "host") player.udp.serverPort = player.port;
            player.carrier = made.AddComponent<LoopbackMatchTransport>();
        }

        void Start()
        {
            started = Time.realtimeSinceStartup;
            Application.logMessageReceived += Heard;
            if (output.Length == 0 || peer.Length == 0)
            {
                Fail("PURR_MATCH_OUT and PURR_MATCH_PEER name the two sides' files, and this player was started without them");
                return;
            }
            File.WriteAllText(output, "");
            if (role != "host" && role != "client")
            {
                Fail($"-purr-match {role} isn't host or client");
                return;
            }
            DoorAuth.name = role; // The two builds share the same door word but have distinct accounts.
            StartCoroutine(Guarded(role == "host" ? Hosts() : Joins()));
        }

        void OnDestroy() => Application.logMessageReceived -= Heard;

        void Update()
        {
            if (!over && Time.realtimeSinceStartup - started > LimitSeconds) Fail($"the match wasn't played through in {LimitSeconds} seconds");
        }

        void Heard(string text, string stack, LogType type) => said.Add(text);

        bool Said(string part)
        {
            foreach (var line in said)
            {
                if (line.Contains(part)) return true;
            }
            return false;
        }

        // ------------------------------------------------------------------------------------------------------------
        // The two sides' files, as TwoEditorsTests.cs's Role has them

        void Write(string line) => File.AppendAllText(output, line + "\n");

        // What this process has open is looked at from outside while its match is up (unity/tests/transports.mjs
        // asks Windows for its sockets): it says that they are open and stays as it is until it was looked at,
        // which the file PURR_MATCH_SEEN names says by being there. A player with no graphics plays its match in a
        // few seconds, and a look every so often had missed one whole.
        IEnumerator Looked()
        {
            Write("sockets");
            if (seen.Length == 0) yield break;
            yield return Until(() => File.Exists(seen), 60, "what runs this player to look at the sockets it has open (PURR_MATCH_SEEN)");
        }

        List<string> Lines()
        {
            var lines = new List<string>();
            try
            {
                using var stream = new FileStream(peer, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                using var reader = new StreamReader(stream);
                var text = reader.ReadToEnd();
                var end = text.LastIndexOf('\n');
                if (end > 0) lines.AddRange(text.Substring(0, end).Split('\n'));
            }
            catch (IOException)
            {
                // Not written yet, or being written now
            }
            return lines;
        }

        string Peer(string key)
        {
            foreach (var line in Lines())
            {
                if (line == key) return "";
                if (line.StartsWith(key + " ", StringComparison.Ordinal)) return line.Substring(key.Length + 1);
            }
            return null;
        }

        static long Number(string words, string name)
        {
            var parts = (words ?? "").Split(' ');
            for (var i = 0; i + 1 < parts.Length; i++)
            {
                if (parts[i] == name) return long.Parse(parts[i + 1], CultureInfo.InvariantCulture);
            }
            throw new Wrong($"'{words}' has no {name}");
        }

        // ------------------------------------------------------------------------------------------------------------
        // What a test framework would do: a check that fails says why, and the player ends there

        sealed class Wrong : Exception
        {
            public Wrong(string why) : base(why) { }
        }

        static void Check(bool holds, string what)
        {
            if (!holds) throw new Wrong(what);
        }

        IEnumerator Until(Func<bool> done, float seconds, string what)
        {
            var from = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - from > seconds) throw new Wrong($"waited {seconds} seconds for {what}");
                yield return null;
            }
        }

        static IEnumerator Seconds(float seconds)
        {
            var from = Time.realtimeSinceStartup;
            while (Time.realtimeSinceStartup - from < seconds) yield return null;
        }

        // Runs `all` and what it yields that is a routine of its own, a frame at a time, and hears what any of them
        // throws: Unity's own coroutines would log it and leave the player running
        IEnumerator Guarded(IEnumerator all)
        {
            var running = new Stack<IEnumerator>();
            running.Push(all);
            while (running.Count > 0 && !over)
            {
                object next = null;
                bool more;
                try
                {
                    more = running.Peek().MoveNext();
                    if (more) next = running.Peek().Current;
                }
                catch (Exception error)
                {
                    Fail(error is Wrong ? error.Message : error.ToString());
                    yield break;
                }
                if (!more) running.Pop();
                else if (next is IEnumerator inner) running.Push(inner);
                else yield return next;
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
            Debug.LogError("Match player: " + why);
            try
            {
                if (output.Length > 0) Write("failed: " + why);
            }
            catch (IOException)
            {
                // The log has it
            }
            Application.Quit(3);
        }

        // ------------------------------------------------------------------------------------------------------------
        // What both sides do first and look at

        // The game runs in this player, with the Match Transport as its matches' network, and keeps its ticks' worlds
        IEnumerator Begins()
        {
            yield return Until(() => (runner = FindAnyObjectByType<PurrRunner>()) != null && runner.running, 60,
                "a PurrRunner to be made for the first scene and its game to start (the log says why it didn't)");
            Check(ReferenceEquals(runner.network, carrier), $"the runner's network is the Match Transport that was there as it started: it is {(runner.network == null ? "none" : runner.network.GetType().Name)}");
            // A player keeps no ticks unless its game asks: this one hashes the worlds of the ticks the two sides compare
            runner.timeTravel = PurrTimeTravel.EditorAndPlayers;
            runner.keepSeconds = 300;
            runner.KeepTicks();
            runner.Request(PurrRequest.Start); // The scene has no runner of its own, so no match starts by itself
            yield return Until(() => ShownLauncher() != null, 60, "the match to show the scene's Launcher");
        }

        static Launcher ShownLauncher()
        {
            foreach (var one in SceneObjects.All<Launcher>())
            {
                if (one.TryGetComponent<PurrEntity>(out var view) && view.showing && one.entity != default) return one;
            }
            return null;
        }

        static int Instances()
        {
            var count = 0;
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (scene.isLoaded && scene.path == Arena) count++;
            }
            return count;
        }

        // Every Launcher there is, shown or not
        static int Launchers() => SceneObjects.All<Launcher>(inactive: true).Length;

        static string Why(PurrTravel travel) => $"state {travel.state}, kept {travel.kept}, last {travel.last}, followed {travel.followed}";

        // ------------------------------------------------------------------------------------------------------------
        // The host, as HostTests.HostsAMatch

        IEnumerator Hosts()
        {
            yield return Begins();
            Check(runner.Request(PurrRequest.Open), "the game's Session.Open() is taken");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            runner.NetworkState(out var asked);
            Check(runner.room == $"127.0.0.1:{port}", $"the room is 127.0.0.1:{port}: it is {runner.room}");
            Check(LoopbackMatchTransport.Bound(udp, true) == $"127.0.0.1:{port}", $"it listens on the loopback address and nowhere else: {LoopbackMatchTransport.Bound(udp, true)}");
            Check(asked.datagram == 1023u, $"the match was told what PurrNet's UDP carries in one piece, 1023 bytes: {asked.datagram}");
            Write($"room {runner.room}");

            yield return Until(() => Said("roster 2 joined 0 left"), Patience, "the other side's player to join the match");
            Check(Net.connections.Count == 1, $"one connection, the other side's: {Net.connections.Count}");
            Write("joined");
            Write(("asked " + string.Join(" ", DoorAuth.asked)).TrimEnd()); // Who joins is checked in --only auth-players alone
            var joinedAt = Time.realtimeSinceStartup;
            var sentWhenJoined = carrier.Sent;

            var gun = ShownLauncher();
            yield return Until(() => (gun = ShownLauncher()) != null && gun.fired >= 1, 120, "the client's Fire command to reach the server's world");
            Write($"fired {gun.fired}");

            long sentWhenCounted = -1, receivedWhenCounted = -1;
            float leavingSince = -1, countedAt = -1;
            yield return Until(() =>
            {
                if (sentWhenCounted < 0 && Peer("counted") != null)
                {
                    sentWhenCounted = carrier.Sent;
                    receivedWhenCounted = carrier.Received;
                    countedAt = Time.realtimeSinceStartup;
                }
                if (leavingSince < 0 && Peer("leaving") != null) leavingSince = Time.realtimeSinceStartup;
                return Said("roster 2 joined 1 left");
            }, Patience, "the client leaving to be seen in the match");
            var seenAfter = leavingSince < 0 ? 0 : Time.realtimeSinceStartup - leavingSince;
            yield return Until(() => Net.connections.Count == 0, 15, "the transport to have no connection left");
            Write("left");
            Check(runner.status.server == 1 && runner.state == PurrSessionState.Connected, "the match goes on without the client");

            // The ticks the client verified, by their worlds' hashes: this machine's match kept its own worlds of them
            yield return Until(() => Peer("hashed") != null, 30, "the client's file to have the hashes of its verified ticks");
            var theirs = new Dictionary<uint, ulong>();
            foreach (var line in Lines())
            {
                var words = line.Split(' ');
                if (words.Length == 3 && words[0] == "hash") theirs[uint.Parse(words[1], CultureInfo.InvariantCulture)] = ulong.Parse(words[2], NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            }
            Check(theirs.Count >= 20, $"the client hashed its last verified ticks: {theirs.Count} of them");
            Check(runner.Pause(), $"time travel pauses the match to show its kept ticks: {Why(runner.travel)}");
            var same = 0;
            uint first = uint.MaxValue, last = 0;
            foreach (var pair in theirs)
            {
                Check(runner.ShowTick(pair.Key), $"this machine kept tick {pair.Key} (it has {runner.travel.first} to {runner.travel.last}): {Why(runner.travel)}");
                Check(runner.travel.shown == pair.Key, $"tick {pair.Key} is the one shown: {runner.travel.shown}");
                Check(runner.travel.hash != 0 && runner.travel.hash == pair.Value,
                    $"the client's world after tick {pair.Key} hashes as the server's: {pair.Value:x16} there, {runner.travel.hash:x16} here");
                first = Math.Min(first, pair.Key);
                last = Math.Max(last, pair.Key);
                same++;
            }
            Check(runner.Resume(), "the match goes on from where it was paused");
            Write($"same {same} from {first} to {last}");

            var counted = Peer("counted");
            Check(counted != null && sentWhenCounted >= 0, "the client's file says what it counted, and it counted while it was in the match");
            long sent = sentWhenCounted, arrived = Number(counted, "received");
            var lost = sent - arrived;
            Debug.Log($"[measured] a match with a built player hosting over PurrNet's UDP on 127.0.0.1, Unity {Application.unityVersion}: {same} verified ticks ({first} to {last}) hash the same on both; " +
                      $"the host had sent {sent} datagrams when the client had received {arrived} ({lost} fewer); the host had received {receivedWhenCounted} when the client had sent {Number(counted, "sent")}; " +
                      $"the client's ping {Number(counted, "ping")} ms, its resyncs {Number(counted, "resyncs")} and world resends {Number(counted, "resends")}; dropped by the adapter {carrier.Dropped} and {Number(counted, "dropped")}; the client's leaving was seen {seenAfter:F2} s after it began");
            Check(carrier.Dropped == 0, $"the adapter dropped nothing: every datagram was a session's ({carrier.Dropped})");
            // What was on its way as the client counted: a player with no graphics sends a datagram a frame,
            // thousands a second, and the other side reads its socket once a frame of its own, which for an editor
            // on a busy machine is a good part of a second. So the most is what this player sends in half a second
            // at the rate it had, and a fiftieth of all with fifty over, as between two editors. (It was a fiftieth
            // and fifty alone, and an IL2CPP player hosting a busy editor failed on 234 of 7,681.)
            var rate = (sentWhenCounted - sentWhenJoined) / Math.Max(0.001f, countedAt - joinedAt);
            var onItsWay = sent / 50 + 50 + (long)(rate * 0.5f);
            Check(lost <= onItsWay, $"nothing loses datagrams on the loopback address: the difference is what was on its way as the client counted, {lost} of {sent} ({onItsWay} at the most, at {rate:F0} datagrams a second)");
            Check(seenAfter < 3f, $"the client's leaving is seen as it leaves, not when its silence runs out: {seenAfter:F2} s");
            // It listens still: where, is looked at before it ends
            yield return Looked();
        }

        // ------------------------------------------------------------------------------------------------------------
        // The client, as ClientTests.JoinsIt

        IEnumerator Joins()
        {
            yield return Begins();
            string room = null;
            yield return Until(() => (room = Peer("room")) != null, Patience, "the host to open its match and say the room");
            Check(runner.Request(PurrRequest.Join, room), "the game's Session.Join(room) is taken");
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, $"to be in the match at {room}");
            Check(LoopbackMatchTransport.Bound(udp, false).StartsWith("127.0.0.1:", StringComparison.Ordinal), $"its socket is on the loopback address and nowhere else: {LoopbackMatchTransport.Bound(udp, false)}");
            Check(Net.clientState == ConnectionState.Connected, $"the transport's client is connected: {Net.clientState}");
            yield return Until(() => Said("roster 2 joined 0 left"), 30, "the match's world to show both players");
            Write($"connected {runner.status.player}");
            var joinedAt = runner.status.verifiedTick;
            var whenJoined = WorldsAgain();

            // A command from this machine, which the server's world takes and this one sees come back
            Launcher gun = null;
            yield return Until(() => (gun = ShownLauncher()) != null, 30, "the match to show the scene's Launcher as its own entity");
            // The scene it played alone in went as the match's came
            yield return Until(() => Instances() == 1, 30, "the scene this machine played alone in to go");
            // (A scene on its way out counts as loaded no more from the call that unloads it, and its objects go a
            // frame or more later, as the unload ends: asked in that frame, its Launcher was still there)
            yield return Until(() => Launchers() == 1, 30, "the Launcher this machine played alone with to go with its scene");
            for (var i = 0; i < 5; i++) yield return null;
            var launchers = Launchers();
            Check(launchers == 1, $"one Launcher, the match's: the one this machine played alone with went with its scene ({launchers})");
            Check(ReferenceEquals(gun, ShownLauncher()), "the match's Launcher is shown still");
            var before = gun.fired;
            gun.Fire(new Vector3(0, 0, 1));
            yield return Until(() => gun.fired > before, 60, "the shot to count in the match's world as this machine sees it");
            yield return Until(() => Peer("fired") != null, 60, "the host to see the shot in its world");
            Check(gun.fired.ToString(CultureInfo.InvariantCulture) == Peer("fired"), $"the host counted the shots this machine sees: {gun.fired} here, {Peer("fired")} there");

            // The match goes on: ticks the server confirmed, each checked against its hash as it came
            var from = runner.status.verifiedTick;
            var whenShot = WorldsAgain();
            yield return Until(() => runner.status.verifiedTick >= from + 150, 120, "150 more ticks to be verified");
            var when = $"it had {whenJoined} when both players showed, at tick {joinedAt}; {whenShot} when the shot had counted, at tick {from}";
            Check(runner.status.resyncs == 0, $"no tick the server confirmed came out otherwise in this player: {WorldsAgain()} ({when})");
            Check(runner.status.worldResends == 0, $"this player kept up with the match: {WorldsAgain()} ({when})");
            Write($"counted sent {carrier.Sent} received {carrier.Received} dropped {carrier.Dropped} ping {runner.status.pingMs} resyncs {runner.status.resyncs} resends {runner.status.worldResends}");
            yield return Seconds(0.5f);

            // The worlds of its last verified ticks, hashed for the host to compare with its own
            Check(runner.Pause(), $"time travel pauses what's shown to show kept ticks: {Why(runner.travel)}");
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
            Check(travel.followed == 3, $"another machine's match in a game that hides nothing is recorded here from what it sends: followed {travel.followed}");
            Write("hashed");
            // Its socket is looked at while it is connected
            yield return Looked();

            // It leaves: the host sees a player leave
            Write("leaving");
            Check(runner.Request(PurrRequest.Leave), "the game's Session.Leave() is taken");
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline once it left");
            yield return Until(() => Peer("left") != null, 60, "the host to see this machine leave");
            Check(Net.clientState == ConnectionState.Disconnected, $"the transport's client is disconnected: {Net.clientState}");
            Check(carrier.Dropped == 0, $"the adapter dropped nothing: {carrier.Dropped}");
        }

        string WorldsAgain() => $"{runner.status.resyncs} resyncs and {runner.status.worldResends} world resends";
    }
}
