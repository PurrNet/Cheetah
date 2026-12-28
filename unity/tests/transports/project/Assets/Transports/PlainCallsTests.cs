// Session's calls from plain C#: a method Unity runs as it was compiled, here a test's own, which nothing lowered.
// What one editor shows of them (asked now and done at the frame's turn, in the order asked; refused in words on
// another thread and with no game running; a join nobody answers read back from the runner; every other member of
// the simulation's API saying whose it is), and the package's sample, a Host button, an address field and a Join
// button, pressed in two editors that then play the identities' game together.
//

using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Threading.Tasks;
using HostAndJoin;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using Unity.Collections.LowLevel.Unsafe;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using PlayerID = PurrNet.PlayerID;
using Session = PurrNet.Cheetah.Session;

namespace MatchTransportTests
{
    // The package's sample scene (Samples~/HostAndJoin, which unity/tests/transports.mjs copies into the project as
    // importing the sample does), on top of the game's own
    public static class Menu
    {
        public const string Scene = "Assets/Samples/HostAndJoin/HostAndJoin.unity";

        public static IEnumerator Load(Action<HostJoinMenu> found)
        {
#if UNITY_EDITOR
            yield return UnityEditor.SceneManagement.EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Additive));
#else
            yield return SceneManager.LoadSceneAsync("HostAndJoin", LoadSceneMode.Additive);
#endif
            var scene = SceneManager.GetSceneByPath(Scene);
            Assert.IsTrue(scene.IsValid() && scene.isLoaded, $"{Scene} is loaded: the package's sample, with its scene (unity/tests/transports.mjs --only scene makes it)");
            // Not among the scene's roots: the menu keeps itself when a scene is loaded again
            var menu = UnityEngine.Object.FindAnyObjectByType<HostJoinMenu>();
            Assert.IsNotNull(menu, $"{Scene} has the menu");
            Assert.IsNotNull(menu.host, "its Host button is wired");
            Assert.IsNotNull(menu.address, "its address field is wired");
            Assert.IsNotNull(menu.join, "its Join button is wired");
            Assert.IsNotNull(menu.leave, "its Leave button is wired");
            Assert.IsNotNull(menu.invite, "its Copy Invite button is wired");
            Assert.IsNotNull(menu.status, "its line is wired");
            Assert.IsNotNull(UnityEngine.EventSystems.EventSystem.current, "it made the EventSystem a click needs, the game's scene having none");
            found(menu);
        }

        // A player by its number, as a test has it from the other editor's file: on a transport by itself PurrNet
        // has no players, and a player's id is its place in the match (PurrRunner.PlayerOf)
        public static PlayerID Player(uint number) => new PlayerID(number, false);
    }

    [Category("OneEditor")]
    public class PlainCallsTests : MatchFixture
    {
        [UnityTest]
        public IEnumerator SessionCallsFromPlainCSharpAreDoneAtTheFramesTurnInTheOrderAsked()
        {
            ushort port = FreePort(), second = FreePort();
            yield return Play(() => Loopback(port));
            Assert.AreEqual(0, runner.status.open);
            runner.NetworkState(out var state);
            Assert.AreEqual(PurrNetworkAsk.Idle, state.Ask);

            // Asked now: nothing has happened when the call returns
            Session.Open();
            Assert.AreEqual(1, runner.askedCount, "the runner holds what plain C# asked until its frame's turn");
            Assert.AreEqual(0, runner.status.open);
            runner.NetworkState(out state);
            Assert.AreEqual(PurrNetworkAsk.Idle, state.Ask, "the session isn't asked inside the call");
            // Done at the frame's turn: the first frame after the call runs with it
            yield return null;
            Assert.AreEqual(0, runner.askedCount);
            runner.NetworkState(out state);
            Assert.AreEqual(PurrNetworkAsk.Host, state.Ask, "the runner's next frame did it as it began");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            Assert.AreEqual($"127.0.0.1:{port}", runner.room, "as the same call in a view: on the transport's own port");
            Assert.AreEqual($"127.0.0.1:{port}", LoopbackMatchTransport.Bound(udp, true), "it listens on the loopback address and nowhere else");

            // Three calls in one method are done in the order they were made: out of the match, into a new one, and
            // that one opened on the port named. In another order the last match would not be open, or not there.
            Assert.IsFalse(Said("gone Left: "));
            Session.Leave();
            Session.Start();
            Session.Open(second);
            Assert.AreEqual(3, runner.askedCount);
            Assert.AreEqual($"127.0.0.1:{port}", runner.room, "nothing done yet");
            yield return Until(() => runner.status.open != 0 && runner.room == $"127.0.0.1:{second}", 30, $"the new match to be open on port {second}");
            Assert.IsTrue(Said("gone Left: "), "the game's own Disconnected handler heard the first match left, as it hears a view's Session.Leave()");
            Assert.AreEqual(PurrSessionState.Connected, runner.state);
            Assert.AreEqual(1, runner.status.server);

            // Close: the match goes on, and nobody else joins it
            Session.Close();
            yield return Until(() => runner.status.open == 0, 15, "the match to be closed to others");
            Assert.AreEqual(PurrSessionState.Connected, runner.state);
            // Leave alone: in no match, and the runner says why
            Session.Leave();
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be in no match");
            Assert.AreEqual(PurrDisconnect.Left, (PurrDisconnect)runner.status.reason, "what plain C# reads of a match that ended: the reason");
        }

        // 7777 is Purr's own port, which Session.Open() said where the game named none, and the transport took it
        // for none named: a game's Session.Open(7777) listened on the transport's own port
        [UnityTest]
        public IEnumerator APortOf7777TheGameNamesIsThePortItListensOn()
        {
            try { Hold(7777).Dispose(); }
            catch (System.Net.Sockets.SocketException) { Assert.Ignore("port 7777 is taken on this machine"); }
            ushort own = FreePort();
            yield return Play(() => Loopback(own));
            Session.Open(7777);
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            Assert.AreEqual("127.0.0.1:7777", runner.room, $"the port named, not the transport's own ({own})");
            Assert.AreEqual("127.0.0.1:7777", LoopbackMatchTransport.Bound(udp, true));
            Session.Leave();
            yield return Until(() => udp.listenerState == PurrNet.Transports.ConnectionState.Disconnected, 15, "the transport to stop listening");
        }

        [UnityTest]
        public IEnumerator AJoinNobodyAnswersIsReadFromTheRunnerAndHeardByTheGame()
        {
            var nobody = FreePort();
            LogAssert.ignoreFailingMessages = true;
            yield return Play(() => Loopback(FreePort()));
            Session.Join($"127.0.0.1:{nobody}");
            Assert.AreEqual(PurrSessionState.Connected, runner.state, "asked now: it still plays alone");
            yield return Until(() => carrier.Connects == 1, 15, "the transport to be asked to connect");
            yield return Until(() => Said("gone Failed") || Said("gone TimedOut"), 45, "the game to hear that nobody answered");
            // The game's Disconnected handler heard it, as for a view's call, and plain C# reads the same from the runner
            Assert.AreEqual(PurrSessionState.Offline, runner.state);
            var reason = (PurrDisconnect)runner.status.reason;
            Assert.IsTrue(reason == PurrDisconnect.Failed || reason == PurrDisconnect.TimedOut, $"the reason plain C# reads is why it ended: {reason}");
            StringAssert.Contains($"127.0.0.1:{nobody}", runner.message, "and its words name the address it tried");
            StringAssert.Contains("Check the address and port", runner.message, "and say what to check");
        }

        [UnityTest]
        public IEnumerator AnAwaitedCallSaysHowItWentOnATransportToo()
        {
            ushort port = FreePort(), nobody = FreePort();
            LogAssert.ignoreFailingMessages = true;
            yield return Play(() => Loopback(port));
            var opened = Session.OpenAsync();
            Assert.IsFalse(opened.IsCompleted);
            yield return Until(() => opened.IsCompleted, 30, "the match to be open");
            Assert.IsTrue(opened.Result.ok, opened.Result.message);
            Assert.AreEqual($"127.0.0.1:{port}", opened.Result.room, "what others join it by");
            Assert.AreEqual(1, Session.players.Count);
            var asked = Session.ConnectAsync($"127.0.0.1:{nobody}");
            yield return Until(() => asked.IsCompleted, 45, "to hear that nobody answered");
            Assert.IsFalse(asked.Result.ok);
            Assert.AreEqual((int)runner.status.reason, (int)asked.Result.reason);
            Assert.AreEqual(runner.message, asked.Result.message);
            StringAssert.Contains($"127.0.0.1:{nobody}", asked.Result.message);
            Assert.AreEqual(0, Session.players.Count);
        }

        [UnityTest]
        public IEnumerator ACallOnAnotherThreadOrWithNoGameIsRefusedInWords()
        {
            // No game runs yet: the scene has no runner. (Open and Join wait for the level a menu loads)
            Assert.IsNull(PurrRunner.current, "no runner before the test makes one");
            var none = Assert.Throws<InvalidOperationException>(() => Session.Leave());
            StringAssert.Contains("Session.Leave needs a running game", none.Message);
            StringAssert.Contains("PurrRunner", none.Message, "it says what is missing");
            StringAssert.Contains("Start or later", none.Message, "and when to call");

            // Outside Play nothing takes the calls: the package's runtime does from the moment a program starts
            // playing. As an editor script finds it, here with what takes them put aside for one call.
            var hook = typeof(PurrNet.Cheetah.PlainCSharp).GetField("Requests", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Static);
            Assert.IsNotNull(hook, "PlainCSharp keeps what takes Session's calls");
            var takes = hook.GetValue(null);
            Assert.IsNotNull(takes, "the package's runtime takes Session's calls while a program plays");
            hook.SetValue(null, null);
            try
            {
                var outside = Assert.Throws<InvalidOperationException>(() => Session.Join("127.0.0.1:1"));
                StringAssert.Contains("Session.Join was called before the game started", outside.Message);
                StringAssert.Contains("during Play", outside.Message, "it says when to call");
            }
            finally
            {
                hook.SetValue(null, takes);
            }

            yield return Play(() => Loopback(FreePort()));
            // Another thread: refused there, in words, and nothing is asked
            var task = Task.Run<Exception>(() =>
            {
                try
                {
                    Session.Open();
                    return null;
                }
                catch (Exception e)
                {
                    return e;
                }
            });
            yield return Until(() => task.IsCompleted, 30, "the other thread's call to return");
            Assert.IsInstanceOf<InvalidOperationException>(task.Result, "a call off the main thread throws where it is made");
            StringAssert.Contains("Session.Open must be called on Unity's main thread", task.Result.Message);
            StringAssert.Contains("Update", task.Result.Message, "it says what to do");
            Assert.AreEqual(0, runner.askedCount);
            yield return null;
            yield return null;
            Assert.AreEqual(0, runner.status.open, "nothing was asked of the session");

            // What a call can't mean is said at the call
            StringAssert.Contains("Session.Join needs a code", Assert.Throws<ArgumentException>(() => Session.Join(" ")).Message);
            StringAssert.Contains("Session.Connect needs an address", Assert.Throws<ArgumentException>(() => Session.Connect("")).Message);
            StringAssert.Contains("port from 0 to 65535", Assert.Throws<ArgumentOutOfRangeException>(() => Session.Open(70000)).Message);
            StringAssert.Contains("Session.Kick needs a player", Assert.Throws<ArgumentException>(() => Session.Kick(default, "Out.")).Message);
            StringAssert.Contains("Session.Unban needs a player", Assert.Throws<ArgumentException>(() => Session.Unban(default)).Message);
            Assert.AreEqual(0, runner.askedCount, "and none of them was asked");
        }

        // Joining a match loads its scene again, and the menu in it with it: the one with what was typed and said stays,
        // and the scene's new one goes
        [UnityTest]
        public IEnumerator TheSamplesMenuStaysWhenItsSceneIsLoadedAgain()
        {
            yield return Play(() => Loopback(FreePort()));
            HostJoinMenu menu = null;
            yield return Menu.Load(found => menu = found);
            menu.address.text = "K7QF2M";
            yield return SceneManager.UnloadSceneAsync(SceneManager.GetSceneByPath(Menu.Scene));
            Assert.IsTrue(menu != null, "the menu outlives its scene");
            HostJoinMenu again = null;
            yield return Menu.Load(found => again = found);
            Assert.AreSame(menu, again, "the scene's new menu went, and the first is the one there is");
            yield return null; // Destroyed at the end of its frame
            Assert.AreEqual(1, SceneObjects.All<HostJoinMenu>(true).Length);
            Assert.AreEqual("K7QF2M", again.address.text);
            yield return Until(() => menu.status.text == "Playing alone.", 15, "its line to go on");
            Assert.IsFalse(menu.invite.gameObject.activeSelf, "nothing to invite anyone to");

            var copied = GUIUtility.systemCopyBuffer;
            try
            {
                menu.host.onClick.Invoke();
                yield return Until(() => runner.room.Length > 0 && menu.invite.gameObject.activeSelf, 30, "the room to be there, and its invite's button");
                // Windows gives no program the clipboard while the machine is locked, as one left to run tests is
                GUIUtility.systemCopyBuffer = "a clipboard";
                var clipboard = GUIUtility.systemCopyBuffer == "a clipboard";
                menu.invite.onClick.Invoke();
                if (clipboard) Assert.AreEqual(runner.room, GUIUtility.systemCopyBuffer, "outside a browser the invite is what others type");
                StringAssert.Contains("copied", menu.status.text);
            }
            finally
            {
                GUIUtility.systemCopyBuffer = copied;
                UnityEngine.Object.Destroy(menu.gameObject);
            }
        }

        // Every member of the simulation's API a plain method can call and that isn't a request of Session's: an
        // exception that names the member, says whose it is and where it may be called, and what plain C# has in
        // its place where it has something. Never a NullReferenceException from `throw null`.
        [Test]
        public void TheSimulationsMembersSayWhoseTheyAreWherePlainCSharpCallsOne()
        {
            // PCS0588 rejects a direct read. Exercise the runtime fallback for an already compiled caller.
            var getter = typeof(PurrNet.Cheetah.Match).GetProperty("deltaTime").GetGetMethod();
            var deltaTime = (Func<float>)Delegate.CreateDelegate(typeof(Func<float>), getter);
            var cases = new (string member, Action call, string instead)[]
            {
                ("Math.Sin", () => PurrNet.Cheetah.Math.Sin(1f), "Unity.Mathematics.math"),
                ("Match.deltaTime", () => deltaTime(), "UnityEngine.Time"),
                ("Debug.Log", () => PurrNet.Cheetah.Builtins.Debug.Log("x"), "UnityEngine.Debug"),
                ("Session.Unwatch", () => Session.Unwatch(), "[View, Native]"),
                ("Session.Watch", () => Session.Watch(default(Unity.Mathematics.float2), default(Unity.Mathematics.float2)), "[View, Native]"),
                ("Wait.Ticks", () => PurrNet.Cheetah.Wait.Ticks(1), null),
                ("Random.NextInt", () => default(PurrNet.Cheetah.Builtins.Random).NextInt(), "never to decide match results"),
                ("Application.Quit", () => PurrNet.Cheetah.Builtins.Application.Quit(), "UnityEngine.Application"),
            };
            foreach (var (member, call, instead) in cases)
            {
                var thrown = Assert.Throws<InvalidOperationException>(() => call(), $"{member} from plain C#");
                StringAssert.StartsWith($"{member} only works in simulated code", thrown.Message);
                var where = instead == "[View, Native]" ? "in a static [View, Native] method" : "[Simulate], [On<T>] or [Command]";
                StringAssert.Contains(where, thrown.Message, "it says where the call may be made");
                if (instead != null) StringAssert.Contains(instead, thrown.Message, $"{member} says what plain C# has in its place");
            }
            // A constructor, a property of a value and a generic type's member, each by its name
            StringAssert.StartsWith("Random.Random only works in simulated code", Assert.Throws<InvalidOperationException>(() => new PurrNet.Cheetah.Builtins.Random(7)).Message);
            StringAssert.StartsWith("Mesh<V>.vertices only works in simulated code", Assert.Throws<InvalidOperationException>(() => { var unused = default(PurrNet.Cheetah.Mesh<PurrNet.Cheetah.Vertex>).vertices; }).Message);
        }

        // The same walk purr-cs's `plain-members` makes over the stand-in for UnityEngine it is compiled with, here over
        // the package as this editor compiled it: PlainMembers.cs, which unity/tests/transports.mjs copies beside this file.
        [Test]
        public void EveryMemberAnswersPlainCSharpOrSaysWhereItBelongs()
        {
            // On an object that is off, so nothing of a component's own runs and no match hears of it
            var holder = new GameObject("Members") { hideFlags = HideFlags.HideAndDontSave };
            holder.SetActive(false);
            var made = PlainMembers.Make;
            try
            {
                PlainMembers.Known = new[] { typeof(Identities.Health) };
                PlainMembers.Make = type =>
                {
                    if (!typeof(Component).IsAssignableFrom(type)) return made(type);
                    var one = new GameObject(type.Name) { hideFlags = HideFlags.HideAndDontSave };
                    one.transform.SetParent(holder.transform);
                    return one.AddComponent(type);
                };
                var api = typeof(PurrNet.Cheetah.Match).Assembly;
                Assert.AreEqual("", string.Join("\n", PlainMembers.Silent(api)), "members that do nothing in plain C# and don't say so");
                Assert.AreEqual("", string.Join("\n", PlainMembers.Missaid(api)), "members that say it wrong");
            }
            finally
            {
                PlainMembers.Make = made;
                PlainMembers.Known = Type.EmptyTypes;
                UnityEngine.Object.DestroyImmediate(holder);
            }
        }
    }

    // The menu's two editors: unity/tests/transports.mjs starts one for each, as for TwoEditorsTests.cs, whose file of
    // lines they share (Role). The host presses Host; the client types the address the host's line shows and presses
    // Join; they play; the host sends the client out with Session.Kick from plain C#; the host presses Leave.
    [Category("MenuHost")]
    public class MenuHostTests : MatchFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator HostsFromTheMenusButton()
        {
            var role = Role.Read("host");
            yield return Play(() => Loopback(role.port), null, 300);
            HostJoinMenu menu = null;
            yield return Menu.Load(found => menu = found);
            yield return Until(() => menu.status.text == "Playing alone.", 15, "the menu's line to say the game plays alone");
            menu.leave.onClick.Invoke();
            yield return Until(() => runner.state == PurrSessionState.Offline && menu.status.text.StartsWith("Not in a match."), 15, "Leave to leave it in no match, and the line to say what starts one");

            // In no match, Host starts one that others can join
            menu.host.onClick.Invoke();
            Assert.AreEqual(0, runner.status.open, "a button's handler asks; the frame's turn does it");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            Assert.AreEqual($"127.0.0.1:{role.port}", runner.room);
            Assert.AreEqual($"127.0.0.1:{role.port}", LoopbackMatchTransport.Bound(udp, true), "it listens on the loopback address and nowhere else");
            yield return Until(() => menu.status.text == "Hosting. Others join with: " + runner.room, 15, "the menu's line to say what others join with");
            role.Write($"room {runner.room}");

            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the other editor's player to join the match");
            role.Write("joined");

            // The client hashes its verified ticks, then this machine sends it out: plain C#, as a lobby's button would
            yield return Until(() => role.Peer("hashed") != null, Role.Patience, "the client's file to have the hashes of its verified ticks");
            var player = uint.Parse(role.Peer("connected"), CultureInfo.InvariantCulture);
            Assert.AreNotEqual(runner.status.player, player);
            Session.Kick(Menu.Player(player), "Out you go.");
            yield return Until(() => Said("roster 2 joined 1 left"), 30, "the kicked player to be out of the match");
            role.Write("kicked");
            Assert.AreEqual(PurrSessionState.Connected, runner.state, "the match goes on without it");
            Assert.AreNotEqual(0, runner.status.open);

            // The ticks the client verified, by their worlds' hashes, against this machine's own of them
            var theirs = role.PeerHashes();
            Assert.GreaterOrEqual(theirs.Count, 20, "the client hashed its last verified ticks");
            Assert.IsTrue(runner.Pause(), "time travel pauses the match to show its kept ticks");
            var same = 0;
            foreach (var pair in theirs)
            {
                Assert.IsTrue(runner.ShowTick(pair.Key), $"this machine kept tick {pair.Key} (it has {runner.travel.first} to {runner.travel.last})");
                Assert.AreEqual(pair.Value.ToString("x16"), runner.travel.hash.ToString("x16"), $"the client's world after tick {pair.Key} hashes as the server's");
                Assert.AreNotEqual(0ul, runner.travel.hash);
                same++;
            }
            Assert.IsTrue(runner.Resume());
            role.Write($"same {same}");
            Debug.Log($"[measured] a match of two editors made with the sample's Host and Join buttons, PurrNet's UDP on 127.0.0.1, Unity {Application.unityVersion}: {same} verified ticks hash the same on both, and the host's Session.Kick from plain C# sent the client out with its message");

            // Leave: the match it hosted is over, and it's in none
            yield return Until(() => role.Peer("out") != null, Role.Patience, "the client to say it's in no match");
            menu.leave.onClick.Invoke();
            yield return Until(() => Said("gone Left: "), 15, "the game to hear its match left");
            yield return Until(() => runner.state == PurrSessionState.Offline && menu.status.text.StartsWith("Not in a match."), 30, "to be in no match");
            yield return Until(() => udp.listenerState == PurrNet.Transports.ConnectionState.Disconnected, 15, "the transport to stop listening once the match was left");
            role.Write("done");
        }
    }

    [Category("MenuClient")]
    public class MenuClientTests : MatchFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator JoinsFromTheMenusButton()
        {
            var role = Role.Read("client");
            yield return Play(() => Loopback(FreePort()), null, 300);
            HostJoinMenu menu = null;
            yield return Menu.Load(found => menu = found);

            // Join with nothing typed asks nothing, and says what to type
            menu.address.text = "  ";
            menu.join.onClick.Invoke();
            Assert.AreEqual(0, runner.askedCount);
            StringAssert.Contains("Type the address", menu.status.text);

            // What the host's line shows, typed into the field
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to open its match and say the room");
            menu.address.text = " " + room + " ";
            menu.join.onClick.Invoke();
            Assert.AreEqual(1, runner.askedCount, "a button's handler asks; the frame's turn does it");
            Assert.AreEqual(1, runner.status.server, "it still plays alone when the handler returns");
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, $"to be in the match at {room}");
            StringAssert.StartsWith("127.0.0.1:", LoopbackMatchTransport.Bound(udp, false), "its socket is on the loopback address and nowhere else");
            Assert.IsTrue(Said("here"), "the game's own Connected handler heard it, as it hears a view's Session.Join");
            yield return Until(() => menu.status.text.StartsWith("In the match at " + room, StringComparison.Ordinal), 15, "the menu's line to say where it plays");
            yield return Until(() => Said("roster 2 joined 0 left"), 30, "the match's world to show both players");
            role.Write($"connected {runner.status.player}");

            // The match goes on: ticks the server confirmed, each checked against its hash as it came
            var from = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick >= from + 100, 120, "100 more ticks to be verified");
            Assert.AreEqual("0 resyncs and 0 world resends", WorldsAgain(), "the server sent this machine the world once, as it joined");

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

            // The host sends it out: plain C# reads why from the runner, and the menu's line is the host's message
            yield return Until(() => runner.state == PurrSessionState.Offline, 60, "to be sent out of the match");
            Assert.AreEqual(PurrDisconnect.Kicked, (PurrDisconnect)runner.status.reason);
            Assert.AreEqual("Out you go.", runner.message);
            yield return Until(() => Said("gone Kicked: Out you go."), 15, "the game's own Disconnected handler to hear the same");
            yield return Until(() => menu.status.text == "Out you go.", 15, "the menu's line to say the host's message");

            // Sent out, it's in no match, and none starts by itself
            for (var i = 0; i < 60; i++)
            {
                Assert.AreEqual(PurrSessionState.Offline, runner.state, "no match starts by itself");
                yield return null;
            }
            Assert.AreEqual(PurrNet.Transports.ConnectionState.Disconnected, Net.clientState);
            role.Write("out");
            yield return Until(() => role.Peer("done") != null, Role.Patience, "the host to finish");
            role.Write("done");
        }
    }

#if UNITY_EDITOR
    // Makes the sample's scene, which is checked in beside its script (the package's Samples~/HostAndJoin): a canvas
    // with the menu's six controls and the script that reads them. Run by `unity/tests/transports.mjs --only scene`,
    // which copies what this writes back into the package; the tests above load the copy that is checked in.
    public static class HostAndJoinScene
    {
        static readonly Color panel = new Color(0.1f, 0.11f, 0.13f, 0.85f);
        static readonly Color control = new Color(0.22f, 0.24f, 0.28f, 1f);
        static readonly Color ink = new Color(0.93f, 0.93f, 0.93f, 1f);
        static readonly Color faint = new Color(0.6f, 0.6f, 0.6f, 1f);

        public static void Make()
        {
            var scene = UnityEditor.SceneManagement.EditorSceneManager.NewScene(UnityEditor.SceneManagement.NewSceneSetup.EmptyScene, UnityEditor.SceneManagement.NewSceneMode.Single);
            var font = Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");
            if (font == null) throw new InvalidOperationException("This editor has no LegacyRuntime.ttf, the font the sample's lines are written in");

            var root = new GameObject("Host and Join", typeof(RectTransform), typeof(Canvas), typeof(UnityEngine.UI.CanvasScaler), typeof(UnityEngine.UI.GraphicRaycaster));
            root.GetComponent<Canvas>().renderMode = RenderMode.ScreenSpaceOverlay;
            var scaler = root.GetComponent<UnityEngine.UI.CanvasScaler>();
            scaler.uiScaleMode = UnityEngine.UI.CanvasScaler.ScaleMode.ScaleWithScreenSize;
            scaler.referenceResolution = new Vector2(800, 600);

            var box = Place(new GameObject("Menu", typeof(RectTransform), typeof(UnityEngine.UI.Image)), root.transform, 16, -16, 404, 148);
            box.GetComponent<UnityEngine.UI.Image>().color = panel;

            var menu = root.AddComponent<HostJoinMenu>();
            menu.host = Button("Host", box, 12, -12, 100, 36, font);
            menu.address = Field("Address", "the host's address", box, 124, -12, 168, 36, font);
            menu.join = Button("Join", box, 304, -12, 88, 36, font);
            menu.leave = Button("Leave", box, 12, -60, 100, 36, font);
            menu.invite = Button("Copy Invite", box, 12, -104, 100, 32, font);
            menu.status = Line("Status", "", box, 124, -60, 268, 76, font, ink, TextAnchor.UpperLeft);

            UnityEditor.SceneManagement.EditorSceneManager.SaveScene(scene, Menu.Scene);
            Debug.Log($"[made] {Menu.Scene}");
        }

        // Placed from its parent's top left corner, as a page is laid out
        static RectTransform Place(GameObject item, Transform parent, float x, float y, float width, float height)
        {
            var rect = item.GetComponent<RectTransform>();
            rect.SetParent(parent, false);
            rect.anchorMin = rect.anchorMax = rect.pivot = new Vector2(0, 1);
            rect.anchoredPosition = new Vector2(x, y);
            rect.sizeDelta = new Vector2(width, height);
            return rect;
        }

        static UnityEngine.UI.Text Line(string name, string words, Transform parent, float x, float y, float width, float height, Font font, Color color, TextAnchor anchor)
        {
            var rect = Place(new GameObject(name, typeof(RectTransform), typeof(UnityEngine.UI.Text)), parent, x, y, width, height);
            var text = rect.GetComponent<UnityEngine.UI.Text>();
            text.font = font;
            text.fontSize = 14;
            text.color = color;
            text.alignment = anchor;
            text.text = words;
            text.raycastTarget = false;
            return text;
        }

        static UnityEngine.UI.Button Button(string name, Transform parent, float x, float y, float width, float height, Font font)
        {
            var rect = Place(new GameObject(name, typeof(RectTransform), typeof(UnityEngine.UI.Image), typeof(UnityEngine.UI.Button)), parent, x, y, width, height);
            rect.GetComponent<UnityEngine.UI.Image>().color = control;
            Line("Text", name, rect, 0, 0, width, height, font, ink, TextAnchor.MiddleCenter);
            return rect.GetComponent<UnityEngine.UI.Button>();
        }

        static UnityEngine.UI.InputField Field(string name, string hint, Transform parent, float x, float y, float width, float height, Font font)
        {
            var rect = Place(new GameObject(name, typeof(RectTransform), typeof(UnityEngine.UI.Image), typeof(UnityEngine.UI.InputField)), parent, x, y, width, height);
            rect.GetComponent<UnityEngine.UI.Image>().color = control;
            var field = rect.GetComponent<UnityEngine.UI.InputField>();
            var placeholder = Line("Placeholder", hint, rect, 8, 0, width - 16, height, font, faint, TextAnchor.MiddleLeft);
            placeholder.fontStyle = FontStyle.Italic;
            var text = Line("Text", "", rect, 8, 0, width - 16, height, font, ink, TextAnchor.MiddleLeft);
            text.supportRichText = false;
            field.textComponent = text;
            field.placeholder = placeholder;
            field.lineType = UnityEngine.UI.InputField.LineType.SingleLine;
            return field;
        }
    }
#endif
}
