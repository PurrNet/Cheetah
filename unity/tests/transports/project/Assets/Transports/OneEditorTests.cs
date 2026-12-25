// What one editor shows of the adapter to PurrNet's transports (the package's Runtime/Transports): which transport a
// game's matches go on with nothing wired, that a match opened on one listens and says the address others join by,
// and that what goes wrong on a transport reaches the game as its session's reason, in words. A match between two
// machines is TwoEditorsTests.cs's.
//
// Nothing here opens a match on the plain Match Transport: PurrNet's UDP Transport listens on every interface of the
// machine, and these tests keep to the loopback address (LoopbackMatchTransport.cs).

using System.Collections;
using System.Net;
using System.Net.Sockets;
using Identities;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;

namespace MatchTransportTests
{
    [Category("OneEditor")]
    public class OneEditorTests : MatchFixture
    {
        [UnityTest]
        public IEnumerator ATransportInTheSceneCarriesTheGamesMatches()
        {
            UDPTransport placed = null;
            yield return Play(() => placed = Make("Network").AddComponent<UDPTransport>());
            // Nothing was wired: the transport got a Match Transport beside it, which is the runner's network
            var found = runner.network as PurrMatchTransport;
            Assert.IsNotNull(found, "a PurrNet transport in the open scenes gets a Match Transport, which is the runner's network");
            Assert.AreSame(placed.gameObject, found.gameObject);
            Assert.AreSame(placed, found.Transport);
            Assert.AreEqual(1, SceneObjects.All<PurrMatchTransport>().Length);
            runner.NetworkState(out var state);
            Assert.AreEqual(1, state.supplied, "the game was told Unity supplies its network");
            Assert.AreEqual(1023u, state.datagram, "UDP Transport carries 1,023 bytes unreliably from a connection's first moment");
            Assert.AreEqual(1023, found.Datagram);
            // No match asked for it yet: nothing listens
            Assert.AreEqual(PurrNetworkAsk.Idle, state.Ask);
            Assert.AreEqual(ConnectionState.Disconnected, placed.listenerState);
            Assert.AreEqual(ConnectionState.Disconnected, placed.clientState);
            Assert.AreEqual(PurrNetworkAsk.Idle, found.Doing);
            // The scene's object outlasts the scenes the match unloads, as the runner does
            Assert.AreEqual("DontDestroyOnLoad", placed.gameObject.scene.name);
            // ...and the game plays alone meanwhile, as it does with no transport
            var from = launcher.transform.localPosition;
            yield return Until(() => launcher.transform.localPosition.x > from.x + 0.2f, 15, "the Launcher's Mover to move it");
            Assert.IsTrue(Said("roster 1 joined 0 left"), $"this machine's own player is in its match:\n{Everything}");
        }

        [UnityTest]
        public IEnumerator ATransportBesideTheRunnerIsTheOneWhateverElseTheSceneHas()
        {
            UDPTransport own = null;
            yield return Play(() =>
            {
                Make("One").AddComponent<UDPTransport>();
                Make("Two").AddComponent<UDPTransport>();
            }, purr => own = purr.AddComponent<UDPTransport>());
            var found = runner.network as PurrMatchTransport;
            Assert.IsNotNull(found);
            Assert.AreSame(runner.gameObject, found.gameObject);
            Assert.AreSame(own, found.Transport);
        }

        [UnityTest]
        public IEnumerator SeveralTransportsAndNothingToSayWhichLeaveTheGameOnItsOwnNetwork()
        {
            LogAssert.Expect(LogType.Warning, new System.Text.RegularExpressions.Regex("2 PurrNet transports and none is chosen"));
            yield return Play(() =>
            {
                Make("One").AddComponent<UDPTransport>();
                Make("Two").AddComponent<UDPTransport>();
            });
            Assert.IsNull(runner.network);
            runner.NetworkState(out var state);
            Assert.AreEqual(0, state.supplied);
        }

        [UnityTest]
        public IEnumerator AMatchTransportThatNamesItsTransportIsTheOne()
        {
            UDPTransport named = null;
            PurrMatchTransport placed = null;
            yield return Play(() =>
            {
                Make("One").AddComponent<UDPTransport>();
                named = Make("Two").AddComponent<UDPTransport>();
                placed = Make("Match").AddComponent<PurrMatchTransport>();
                placed.transport = named;
                placed.datagram = 900;
            });
            Assert.AreSame(placed, runner.network);
            Assert.AreSame(named, placed.Transport);
            runner.NetworkState(out var state);
            Assert.AreEqual(900u, state.datagram, "the Datagram field says what the transport carries where the project knows better");
        }

        [UnityTest]
        public IEnumerator WithNoTransportTheGamePlaysAloneAsBefore()
        {
            yield return Play(null);
            Assert.IsNull(runner.network);
            runner.NetworkState(out var state);
            Assert.AreEqual(0, state.supplied);
            var from = launcher.transform.localPosition;
            yield return Until(() => launcher.transform.localPosition.x > from.x + 0.2f, 15, "the Launcher's Mover to move it");
            // A Match Transport enabled while the game runs carries the matches opened from then on
            var port = FreePort();
            Loopback(port);
            Assert.AreSame(carrier, runner.network, "a Match Transport added while the game runs is its network from then on");
            runner.NetworkState(out state);
            Assert.AreEqual(1, state.supplied);
            Assert.AreEqual(1023u, state.datagram);
        }

        // A machine that leaves its match is in none for a while, with the scene it played in the only one loaded,
        // which Unity doesn't unload. The next match has that scene too, and it's the same instance:
        // one instance of the scene and one Launcher, the one
        // the first match showed, now the new match's, in the active scene.
        [UnityTest]
        public IEnumerator TheSceneOfAMatchThatWasLeftIsTheNextMatchsToo()
        {
            yield return Play(null);
            Assert.AreEqual(1, Instances(), "one instance of the scene as the game starts");
            Assert.AreEqual(1, Launchers(), "and its one Launcher");
            var played = launcher.scene;
            Assert.IsTrue(runner.Request(PurrRequest.Leave), "leaving the match it plays alone");
            yield return Until(() => !Shown(launcher), 30, "the match that was left to show nothing");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(1, Instances(), "the scene stays while it is the only one loaded");
            Assert.IsTrue(runner.Request(PurrRequest.Start), "starting a match again");
            Identities.Launcher shown = null;
            yield return Until(() => (shown = ShownLauncher()) != null, 60, "the new match to show its scene's Launcher");
            Assert.AreSame(launcher, shown.gameObject, "the new match's Launcher is the one the first match showed");
            Assert.AreEqual(played, shown.gameObject.scene, "...in the scene it was played in, kept");
            for (var i = 0; i < 30; i++) yield return null;
            Assert.AreEqual(1, Instances(), "one instance of the scene");
            Assert.AreEqual(1, Launchers(), "one Launcher");
            Assert.AreSame(shown, ShownLauncher(), "the match's Launcher is shown still");
            Assert.AreEqual(SceneManager.GetActiveScene(), shown.gameObject.scene, "the active scene is the one the match shows");
            var from = shown.transform.localPosition;
            yield return Until(() => shown.transform.localPosition.x > from.x + 0.2f, 15, "the new match's Mover to move the Launcher");

            // A scene that stayed and then went by another's hand (a scene loaded alone, which unloads every other)
            // is nothing the runner unloads again: Unity throws for a scene that is not loaded
            Assert.IsTrue(runner.Request(PurrRequest.Leave), "leaving the second match");
            yield return Until(() => ShownLauncher() == null, 30, "the second match to show nothing");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(1, Instances(), "its scene stays as the first one's did");
            yield return SceneManager.LoadSceneAsync(Arena, LoadSceneMode.Single);
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(1, Instances(), "the scene loaded alone is the one there is");
            Assert.IsTrue(runner != null && runner.running, "the runner outlives the scenes");
        }

        // What the match shows that is no scene's own, a GameObject made from a prefab, is put at the top of the
        // active scene. Where the match unloads that scene and it stays as the only one loaded, such a GameObject
        // moves to the next scene that is loaded (here by the test's own hand, as a game's code loads a menu), and
        // the scene that came is the active one from the moment it is loaded, so what wakes from then on is put
        // in it and not in the one on its way out.
        [UnityTest]
        public IEnumerator WhatTheMatchShowsMovesOutOfASceneThatGoes()
        {
            yield return Play(null);
            var first = launcher.scene;
            Assert.IsTrue(runner.SendCommand("RosterMark", default(PurrEntityId), null), "the test game's command for a ball that stays");
            Identities.Ball mark = null;
            yield return Until(() => (mark = Object.FindAnyObjectByType<Identities.Ball>()) != null && Shown(mark.gameObject), 30, "the match to show the ball");
            Assert.IsNull(mark.transform.parent, "made from a prefab for an entity with no parent, it is at the top of a scene");
            Assert.AreEqual(first, mark.gameObject.scene, "the active one");

            // The match unloads its scene: every scene of its own but one that is none of the project's
            Assert.IsTrue(runner.SendCommand("UnityEngine.OpenScene", default(PurrEntityId), new object[] { 1000000, true }));
            yield return Until(() => !Shown(launcher), 30, "the match to unload its scene");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.IsTrue(first.isLoaded, "Unity unloads no scene that is the only one loaded");
            Assert.IsTrue(mark != null && Shown(mark.gameObject), "the ball is the match's, and shown still");

            // Another scene comes, loaded by hand
            Scene came = default, activeAsItCame = default;
            UnityEngine.Events.UnityAction<Scene, LoadSceneMode> loaded = (scene, mode) =>
            {
                came = scene;
                activeAsItCame = SceneManager.GetActiveScene();
            };
            SceneManager.sceneLoaded += loaded;
            yield return SceneManager.LoadSceneAsync(Arena, LoadSceneMode.Additive);
            SceneManager.sceneLoaded -= loaded;
            Assert.IsTrue(came.IsValid() && came != first, "a scene was loaded");
            yield return Until(() => !first.isLoaded, 30, "the scene the match unloaded to go as another came");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(1, Instances(), "one instance of the scene: the one loaded by hand");
            Assert.IsTrue(mark != null, "the ball's GameObject did not go with the scene it was in");
            Assert.IsTrue(Shown(mark.gameObject), "and the match shows it still");
            Assert.AreEqual(came, mark.gameObject.scene, "it is in the scene that came");
            Assert.AreEqual(came, activeAsItCame, "the scene that came was the active one as soon as it was loaded");
            Assert.AreEqual(came, SceneManager.GetActiveScene());
        }

        [UnityTest]
        public IEnumerator OpeningAMatchListensOnTheTransportAndSaysTheAddressOthersJoinBy()
        {
            var port = FreePort();
            yield return Play(() => Loopback(port));
            Assert.AreSame(carrier, runner.network);
            Assert.AreEqual(0, runner.status.open);
            Assert.IsTrue(runner.Request(PurrRequest.Open), "as the game's Session.Open()");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            Assert.AreEqual($"127.0.0.1:{port}", runner.room, "Session.room is what others give Session.Join");
            Assert.AreEqual(ConnectionState.Connected, udp.listenerState);
            Assert.AreEqual(1, carrier.Listens);
            Assert.AreEqual(PurrNetworkAsk.Host, carrier.Doing);
            Assert.IsTrue(carrier.Up);
            Assert.AreEqual($"127.0.0.1:{port}", LoopbackMatchTransport.Bound(udp, true), "the test's transport listens on the loopback address and nowhere else");
            Assert.AreEqual(1, runner.status.server);
            // The match goes on as it was: the same world, now open
            var from = launcher.transform.localPosition;
            yield return Until(() => launcher.transform.localPosition.x > from.x + 0.2f, 15, "the Launcher's Mover to move it");
            Assert.AreEqual(1, carrier.Listens, "it listens once for a match");
            // Leaving the match stops the transport, and the port is free again
            Assert.IsTrue(runner.Request(PurrRequest.Leave));
            yield return Until(() => udp.listenerState == ConnectionState.Disconnected, 15, "the transport to stop listening once the match was left");
            Assert.AreEqual(PurrNetworkAsk.Idle, carrier.Doing);
            using (Hold(port)) { }
        }

        [UnityTest]
        public IEnumerator APortTheGameNamesIsThePortItListensOn()
        {
            var own = FreePort();
            var asked = FreePort();
            yield return Play(() => Loopback(own));
            Assert.IsTrue(runner.Request(PurrRequest.Open, null, asked), "as the game's Session.Open(port)");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            Assert.AreEqual($"127.0.0.1:{asked}", runner.room);
            Assert.AreEqual($"127.0.0.1:{asked}", LoopbackMatchTransport.Bound(udp, true));
        }

        [UnityTest]
        public IEnumerator APortThatIsTakenEndsTheMatchSayingSo()
        {
            var port = FreePort();
            using var taken = Hold(port);
            LogAssert.ignoreFailingMessages = true; // LiteNetLib says the bind failed as an error of its own
            yield return Play(() => Loopback(port));
            Assert.IsTrue(runner.Request(PurrRequest.Open));
            yield return Until(() => Said("gone Failed"), 30, "the game to hear that its match couldn't open");
            var heard = Line("gone Failed");
            StringAssert.Contains($"UDPTransport couldn't listen on port {port}", heard);
            StringAssert.Contains("Another program may be using it", heard);
            StringAssert.Contains("Session.Open(port)", heard, "it says what to do");
            Assert.AreEqual(0, runner.status.open);
            Assert.AreEqual(ConnectionState.Disconnected, udp.listenerState);
        }

        [UnityTest]
        public IEnumerator AnAddressNobodyAnswersAtEndsTheJoinSayingSo()
        {
            var nobody = FreePort();
            LogAssert.ignoreFailingMessages = true;
            yield return Play(() => Loopback(FreePort()));
            yield return Until(() => runner.status.server != 0, 15, "the match it plays alone, which the join replaces");
            var before = runner.status.disconnects;
            Assert.IsTrue(runner.Request(PurrRequest.Join, $"127.0.0.1:{nobody}"), "as the game's Session.Join(address)");
            yield return Until(() => carrier.Connects == 1, 15, "the transport to be asked to connect");
            Assert.AreEqual(PurrNetworkAsk.Join, carrier.Doing);
            StringAssert.StartsWith("127.0.0.1:", LoopbackMatchTransport.Bound(udp, false), "the test's client socket is on the loopback address and nowhere else");
            // Joining ends the match this machine played alone first, with nothing said: the game
            // hears the failed join alone, and Session.Disconnected, which counts the status' disconnects, once
            yield return Until(() => Said("gone Failed") || Said("gone TimedOut"), 45, "the game to hear that nobody answered");
            Assert.IsFalse(Said("gone Left"), "the match it played alone, which the join replaced, isn't heard as a leave");
            Assert.AreEqual(1, Times("gone "), "one Disconnected: the join's failure");
            Assert.AreEqual(before + 1, runner.status.disconnects, "Session.Disconnected hears one match gone");
            var heard = Line("gone Failed") ?? Line("gone TimedOut");
            StringAssert.Contains($"127.0.0.1:{nobody}", heard, "it names the address it tried");
            StringAssert.Contains("Check the address and port", heard, "it says what to check");
            Assert.AreEqual(PurrSessionState.Offline, runner.state);
        }

        [Test]
        public void WhatJoinTakesAndWhatAHostSaysOfItself()
        {
            Assert.AreEqual(("192.168.1.5", (ushort)5000), LoopbackMatchTransport.SplitOf("192.168.1.5:5000", 7));
            Assert.AreEqual(("192.168.1.5", (ushort)7), LoopbackMatchTransport.SplitOf("192.168.1.5", 7), "no port said: the transport's own");
            Assert.AreEqual(("host.example", (ushort)9000), LoopbackMatchTransport.SplitOf(" host.example:9000 ", 7));
            Assert.AreEqual(("::1", (ushort)5000), LoopbackMatchTransport.SplitOf("[::1]:5000", 7));
            Assert.AreEqual(("::1", (ushort)7), LoopbackMatchTransport.SplitOf("[::1]", 7));
            Assert.AreEqual(("fe80::1", (ushort)7), LoopbackMatchTransport.SplitOf("fe80::1", 7), "a bare IPv6 address has more colons than one, and no port");
            Assert.AreEqual(("host", (ushort)7), LoopbackMatchTransport.SplitOf("host:lots", 7), "a port that is no number is the transport's own");
            Assert.AreEqual(("host", (ushort)7), LoopbackMatchTransport.SplitOf("host:70000", 7), "and so is one past 65535");
            Assert.AreEqual(("", (ushort)7), LoopbackMatchTransport.SplitOf("", 7));
            Assert.AreEqual(("", (ushort)7), LoopbackMatchTransport.SplitOf(null, 7));
            // This machine on its network, as a host on the plain adapter says it in Session.room with the port
            Assert.IsTrue(IPAddress.TryParse(LoopbackMatchTransport.Local, out var local), "a host's own address is an address");
            Assert.AreEqual(AddressFamily.InterNetwork, local.AddressFamily, "an IPv4 one, as PurrNet's UDP is joined by");
        }

        [UnityTest]
        public IEnumerator ATransportThatGoesUnderAMatchEndsItSayingSo()
        {
            var port = FreePort();
            yield return Play(() => Loopback(port));
            Assert.IsTrue(runner.Request(PurrRequest.Open));
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            Object.Destroy(udp.gameObject);
            yield return Until(() => Said("gone Failed"), 30, "the game to hear that its match's transport went");
            StringAssert.Contains("The match's transport was disabled or destroyed", Line("gone Failed"));
            Assert.IsNull(runner.network, "the runner has no network once its Match Transport went");
            using (Hold(port)) { }
        }

        [UnityTest]
        public IEnumerator StandaloneRunnerPassesProjectKeyAndKeepsRelayOverride()
        {
            yield return Play(null, before: r =>
            {
                r.projectKey = "  pk_test_standalone  ";
                r.relay = "ws://127.0.0.1:9";
            });
            Assert.IsNull(runner.network, "standalone runner has no PurrNet network");
            Assert.AreEqual("pk_test_standalone", runner.effectiveProjectKey, "trimmed projectKey is handed to the embed");
            Assert.AreEqual("ws://127.0.0.1:9", runner.relay, "explicit relay override stays untouched");
            runner.NetworkState(out var state);
            Assert.AreEqual(0, state.supplied);
        }
    }
}
