// A game changed while it plays in a match of two Unity editors over PurrNet's UDP Transport on the loopback address:
// the host's editor is told of a change to a .purr file, builds it, and the client's
// editor, which takes its host's edits, builds it too with its own files untouched. Both take the build into the match
// once both have it. The match goes on: the network the match asked for is the one it has (its serial), the connection
// stays, nobody leaves, a shot flies as the new code says on both machines, and the ticks the client verified
// afterwards hash as the host's. Then the change is undone the same way, which is a second reload of both.
//
// The same with a simulated C# method on a NetworkManager, where the client is asked first, and where it says no and
// the host's edit waits until it has left.
//
// unity/tests/transports.mjs starts both (--only live, live-manager, live-refused), and says who is who as for the
// match beside this one (TwoEditorsTests.cs). The editor's half is what builds, so the file is the editor's alone.

#if UNITY_EDITOR
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using Identities;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace MatchTransportTests
{
    // The usual NetworkManager path, with a simulated C# method changed on the host alone.
    public class SharedManagerTests : ManagerFixture
    {
        const string Script = "Assets/Game/Launcher.cs";

        [Category("SharedHost"), UnityTest, Timeout(600000)]
        public IEnumerator HostChangesTheCommand()
        {
            var role = Role.Read("host");
            yield return Opened(role.port);
            manager.StartHost();
            yield return Until(() => runner.running && runner.status.open != 0, 60, "the host's match");
            role.Write($"room {role.port}");
            yield return Until(() => role.Peer("joined") != null, Role.Patience, "the other editor to join");
            var original = File.ReadAllText(Script);
            StringAssert.Contains("fired += 1;", original);
            try
            {
                var before = runner.buildsTaken;
                File.WriteAllText(Script, original.Replace("fired += 1;", "fired += 3;"));
                UnityEditor.AssetDatabase.ImportAsset(Script);
                yield return Until(() => role.Peer("asked") != null, 200, "the other editor to be asked");
                Assert.AreEqual(before, runner.buildsTaken, "nothing is taken in before the other editor said yes");
                yield return Until(() => runner.buildsTaken > before, 200, "the shared C# build to take over");
                yield return Until(() => launcher.GetComponent<Launcher>().fired == 3, 60, "the client's command to count three");
                Assert.AreEqual(0, runner.buildsStartedOver);
                yield return Until(() => role.Peer("verified") != null, 60, "the client to verify the command");
            }
            finally { File.WriteAllText(Script, original); }
        }

        [Category("SharedClient"), UnityTest, Timeout(600000)]
        public IEnumerator ClientFollowsTheCommand()
        {
            var role = Role.Read("client");
            LiveMatch.Takes(false);
            yield return Opened(role.port);
            yield return Until(() => role.Peer("room") != null, Role.Patience, "the host's match");
            manager.StartClient();
            yield return Until(() => runner.running && runner.state == PurrSessionState.Connected && runner.status.server == 0
                && ShownLauncher() != null, 60, "the client to join");
            var player = runner.status.player;
            var before = runner.buildsTaken;
            role.Write("joined");
            yield return Until(() => LiveMatch.Asked, 200, "to be asked as the host changes something");
            role.Write("asked");
            yield return Seconds(2);
            Assert.AreEqual(before, runner.buildsTaken, "nothing of the host's runs before yes");
            LiveMatch.Answer(true);
            yield return Until(() => runner.buildsTaken > before, 200, "the host's changed command");
            var gun = ShownLauncher();
            gun.Fire(Vector3.forward);
            yield return Until(() => gun.fired == 3, 60, "the changed command to count three here too");
            var tick = runner.status.predictedTick;
            yield return Until(() => runner.status.verifiedTick > tick + 30, 60, "ticks after the edit to verify");
            Assert.AreEqual(3, gun.fired);
            Assert.AreEqual(player, runner.status.player);
            Assert.AreEqual(0, runner.buildsStartedOver);
            Assert.AreEqual(0, runner.status.resyncs);
            StringAssert.Contains("fired += 1;", File.ReadAllText(Script));
            role.Write("verified");
        }

        [Category("RefusedHost"), UnityTest, Timeout(600000)]
        public IEnumerator HostsEditWaitsForThePlayerWhoSaidNo()
        {
            var role = Role.Read("host");
            yield return Opened(role.port);
            manager.StartHost();
            yield return Until(() => runner.running && runner.status.open != 0, 60, "the host's match");
            role.Write($"room {role.port}");
            yield return Until(() => role.Peer("joined") != null, Role.Patience, "the other editor to join");
            var original = File.ReadAllText(Script);
            try
            {
                var before = runner.buildsTaken;
                LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex("Your edit waits.*said no to your edits"));
                File.WriteAllText(Script, original.Replace("fired += 1;", "fired += 3;"));
                UnityEditor.AssetDatabase.ImportAsset(Script);
                yield return Until(() => role.Peer("refused") != null, 200, "the other editor to say no");
                yield return Seconds(3);
                Assert.AreEqual(before, runner.buildsTaken, "the edit waits while the other player is in the match");
                role.Write("waited");
                yield return Until(() => runner.buildsTaken > before, 60, "the edit to be taken in once alone");
                Assert.AreEqual(0, runner.buildsStartedOver);
                Assert.IsNotNull(role.Peer("leaving"), "not before the other player went");
            }
            finally { File.WriteAllText(Script, original); }
        }

        [Category("RefusedClient"), UnityTest, Timeout(600000)]
        public IEnumerator ClientSaysNo()
        {
            var role = Role.Read("client");
            LiveMatch.Takes(false);
            yield return Opened(role.port);
            yield return Until(() => role.Peer("room") != null, Role.Patience, "the host's match");
            manager.StartClient();
            yield return Until(() => runner.running && runner.state == PurrSessionState.Connected && runner.status.server == 0
                && ShownLauncher() != null, 60, "the client to join");
            role.Write("joined");
            yield return Until(() => LiveMatch.Asked, 200, "to be asked as the host changes something");
            LiveMatch.Answer(false);
            role.Write("refused");
            yield return Until(() => role.Peer("waited") != null, 60, "the host to have waited");
            Assert.AreEqual(0, runner.buildsTaken, "nothing of the host's ran here");
            role.Write("leaving");
            manager.StopClient();
            yield return Seconds(2);
        }
    }

    public abstract class LiveMatch : MatchFixture
    {
        const string Handler = "Assets/Game/Spawning.purr";
        const string Flies = "velocity = launched.velocity }";
        protected const float Patience = 300; // Seconds a build and its taking in may take, on a machine with much else to do

        string written; // The handler as the project has it

        protected static string HandlerFile => Path.Combine(Path.GetDirectoryName(Application.dataPath) ?? ".", Handler);

        // The editor's own, which this assembly, a player's too, doesn't reference
        const System.Reflection.BindingFlags Any = System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.Instance
            | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.FlattenHierarchy;
        static System.Type OfEditor(string name) => System.Type.GetType($"PurrNet.Cheetah.Editor.{name}, PurrNet.Cheetah.Editor", true);

        // Project Settings > PurrNet Cheetah > Take the host's edits, for this run and not saved
        internal static void Takes(bool always)
        {
            var settings = OfEditor("PurrSettings");
            settings.GetField("takeHostEdits", Any).SetValue(settings.GetProperty("instance", Any).GetValue(null), always);
        }

        internal static bool Asked => (bool)OfEditor("PurrMatchEdits").GetProperty("Asking", Any).GetValue(null);
        internal static void Answer(bool yes) => OfEditor("PurrMatchEdits").GetMethod("Answer", Any).Invoke(null, new object[] { yes ? "yes" : "no" });

        // The handler's ball flies out `times` as fast: the file written, and Unity told as its import of a file
        // saved in another program tells it. Nothing of the build or of the match is called.
        protected void Speed(int times)
        {
            written ??= File.ReadAllText(HandlerFile);
            StringAssert.Contains(Flies, written);
            File.WriteAllText(HandlerFile, times == 1 ? written : written.Replace(Flies, $"velocity = launched.velocity * {times} }}"));
            UnityEditor.AssetDatabase.ImportAsset(Handler);
        }

        // A test that failed half way leaves the project's file as it was
        [TearDown]
        public void AsItWas()
        {
            if (written != null && File.ReadAllText(HandlerFile) != written) File.WriteAllText(HandlerFile, written);
        }

        protected static Ball ShownBall()
        {
            foreach (var one in SceneObjects.All<Ball>())
            {
                if (one.isActiveAndEnabled && Shown(one.gameObject)) return one;
            }
            return null;
        }

        readonly List<string> frames = new List<string>(); // The last ball's, frame by frame, for a check that fails

        protected float reached; // How far from the launcher the last ball got, as this machine showed it
        protected float flown;   // Its speed as it flew out, as plain C# read it of the match; 0 where no frame came then

        // The next ball as this machine shows it, from the first frame that has it to its going: how far from where it was
        // fired (its home: the launcher itself moves on, so its place as the wait for a ball began is no measure of one)
        // its frames showed it get (it flies out 0.4 seconds at the handler's speed, which is 4 as the game is, then
        // home), and the speed the handler gave it, which its Mover has until the ball turns home (its age reaches
        // outFor): the match's own values as plain C# reads them here, which no frame that comes late changes.
        // A float plain C# reads is the frame's blend of the last tick's value and this one's, so in the tick of
        // the turn the age read is still under outFor while the velocity read is between the handler's and the one
        // home (found so: a client whose first frame of a ball at 4 came in that tick read 0.44). The speed is
        // read a tenth of a second clear of that tick, where both ticks have the handler's and their blend is it.
        //
        // A ball is there for some 0.6 seconds, and on a machine with much else to do an editor's frames come
        // further apart than that: `flown` is 0 after a ball whose flight out no frame showed, and after none at
        // all, which is where `over` says the wait for one is over (asked every frame, as `kept` is). Such a ball
        // tells nothing of the handler, and its shot is made again.
        protected IEnumerator Flight(System.Action kept, System.Func<bool> over = null, float patience = 120)
        {
            reached = 0;
            flown = 0;
            frames.Clear();
            Ball ball = null;
            var none = false;
            yield return Until(() =>
            {
                kept();
                if ((ball = ShownBall()) != null) return true;
                return none = over != null && over();
            }, patience, "a Ball to be shown for the shot");
            if (none) yield break;
            var mover = ball.GetComponent<Mover>();
            var started = Time.realtimeSinceStartup;
            while (ball != null && ball.isActiveAndEnabled && Shown(ball.gameObject))
            {
                if (flown == 0 && mover != null && ball.age < ball.outFor - 0.1f && mover.velocity != Vector3.zero) flown = mover.velocity.magnitude;
                reached = Mathf.Max(reached, Vector3.Distance(ball.transform.position, ball.home));
                var status = runner.status;
                if (frames.Count == 200) frames.RemoveAt(0);
                frames.Add(string.Format(CultureInfo.InvariantCulture, "{0:F3} s: at {1:F2} from {2}, age {3:F3}, speed {4:F2}, entity {5}, tick {6} of {7} verified",
                    Time.realtimeSinceStartup - started, ball.transform.position, ball.home, ball.age, mover != null ? mover.velocity.magnitude : -1,
                    ball.entity, status.predictedTick, status.verifiedTick));
                if (Time.realtimeSinceStartup - started > 30) Assert.Fail("the ball never came home");
                kept();
                yield return null;
            }
        }

        // The handler that runs in the match is told by the speed it gave a ball a frame showed flying out,
        // exactly. How far the frames showed the ball get is less than its flight by what the frames near its turn
        // came late, which a machine with much else to do makes any length: so of that only what no late frame
        // makes is asked, that it was seen to move and got no further than its speed takes it in 0.4 seconds.
        // (Found on a machine with much else running beside the two editors: the client's frames showed a ball at 8
        // get 2.08 of its 3.2, where a tenth of a second late was all that was allowed for; and, the next run, showed
        // nothing at all of a ball the host's frames saw fly.)
        protected void Flew(int round, float reach, float speed, string where)
        {
            var asked = round == 1 ? 8f : 4f;
            var what = round == 1 ? $"the ball flies out at 8 {where}: the changed handler runs in the match"
                : $"the ball flies out at 4 again {where}: the handler as it was runs in the match";
            Assert.AreEqual(asked, speed, 0.01f, what + " (its Mover's speed as it flew out)");
            Assert.That(reach, Is.InRange(0.05f, asked * 0.4f + 0.35f), what + " (how far the frames showed it get). Its frames:\n" + string.Join("\n", frames));
        }

        // A client's world has a command's ball from the tick the server ran the command in, so its frames first
        // show the ball as old as its clock is ahead of the ticks the server has confirmed: `Lead`, in ticks, a
        // 30th of a second each in this game. That is a tick or two in a settled match, and more for a moment
        // after the host's editor stood still, as one does while it takes a build in on a machine with much else
        // to do: a server runs 8 ticks at the most as it comes back and drops the rest of the time, the client's
        // clock keeps to the real time, and the session takes back what that leaves the client ahead by, at half
        // speed (engine/src/session.c, clock_back). A ball first shown 0.3 seconds old tells nothing (Flight),
        // and shots made meanwhile follow one another as fast as their balls go (found so: 10 and 18 ticks ahead
        // after the two builds of one run, and twelve shots over in 0.4 seconds with no frame having shown one
        // fly out).
        //
        // So the client's shot waits for its lead to have come down to what it is in the settled match: the
        // least it has been in this match (`settled`, which the test keeps of every frame, never under a tick)
        // and at the most `Slack` ticks over it, a tenth of a second, which is what the session leaves a client
        // past the lead a join sets. A ball is then first shown 0.13 seconds old or so. The wait is for the lead
        // and not for a time: `LeadPatience` is the limit for one that never comes down, which is the session's
        // fault and not a slow machine's. (It was: this game has no input, and until the session took back what
        // a client with none is ahead by, the lead stayed where the host's stops had put it. This wait found it)
        protected const int Slack = 3;
        protected const float LeadPatience = 60;

        protected int Lead()
        {
            var status = runner.status;
            return (int)status.predictedTick - (int)status.verifiedTick;
        }
    }

    [Category("LiveHost")]
    public class LiveHostTests : LiveMatch
    {
        [UnityTest, Timeout(1500000)]
        public IEnumerator HostsAMatchAndTakesInItsChangedGame()
        {
            var role = Role.Read("host");
            yield return Play(() => Loopback(role.port), null, 300);
            Assert.AreSame(carrier, runner.network);
            Assert.IsTrue(runner.Request(PurrRequest.Open), "as the game's Session.Open()");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            role.Write($"room {runner.room}");
            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the other editor's player to join the match");
            Assert.AreEqual(1, Net.connections.Count, "one connection, the other editor's");
            role.Write("joined");

            // What a newer build taken in leaves as it was, asked in every frame from here until the client leaves
            runner.NetworkState(out var asked);
            var serial = asked.serial;
            var room = runner.room;
            var when = "before anything changed";
            void Kept()
            {
                runner.NetworkState(out var now);
                Assert.AreEqual(serial, now.serial, $"the network the match asked for is the one it has, {when}: a build taken in asks for no other");
                Assert.AreSame(carrier, runner.network);
                Assert.AreEqual(1, Net.connections.Count, $"the client's connection is there, {when}");
                Assert.AreEqual(1, runner.status.server, $"this machine is the match's server, {when}");
                Assert.AreNotEqual(0, runner.status.open, $"the match is open, {when}");
                Assert.AreEqual(room, runner.room, $"in the same room, {when}");
                Assert.AreEqual(PurrSessionState.Connected, runner.state, when);
                Assert.IsFalse(Said("roster 2 joined 1 left"), $"nobody left the match, {when}");
            }

            var took = new float[3];
            var flew = new float[3];
            var sped = new float[3]; // The ball's speed as it flew out, as plain C# read it here
            for (var round = 1; round <= 2; round++)
            {
                // Changed here alone: the client's editor is sent it
                var taken = runner.buildsTaken;
                var changedAt = Time.realtimeSinceStartup;
                Speed(round == 1 ? 2 : 1);
                role.Write($"change {round}");
                when = $"while the game's change {round} is built";
                yield return Until(() =>
                {
                    Kept();
                    return runner.buildsTaken > taken;
                }, Patience, $"the editor to build the changed game of itself and the match to take the build in (change {round})");
                took[round] = Time.realtimeSinceStartup - changedAt;
                Assert.AreEqual("purr: reloaded", runner.lastBuildSaid, "a handler's code alone: the match's worlds are kept where they are");
                Assert.AreEqual(0, runner.buildsStartedOver, "the game never started over");
                role.Write($"taken {round} {took[round].ToString("F2", CultureInfo.InvariantCulture)}");
                when = $"once this machine had taken change {round} in";
                yield return Until(() =>
                {
                    Kept();
                    return role.Peer($"taken {round}") != null;
                }, Patience, $"the client's editor to take change {round} in");

                // The client's shot, as this machine's world has it: the first of its balls a frame here shows
                // flying out (the client fires until both machines have shown one so)
                when = $"with change {round} taken in on both machines";
                role.Write($"watching {round}");
                do yield return Flight(Kept, null, Patience);
                while (flown == 0);
                flew[round] = reached;
                sped[round] = flown;
                Flew(round, reached, flown, "on the host");
                role.Write($"flew {round} {reached.ToString("F2", CultureInfo.InvariantCulture)}");
                yield return Until(() =>
                {
                    Kept();
                    return role.Peer($"shot {round}") != null;
                }, 120, $"the client to have seen its shot fly (change {round})");
            }
            Assert.AreEqual(2, runner.buildsTaken, "two builds taken in: the change and its undoing");

            // The client leaves, and the ticks it verified after the last build hash as this machine's
            yield return Until(() => Said("roster 2 joined 1 left"), Role.Patience, "the client leaving to be seen in the match");
            yield return Until(() => Net.connections.Count == 0, 15, "the transport to have no connection left");
            role.Write("left");
            yield return Until(() => role.Peer("hashed") != null, 30, "the client's file to have the hashes of its verified ticks");
            var theirs = role.PeerHashes();
            Assert.GreaterOrEqual(theirs.Count, 20, "the client hashed its last verified ticks");
            Assert.IsTrue(runner.Pause(), "time travel pauses the match to show its kept ticks");
            var same = 0;
            foreach (var pair in theirs)
            {
                Assert.IsTrue(runner.ShowTick(pair.Key), $"this machine kept tick {pair.Key} (it has {runner.travel.first} to {runner.travel.last})");
                Assert.AreEqual(pair.Value.ToString("x16"), runner.travel.hash.ToString("x16"), $"the client's world after tick {pair.Key} hashes as the server's");
                same++;
            }
            Assert.IsTrue(runner.Resume());
            var counted = role.Peer("counted");
            Assert.IsNotNull(counted, "the client's file says what it counted");
            Debug.Log($"[measured] a simulation edit in a match between two editors over PurrNet's UDP on 127.0.0.1, Unity {Application.unityVersion}: the host's match had taken its build in {took[1]:F2} s after the file was written and {took[2]:F2} s after it was written back, the client's {Role.Number(counted, "took1") / 100f:F2} s and {Role.Number(counted, "took2") / 100f:F2} s; " +
                      $"a shot flew out {flew[1]:F2} and then {flew[2]:F2} on the host, {Role.Number(counted, "flew1") / 100f:F2} and {Role.Number(counted, "flew2") / 100f:F2} on the client, its Mover's speed as it flew out read as {sped[1]:F2} and {sped[2]:F2} on the host and {Role.Number(counted, "sped1") / 100f:F2} and {Role.Number(counted, "sped2") / 100f:F2} on the client, the client having fired {Role.Number(counted, "shots1")} and {Role.Number(counted, "shots2")} shot(s) before both machines' frames had shown a ball flying out, each shot made once the client's clock was no more than {Slack} ticks further ahead of the confirmed ticks than the {Role.Number(counted, "settled")} it was at the least in the match ({Role.Number(counted, "ahead1")} and {Role.Number(counted, "ahead2")} ahead at the most as its shots waited, {Role.Number(counted, "waited1") / 100f:F2} and {Role.Number(counted, "waited2") / 100f:F2} s in all); the server sent the client the whole world {Role.Number(counted, "resyncs")} time(s) more than as it joined; {same} ticks the client verified after the last build hash the same on both; the adapter dropped {carrier.Dropped} and {Role.Number(counted, "dropped")} datagrams");
            Assert.AreEqual(0, carrier.Dropped, "the adapter dropped nothing: every datagram was a session's");
            role.Write("done");
        }
    }

    [Category("LiveClient")]
    public class LiveClientTests : LiveMatch
    {
        [UnityTest, Timeout(1500000)]
        public IEnumerator JoinsItAndTakesInItsChangedGame()
        {
            var role = Role.Read("client");
            // A virtual player takes its own main editor's edits without the setting, and without being asked
            Takes(!PurrLibrary.IsVirtualPlayer);
            var original = File.ReadAllText(HandlerFile);
            yield return Play(() => Loopback(FreePort()), null, 300);
            Assert.AreSame(carrier, runner.network);
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to open its match and say the room");
            Assert.IsTrue(runner.Request(PurrRequest.Join, room), "as the game's Session.Join(room)");
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, $"to be in the match at {room}");
            yield return Until(() => Said("roster 2 joined 0 left"), 30, "the match's world to show both players");
            Launcher gun = null;
            yield return Until(() => (gun = ShownLauncher()) != null, 30, "the match to show the scene's Launcher as its own entity");
            role.Write($"connected {runner.status.player}");

            // What a newer build taken in leaves as it was, asked in every frame from here until this machine leaves
            runner.NetworkState(out var asked);
            var serial = asked.serial;
            var player = runner.status.player;
            var joinedWith = runner.status.resyncs;
            var builds = runner.buildsTaken; // A build its project was still making as it entered Play is taken in alone
            var when = "before anything changed";
            var settled = Mathf.Max(1, Lead()); // The least this machine's clock has been ahead in this match (Lead)
            void Kept()
            {
                runner.NetworkState(out var now);
                Assert.AreEqual(serial, now.serial, $"the network the match asked for is the one it has, {when}: a build taken in asks for no other");
                Assert.AreSame(carrier, runner.network);
                Assert.AreEqual(ConnectionState.Connected, Net.clientState, $"the connection to the host is there, {when}");
                Assert.AreEqual(PurrSessionState.Connected, runner.state, $"this machine is in the match, {when}");
                Assert.AreEqual(0, runner.status.server, when);
                Assert.AreEqual(player, runner.status.player, $"as the player it joined as, {when}");
                Assert.IsFalse(Said("roster 2 joined 1 left"), $"nobody left the match, {when}");
                settled = Mathf.Min(settled, Mathf.Max(1, Lead()));
            }

            var took = new float[3];
            var flew = new float[3];
            var sped = new float[3]; // The ball's speed as it flew out, as plain C# read it here
            var shots = new int[3];  // Shots it took for both machines' frames to have shown a ball flying out
            var ahead = new int[3];  // The most its clock was ahead of the confirmed ticks as a shot waited (Lead)
            var waited = new float[3]; // Seconds its shots waited for that to come down, all of a round's
            for (var round = 1; round <= 2; round++)
            {
                when = $"waiting for the host to say change {round}";
                yield return Until(() =>
                {
                    Kept();
                    return role.Peer($"change {round}") != null;
                }, Patience, $"the host's editor to change its game ({round})");
                var taken = runner.buildsTaken;
                var changedAt = Time.realtimeSinceStartup;
                when = $"while the game's change {round} is built";
                yield return Until(() =>
                {
                    Kept();
                    return runner.buildsTaken > taken;
                }, Patience, $"the editor to build the changed game of itself and the match to take the build in (change {round})");
                took[round] = Time.realtimeSinceStartup - changedAt;
                Assert.AreEqual("purr: reloaded", runner.lastBuildSaid, "a handler's code alone: the match's worlds are kept where they are");
                Assert.AreEqual(0, runner.buildsStartedOver, "the game never started over");
                role.Write($"taken {round} {took[round].ToString("F2", CultureInfo.InvariantCulture)}");
                Assert.IsFalse(Asked);
                // (a virtual player's Assets are the host's own)
                if (!PurrLibrary.IsVirtualPlayer) Assert.AreEqual(original, File.ReadAllText(HandlerFile), "the host's edit never changes client source");

                // A shot once both have the build and the host looks out for it
                when = $"once this machine had taken change {round} in";
                yield return Until(() =>
                {
                    Kept();
                    return role.Peer($"watching {round}") != null && (gun = ShownLauncher()) != null && ShownBall() == null;
                }, Patience, $"the host's editor to take its own build of change {round} in");
                when = $"with change {round} taken in on both machines";
                // ...and again until a frame of this machine has shown one of its balls flying out and the host
                // says one of its own has (Flight): twelve shots at most, so machines that never show one fail
                var told = false;
                for (shots[round] = 0; !told || role.Peer($"flew {round}") == null; shots[round]++)
                {
                    Assert.Less(shots[round], 12, $"twelve shots, and {(told ? "the host's" : "this machine's")} frames showed none of their balls flying out (change {round})");
                    // No ball in flight, and this machine's clock no further ahead of the ticks the server has
                    // confirmed than in the settled match (Lead): asked every frame, and the shot is made in the
                    // frame it holds. A lead that has not come down at the limit fails here, saying what it is.
                    var began = Time.realtimeSinceStartup;
                    yield return Until(() =>
                    {
                        Kept();
                        var lead = Lead();
                        ahead[round] = Mathf.Max(ahead[round], lead);
                        if ((gun = ShownLauncher()) == null || ShownBall() != null) return false;
                        if (lead <= settled + Slack) return true;
                        if (Time.realtimeSinceStartup - began > LeadPatience)
                        {
                            var status = runner.status;
                            Assert.Fail($"this machine's clock is {lead} ticks ahead of the ticks the server has confirmed, {LeadPatience} seconds after shot {shots[round] + 1} of change {round} began to wait for it to come down to what it was in this match before ({settled}, and {Slack} more at the most); it was {ahead[round]} ahead at the most in this round's waits. A client's lead that does not come down after a build is taken in is the session's to explain, not this test's (predicted tick {status.predictedTick}, verified {status.verifiedTick}, input delay {status.delayTicks} ticks, ping {status.pingMs} ms, the world sent again {status.resyncs - joinedWith} and {status.worldResends} times)");
                        }
                        return false;
                    }, LeadPatience + 60, "no ball to be in flight");
                    waited[round] += Time.realtimeSinceStartup - began;
                    var before = gun.fired;
                    var counted = 0f; // When this machine's world had the shot counted
                    gun.Fire(new Vector3(0, 0, 1));
                    // Its ball, or none where two seconds after the match counted the shot no frame has shown one
                    yield return Flight(Kept, () =>
                    {
                        if (counted == 0 && gun.fired > before) counted = Time.realtimeSinceStartup;
                        return counted > 0 && Time.realtimeSinceStartup - counted > 2;
                    });
                    if (flown > 0 && !told)
                    {
                        told = true;
                        flew[round] = reached;
                        sped[round] = flown;
                        Flew(round, reached, flown, "on the client");
                        role.Write($"shot {round} {reached.ToString("F2", CultureInfo.InvariantCulture)}");
                    }
                    // The host's word of the ball it saw comes by a file, a moment after the ball
                    var since = Time.realtimeSinceStartup;
                    yield return Until(() =>
                    {
                        Kept();
                        return role.Peer($"flew {round}") != null || Time.realtimeSinceStartup - since > 2;
                    }, 30, "a moment for the host's word of the shot");
                }
            }
            Assert.AreEqual(builds + 2, runner.buildsTaken, "two builds taken in since it joined: the change and its undoing");

            // The match goes on with the game as it was again: ticks the server confirmed, each checked against
            // its hash as it came
            var from = runner.status.verifiedTick;
            yield return Until(() =>
            {
                Kept();
                return runner.status.verifiedTick >= from + 150;
            }, 120, "150 more ticks to be verified");
            role.Write($"counted took1 {Mathf.RoundToInt(took[1] * 100)} took2 {Mathf.RoundToInt(took[2] * 100)} flew1 {Mathf.RoundToInt(flew[1] * 100)} flew2 {Mathf.RoundToInt(flew[2] * 100)} sped1 {Mathf.RoundToInt(sped[1] * 100)} sped2 {Mathf.RoundToInt(sped[2] * 100)} shots1 {shots[1]} shots2 {shots[2]} settled {settled} ahead1 {ahead[1]} ahead2 {ahead[2]} waited1 {Mathf.RoundToInt(waited[1] * 100)} waited2 {Mathf.RoundToInt(waited[2] * 100)} resyncs {runner.status.resyncs - joinedWith} dropped {carrier.Dropped}");
            yield return Seconds(0.5f);

            // The worlds of its last verified ticks, hashed for the host to compare with its own
            Assert.IsTrue(runner.Pause(), $"time travel pauses what's shown to show kept ticks: state {runner.travel.state}, followed {runner.travel.followed}");
            var travel = runner.travel;
            var count = 0;
            for (var tick = travel.last >= travel.kept + 39 ? travel.last - 39 : travel.kept; tick <= travel.last; tick++)
            {
                Assert.IsTrue(runner.ShowTick(tick), $"tick {tick} of {travel.kept} to {travel.last} shows");
                role.Write($"hash {tick} {runner.travel.hash:x16}");
                count++;
            }
            Assert.IsTrue(runner.Resume());
            Assert.GreaterOrEqual(count, 20);
            role.Write("hashed");

            // It leaves: the host sees a player leave
            Assert.IsTrue(runner.Request(PurrRequest.Leave), "as the game's Session.Leave()");
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline once it left");
            yield return Until(() => role.Peer("left") != null, 60, "the host to see this machine leave");
            Assert.AreEqual(0, carrier.Dropped);
            role.Write("done");
        }
    }
}
#endif
