// What starts a match in Unity: the PurrRunner's start flags in each Hosting Mode, or the game's own calls, and nothing
// else. As a NetworkManager's flags: Start Server Flags host, Start Client Flags join, and a server alone has no player.
// The Dedicated Server's is the project's real one, built and run beside Play (Editor/PurrLocalServer.cs).

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Net;
using System.Net.Sockets;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using Session = PurrNet.Cheetah.Session;

namespace Identities.Tests
{
    public class StartFlagsTests
    {
        const PurrStartFlags None = PurrStartFlags.None, Editor = PurrStartFlags.Editor;

        PurrRunner runner;

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            LogAssert.ignoreFailingMessages = false;
            PurrRunner.ForgetEarly(); // One asked for with no runner
            foreach (var one in SceneObjects.All<PurrRunner>()) Object.Destroy(one.gameObject);
            yield return null;
        }

        static IEnumerator Until(Func<bool> done, float seconds, Func<string> what)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what()}");
                yield return null;
            }
        }

        static ushort FreePort()
        {
            using var socket = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
            return (ushort)((IPEndPoint)socket.Client.LocalEndPoint).Port;
        }

        // A runner in the Arena with these flags, as one saved in the scene. Rooms are on a relay nobody runs: the match
        // goes on without one, and the test needs no internet
        static PurrRunner Make(PurrHostingMode mode, PurrStartFlags server, PurrStartFlags client, ushort port = 0)
        {
            var made = new GameObject("Purr");
            made.SetActive(false);
            var one = made.AddComponent<PurrRunner>();
            Assert.AreEqual(None, one.startServerFlags | one.startClientFlags, "one made by code has no start flags of its own");
            one.hostingMode = mode;
            one.startServerFlags = server;
            one.startClientFlags = client;
            one.relay = "ws://127.0.0.1:9";
            if (port != 0) one.port = port;
            made.SetActive(true);
            return one;
        }

        IEnumerator Play(PurrHostingMode mode, PurrStartFlags server, PurrStartFlags client, ushort port = 0)
        {
            yield return SceneManager.LoadSceneAsync("Arena", LoadSceneMode.Single);
            runner = Make(mode, server, client, port);
            Assert.IsTrue(runner.running, runner.message);
        }

        IEnumerator StaysOut(int frames = 60)
        {
            for (var i = 0; i < frames; i++)
            {
                Assert.AreEqual(PurrSessionState.Offline, runner.state, "nothing starts a match");
                Assert.AreEqual(0u, runner.status.predictedTick, "and none runs");
                yield return null;
            }
        }

        IEnumerator InAMatch() => Until(() => runner.state == PurrSessionState.Connected && runner.status.predictedTick > 5, 30,
            () => $"a match: {runner.state}, tick {runner.status.predictedTick}, {runner.message}");

        [UnityTest]
        public IEnumerator WithNoFlagNoMatchStartsUntilTheGameAsks()
        {
            foreach (var mode in new[] { PurrHostingMode.Consensus, PurrHostingMode.PlayerHosted, PurrHostingMode.DedicatedServer, PurrHostingMode.SinglePlayer })
            {
                yield return Play(mode, None, None);
                yield return StaysOut();
                Object.Destroy(runner.gameObject);
                yield return null;
            }
            // ...nor by the flags of another kind of game
            yield return Play(PurrHostingMode.SinglePlayer, PurrStartFlags.ServerBuild, PurrStartFlags.ClientBuild | PurrStartFlags.Clone);
            yield return StaysOut();
            Session.Start();
            yield return InAMatch();
            Assert.AreEqual(0, runner.status.open, "it's this machine's own");
            // Left, it's in none, and none starts by itself
            Session.Leave();
            yield return Until(() => runner.state == PurrSessionState.Offline, 10, () => "the match to end");
            for (var i = 0; i < 60; i++)
            {
                Assert.AreEqual(PurrSessionState.Offline, runner.state);
                yield return null;
            }
        }

        [UnityTest]
        public IEnumerator InSinglePlayerEitherFlagStartsAMatchNobodyJoins()
        {
            foreach (var (server, client) in new[] { (Editor, None), (None, Editor), (Editor, Editor) })
            {
                yield return Play(PurrHostingMode.SinglePlayer, server, client);
                yield return InAMatch();
                Assert.AreNotEqual(0u, runner.status.player);
                Assert.AreEqual(0, runner.status.open);
                Assert.IsFalse(runner.unplayed);
                var opened = Session.OpenAsync();
                yield return Until(() => opened.IsCompleted, 10, () => "what came of opening it");
                Assert.IsFalse(opened.Result.ok);
                StringAssert.Contains("Single Player", opened.Result.message, "it says to change the mode");
                Assert.AreEqual(PurrSessionState.Connected, runner.state, "and the match goes on");
                Object.Destroy(runner.gameObject);
                yield return null;
            }
        }

        [Test]
        public void WhatTheFlagsStartInEachMode()
        {
            var made = new GameObject("Purr");
            made.SetActive(false);
            var one = made.AddComponent<PurrRunner>();
            one.port = FreePort(); // Nobody listens on it
            string Words(PurrHostingMode mode, PurrStartFlags server, PurrStartFlags client)
            {
                (one.hostingMode, one.startServerFlags, one.startClientFlags) = (mode, server, client);
                return one.StartWords();
            }
            try
            {
                foreach (PurrHostingMode mode in Enum.GetValues(typeof(PurrHostingMode))) Assert.IsNull(Words(mode, None, None), mode.ToString());
                Assert.AreEqual("--start", Words(PurrHostingMode.SinglePlayer, Editor, None));
                Assert.AreEqual("--start", Words(PurrHostingMode.SinglePlayer, None, Editor));
                Assert.AreEqual("--host", Words(PurrHostingMode.Consensus, Editor, None));
                Assert.AreEqual("--host", Words(PurrHostingMode.Consensus, None, Editor));
                Assert.AreEqual($"--host {one.port}", Words(PurrHostingMode.PlayerHosted, Editor, Editor));
                Assert.AreEqual($"--host {one.port} --no-player", Words(PurrHostingMode.PlayerHosted, Editor, None));
                Assert.AreEqual("--join " + PurrRunner.TestRoom, Words(PurrHostingMode.PlayerHosted, None, Editor));
                using (var host = new UdpClient(new IPEndPoint(IPAddress.Loopback, one.port)))
                    Assert.AreEqual($"--connect 127.0.0.1:{one.port}", Words(PurrHostingMode.PlayerHosted, None, Editor), "one that hosts on this computer is joined there");
                Assert.AreEqual($"--connect 127.0.0.1:{one.port}", Words(PurrHostingMode.DedicatedServer, None, Editor));
                Assert.IsFalse(one.StartsServer);
                Assert.IsNull(Words(PurrHostingMode.DedicatedServer, Editor, None), "the server is a program of its own, and this game stays out");
                Assert.IsTrue(one.StartsServer);
                one.address = "203.0.113.5";
                Assert.AreEqual($"--connect 203.0.113.5:{one.port}", Words(PurrHostingMode.DedicatedServer, None, Editor));
                Assert.AreEqual($"--connect 203.0.113.5:{one.port}", Words(PurrHostingMode.PlayerHosted, None, Editor));
            }
            finally
            {
                Object.DestroyImmediate(made);
            }
        }

        [UnityTest]
        public IEnumerator BothFlagsHostAndTheServersAloneHasNoPlayer()
        {
            yield return Play(PurrHostingMode.PlayerHosted, Editor, Editor, FreePort());
            yield return InAMatch();
            Assert.AreNotEqual(0, runner.status.open, "others can join");
            Assert.AreNotEqual(0u, runner.status.player, "the host plays");
            Assert.IsFalse(runner.unplayed);
            Object.Destroy(runner.gameObject);
            yield return null;

            var port = FreePort();
            yield return Play(PurrHostingMode.PlayerHosted, Editor, None, port);
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.open != 0, 30, () => $"a match others can join: {runner.state}, {runner.message}");
            Assert.AreEqual(0u, runner.status.player, "this machine has no player in it");
            Assert.IsTrue(runner.unplayed);
            for (var i = 0; i < 30; i++) yield return null;
            Assert.AreEqual(0u, runner.status.predictedTick, "its first tick waits for the first player, as a dedicated server's does");
            // The Host button of a NetworkManager: its own match is joined, and goes on
            var ends = runner.status.disconnects;
            Session.Connect("127.0.0.1", port);
            yield return InAMatch();
            Assert.AreNotEqual(0u, runner.status.player, "a player of this machine's");
            Assert.AreNotEqual(0, runner.status.server);
            Assert.IsFalse(runner.unplayed);
            Assert.AreEqual(ends, runner.status.disconnects, "the same match");
        }

        [UnityTest]
        public IEnumerator WhatAMenuAskedForComesBeforeALevelsFlags()
        {
            yield return SceneManager.LoadSceneAsync("Arena", LoadSceneMode.Single);
            Session.Start(); // No runner yet: it waits for the level's
            runner = Make(PurrHostingMode.PlayerHosted, Editor, Editor, FreePort());
            yield return InAMatch();
            Assert.AreEqual(0, runner.status.open, "it plays alone, as the menu asked, and hosts nothing");
        }

        [UnityTest]
        public IEnumerator ALevelsRunnerThatStartsAMatchTakesTheIdleOnesPlace()
        {
            yield return Play(PurrHostingMode.SinglePlayer, None, None);
            yield return StaysOut(10);
            var idle = runner;
            var level = Make(PurrHostingMode.SinglePlayer, None, None);
            yield return null;
            Assert.AreSame(idle, PurrRunner.current, "one that starts nothing doesn't");
            Assert.IsTrue(level == null, "and goes");
            runner = Make(PurrHostingMode.SinglePlayer, Editor, None);
            Assert.AreSame(runner, PurrRunner.current);
            yield return InAMatch();
            Assert.IsTrue(idle == null, "the idle one is gone");
            level = Make(PurrHostingMode.SinglePlayer, Editor, None);
            yield return null;
            Assert.AreSame(runner, PurrRunner.current, "a match that runs goes on");
            Assert.IsTrue(level == null);
        }

        // What the package counts of a match (PurrTelemetry): one with others in it, once, and none played alone
        [UnityTest, Timeout(600000)]
        public IEnumerator AMatchWithOthersIsCountedOnceAndOneAloneIsNot()
        {
            var (allowed, send, project) = (PurrTelemetry.Allowed, PurrTelemetry.Send, PurrTelemetry.FindProject);
            var sent = new System.Collections.Generic.List<string>();
            PurrTelemetry.Allowed = () => true;
            PurrTelemetry.Send = sent.Add;
            PurrTelemetry.FindProject = () => (true, "1.2.3", "");
            try
            {
                yield return Play(PurrHostingMode.SinglePlayer, Editor, None);
                yield return InAMatch();
                Assert.IsEmpty(sent, "alone");
                Object.Destroy(runner.gameObject);
                yield return null;

                var port = FreePort();
                yield return Play(PurrHostingMode.DedicatedServer, Editor, Editor, port);
                yield return Until(() => sent.Count > 0, 60, () => $"the match to be counted: {runner.state}, {runner.message}");
                for (var i = 0; i < 60; i++) yield return null;
                Assert.AreEqual(1, sent.Count, "once a match");
                StringAssert.Contains("\"event_type\":\"cheetah_connection\"", sent[0]);
                StringAssert.Contains("{\"cheetah_version\":\"1.2.3\",\"transport\":\"Direct\",\"player_count\":1}", sent[0]);
                Session.Leave();
                yield return Until(() => runner.state == PurrSessionState.Offline, 10, () => "to leave it");
                Session.Connect("127.0.0.1", port);
                yield return Until(() => sent.Count > 1, 30, () => $"the next to be counted: {runner.state}, {runner.message}");
            }
            finally
            {
                (PurrTelemetry.Allowed, PurrTelemetry.Send, PurrTelemetry.FindProject) = (allowed, send, project);
            }
        }

        [UnityTest, Timeout(600000)]
        public IEnumerator TheEditorRunsTheDedicatedServerAndJoinsIt()
        {
            var port = FreePort();
            yield return Play(PurrHostingMode.DedicatedServer, Editor, Editor, port);
            Assert.IsNotNull(PurrRunner.LocalServer);
            Assert.IsTrue(PurrRunner.LocalServer.running, "the server is built and runs");
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.verifiedTick > 5, 60, () => $"to be in the server's match: {runner.message}");
            Assert.AreEqual(0, runner.status.server, "the server runs the match, not this game");
            Assert.AreNotEqual(0u, runner.status.player);
            Assert.AreEqual("Arena", SceneManager.GetActiveScene().name, "in the scene that was open");
            Session.Leave();
            yield return Until(() => runner.state == PurrSessionState.Offline, 10, () => "to leave it");
            Assert.IsTrue(PurrRunner.LocalServer.running, "the server goes on");
            Session.Connect("127.0.0.1", port);
            yield return Until(() => runner.state == PurrSessionState.Connected, 30, () => $"to be back in it: {runner.message}");
            Object.Destroy(runner.gameObject);
            yield return null;
            Assert.IsFalse(PurrRunner.LocalServer.running, "it ends with the runner");

            // The server's flag alone: it runs, and this game stays out until it asks
            yield return Play(PurrHostingMode.DedicatedServer, Editor, None, port = FreePort());
            yield return Until(() => PurrRunner.LocalServer.listens, 60, () => "the server to take players");
            yield return StaysOut(30);
            Session.Connect("127.0.0.1", port);
            yield return Until(() => runner.state == PurrSessionState.Connected, 30, () => $"to be in it: {runner.message}");
        }
    }
}
#endif
