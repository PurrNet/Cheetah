// Who joins, checked by the game's own class: the settings name DoorAuth, and one editor
// that hosts asks it of another that joins, on a transport by itself (AuthHost, AuthClient), on a NetworkManager's
// connection, where a machine that isn't let in gets no PlayerID (AuthPurrNetHost, AuthPurrNetClient), and by a
// dedicated server built from this project, with the class in a program beside it (AuthServerClient). Started by
// unity/tests/transports.mjs (--only auth,auth-manager,auth-server), with TwoEditorsTests.cs's environment and files.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using Identities;
using NUnit.Framework;
using PurrNet;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.TestTools;
using Reason = PurrNet.Cheetah.DisconnectReason;
using Session = PurrNet.Cheetah.Session;

namespace MatchTransportTests
{
    public abstract class AuthSteps : ManagerFixture
    {
        protected static readonly (string word, string message)[] Refused =
        {
            ("sesame", "Not with “sesame”."),
            ("crash", "The host couldn't check this player. Try again."),
            ("none", "The store isn't running: start it, then join."),
        };

        // What a menu hears of Session.Disconnected, beside a handler that throws, which keeps none from hearing
        protected readonly List<(Reason reason, string message)> heard = new List<(Reason, string)>();

        protected void Hears(Reason reason, string message) => heard.Add((reason, message));
        static void Throws(Reason reason, string message) => throw new InvalidOperationException("a menu's handler broke");

        [TearDown]
        public void Deaf()
        {
            Session.Disconnected -= Throws;
            Session.Disconnected -= Hears;
        }

        string Heard => string.Join(", ", heard);

        // Joins with each word that isn't let in, and reads why; then with the one that is, twice, as one account, in the
        // match each time until its world says `seen`, so the host had a tick with it in
        protected IEnumerator Joins(Action join, Action leave, string crash, Func<bool> offline, params string[] seen)
        {
            LogAssert.ignoreFailingMessages = true; // What GetClientPayload threw is said in this machine's Console
            DoorAuth.name = "ann";
            Session.Disconnected += Throws;
            Session.Disconnected += Hears;
            foreach (var (word, message) in Refused)
            {
                DoorAuth.word = word;
                heard.Clear();
                var began = Time.realtimeSinceStartup;
                join();
                var expected = word == "crash" ? crash : message;
                yield return Until(() => runner.message == expected, 30, $"the join with '{word}' to end with: {expected} (it says: {runner.message})");
                Assert.AreEqual((uint)PurrDisconnect.Denied, runner.status.reason, $"'{word}': the reason is Denied");
                yield return Until(offline, 10, $"to be offline after '{word}'");
                yield return null;
                // (The first join leaves the match this machine plays by itself, where it has one)
                var alone = heard.Count > 0 && heard[0].reason == Reason.Left ? 1 : 0;
                Assert.AreEqual(1, heard.Count - alone, $"Session.Disconnected says '{word}' once: {Heard}");
                Assert.AreEqual((Reason.Denied, expected), heard[alone], $"Session.Disconnected says why '{word}' isn't let in");
                Debug.Log($"[measured] a join turned away with '{word}' read why after {Time.realtimeSinceStartup - began:0.00} s");
            }
            DoorAuth.word = "open";
            uint player = 0;
            for (var time = 0; time < 2; time++)
            {
                heard.Clear();
                join();
                yield return Until(() => runner.running && runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, "to be in the match, let in");
                if (time == 0) player = runner.status.player;
                Assert.AreEqual(player, runner.status.player, "the same account is the same player again");
                yield return Until(() => Said(seen[time]), 60, $"its world to say: {seen[time]}");
                Assert.AreEqual(0, heard.Count, $"nothing was left yet: {Heard}");
                if (time == 1) Session.Disconnected -= Hears;
                leave();
                yield return Until(offline, 15, "to have left");
                yield return null;
                Assert.AreEqual(time == 1 ? 0 : 1, heard.Count, $"a leave is said once, and not to a handler taken off: {Heard}");
            }
        }
    }

    [Category("AuthHost")]
    public class AuthHostTests : AuthSteps
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator LetsInWhomItsCheckAccepts()
        {
            var role = Role.Read("host");
            LogAssert.ignoreFailingMessages = true; // The check that throws
            DoorAuth.asked.Clear();
            yield return Play(() => Loopback(role.port), null, 300);
            var solo = runner.status;
            heard.Clear();
            Session.Disconnected += Hears;
            DoorAuth.word = Refused[0].word;
            Assert.IsTrue(runner.Request(PurrRequest.Open), "ask to open with a refused host proof");
            yield return Until(() => heard.Count > 0, 30, "the host to hear why it cannot open");
            Assert.AreEqual((Reason.Denied, Refused[0].message), heard[0]);
            Assert.AreEqual(PurrSessionState.Connected, runner.state);
            Assert.AreEqual(0, runner.status.open);
            Assert.AreEqual(solo.match, runner.status.match);
            Assert.AreEqual(solo.player, runner.status.player);
            var refusedAt = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick > refusedAt, 30, "the solo match to keep ticking");
            Assert.AreEqual(1, Session.players.Count, "the host is in Session.players after the refused Open");

            DoorAuth.word = "open";
            Assert.IsTrue(runner.Request(PurrRequest.Open), "as the game's Session.Open()");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open");
            Assert.AreEqual(solo.match, runner.status.match);
            Assert.AreEqual(solo.player, runner.status.player);
            Assert.AreEqual(1, heard.Count, "only the refused Open was heard");
            Assert.AreEqual(1, Session.players.Count, "the host is in Session.players once the match is open");
            role.Write($"room {runner.room}");
            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the player whose word is right to join");
            Assert.IsTrue(Said("the store is down"), "what the check threw is said in the host's Console");
            yield return Until(() => Said("roster 3 joined 2 left"), Role.Patience, "it to leave, come back and leave");
            Assert.AreEqual("sesame open sesame crash open open", string.Join(" ", DoorAuth.asked), "the host retry, then each guest proof once");
            role.Write("done");
        }

        // A match this editor runs with no player in it takes this machine's own once the class lets them in, and code that
        // awaits the join hears how it went
        [UnityTest, Timeout(300000)]
        public IEnumerator TheServersOwnPlayerIsCheckedAsItJoins()
        {
            LogAssert.ignoreFailingMessages = true;
            DoorAuth.asked.Clear();
            DoorAuth.name = "own";
            yield return Play(() => Loopback(FreePort()), null, 300);
            Assert.IsTrue(runner.Request(PurrRequest.Start, null, 1), "a match with no player here, as with the server's start flag alone");
            Assert.IsTrue(runner.Request(PurrRequest.Open));
            yield return Until(() => runner.unplayed && runner.status.open != 0 && runner.room.Length > 0, 30, "the server's match to open");
            Assert.AreEqual(0, DoorAuth.asked.Count, "nobody is asked to open a match nobody plays in here");
            var room = runner.room;
            var match = runner.status.match;
            heard.Clear();
            Session.Disconnected += Hears;

            DoorAuth.word = "sesame";
            var refused = Session.JoinAsync(room);
            yield return Until(() => refused.IsCompleted, 30, "the join to be refused");
            Assert.IsFalse(refused.Result.ok);
            Assert.AreEqual((Reason.Denied, "Not with “sesame”."), (refused.Result.reason, refused.Result.message));
            Assert.AreEqual(1, heard.Count);
            Assert.AreEqual((Reason.Denied, "Not with “sesame”."), heard[0]);
            Assert.IsTrue(runner.unplayed && runner.status.open != 0, "the match goes on with no player here");

            DoorAuth.word = "open";
            var joined = Session.JoinAsync(room);
            yield return Until(() => joined.IsCompleted, 30, "the join to be let in");
            Assert.IsTrue(joined.Result.ok, joined.Result.message);
            Assert.AreEqual(room, joined.Result.room);
            Assert.IsFalse(runner.unplayed);
            Assert.AreEqual(1, runner.status.server);
            Assert.AreEqual(match, runner.status.match, "the same match");
            Assert.AreNotEqual(0u, runner.status.player);
            yield return Until(() => (launcher = GameObject.Find("Launcher")) != null && Shown(launcher), 60, "the match to show the scene's Launcher");
            var from = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick >= from + 60, 30, "a second of the match");
            Assert.AreEqual("sesame open", string.Join(" ", DoorAuth.asked), "each join was checked once");
            Assert.AreEqual(1, heard.Count, "only the refused join was heard");
        }
    }

    [Category("AuthClient")]
    public class AuthClientTests : AuthSteps
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator IsToldWhyOrLetIn()
        {
            var role = Role.Read("client");
            yield return Play(() => Loopback(FreePort()), null, 300);
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to open its match");
            yield return Joins(() => Assert.IsTrue(runner.Request(PurrRequest.Join, room)), () => runner.Request(PurrRequest.Leave), Refused[1].message,
                () => runner.state == PurrSessionState.Offline, "roster 2 joined 0 left", "roster 3 joined 1 left");
            yield return Until(() => role.Peer("done") != null, 60, "the host to see it out");
        }
    }

    [Category("AuthPurrNetHost")]
    public class AuthManagerHostTests : AuthSteps
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator PurrNetLetsInWhomTheCheckAccepts()
        {
            var role = Role.Read("host");
            LogAssert.ignoreFailingMessages = true;
            DoorAuth.asked.Clear();
            yield return Opened(role.port);
            Assert.IsInstanceOf<PurrMatchAuthentication>(manager.authenticator, "the package gave the manager the game's check");
            var most = 0;
            manager.onPlayerJoined += (player, again, asServer) => { if (asServer) most++; };
            manager.StartHost();
            yield return Until(() => runner.running && runner.status.open != 0, 30, "the match to take players");
            yield return Until(() => most == 1, 30, "the host's own player, whom PurrNet checks as any other");
            role.Write($"room {role.port}");
            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the player whose word is right to join");
            Assert.AreEqual(2, most, "no one turned away got a PlayerID");
            yield return Until(() => Said("roster 3 joined 2 left"), Role.Patience, "it to leave, come back and leave");
            Assert.AreEqual("open sesame crash open open", string.Join(" ", DoorAuth.asked), "the host's own, then each join, once: the match asked nobody again");
            role.Write("done");
        }
    }

    [Category("AuthPurrNetClient")]
    public class AuthManagerClientTests : AuthSteps
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator PurrNetSaysWhyOrLetsItIn()
        {
            var role = Role.Read("client");
            yield return Opened(5000);
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to start PurrNet's server");
            loopback.serverPort = ushort.Parse(room, CultureInfo.InvariantCulture);
            yield return Joins(() => manager.StartClient(), () => manager.StopClient(), Refused[1].message,
                () => runner.waiting && manager.clientState == PurrNet.Transports.ConnectionState.Disconnected, "roster 2 joined 0 left", "roster 3 joined 1 left");
            yield return Until(() => role.Peer("done") != null, 60, "the host to see it out");
        }
    }

    [Category("AuthServerClient")]
    public class AuthServerTests : AuthSteps
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator ADedicatedServerAsksTheSameClass()
        {
            var address = Environment.GetEnvironmentVariable("PURR_MATCH_SERVER");
            if (string.IsNullOrEmpty(address)) Assert.Ignore("PURR_MATCH_SERVER names no server: unity/tests/transports.mjs starts one");
            var port = uint.Parse(Environment.GetEnvironmentVariable("PURR_MATCH_PORT"), CultureInfo.InvariantCulture);
            yield return Play(null, null, 300);
            yield return Joins(() => Assert.IsTrue(runner.Request(PurrRequest.Connect, address, port)), () => runner.Request(PurrRequest.Leave),
                "The server couldn't check this player. Try again.", () => runner.state == PurrSessionState.Offline, "roster 1 joined 0 left", "roster 1 joined 0 left");
        }
    }
}
