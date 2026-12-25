// One match among three Unity editors on this machine that changes hands, over PurrNet's UDP Transport on the
// loopback address: one editor hosts it and leaves it, the first that joined (the heir, whom the host's Match
// Transport names) takes it over on the port the host had, and the third follows it there. Nobody but the host
// leaves the match, nobody joins it again, and the third's verified ticks after the move hash as the heir's own.
// unity/tests/transports.mjs starts the three together (its `migrate` step) on a game built with
// settings { hostMigration = true; }, which no other step's game has.
//
//   PURR_MATCH_ROLE    host, heir or other
//   PURR_MATCH_PORT    the port the host listens on, and the heir after it
//   PURR_MATCH_OUT     the file this editor writes
//   PURR_MATCH_PEER    the host's file (for the host: the heir's)
//   PURR_MATCH_THIRD   the file of the editor that is neither
//   PURR_MATCH_GOES    leaves (the host leaves its match, as Session.Leave()) or stops (its editor's transport is
//                      stopped under the match with no goodbye: the others find out by their connections)

using System;
using System.Collections;
using System.Globalization;
using Identities;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using PurrNet.Transports;
using UnityEngine;
using UnityEngine.TestTools;

namespace MatchTransportTests
{
    static class Migrating
    {
        public static Role Third() => new Role { peer = Environment.GetEnvironmentVariable("PURR_MATCH_THIRD") ?? "" };
        public static bool Stops => (Environment.GetEnvironmentVariable("PURR_MATCH_GOES") ?? "leaves") == "stops";
        public const float Move = 40; // Seconds a machine may take to be in the match again: the match itself gives 30
    }

    // Where a match goes on, as the Match Transport writes it for the players of a match and reads it back: no
    // editor but this one, so it runs with the one-editor checks
    [Category("OneEditor")]
    public class PlaceTests
    {
        // The Match Transport's own ways with a place, which are a subclass's to call
        sealed class Places : PurrMatchTransport
        {
            public static string Of(string address, ushort port) => Place(address, port);
            public static bool Read(string where, out string address, out ushort port) => Placed(where, out address, out port);
        }

        [Test]
        public void WhereAMatchGoesOnIsLettersAndDigitsThatReadBack()
        {
            // An IPv4 address and a port: a kind, the port in four hex digits, the address in eight
            Assert.AreEqual("41e61c0a80105", Places.Of("192.168.1.5", 7777));
            Assert.IsTrue(Places.Read("41e61c0a80105", out var address, out var port));
            Assert.AreEqual("192.168.1.5", address);
            Assert.AreEqual(7777, port);
            Assert.AreEqual("41e617f000001", Places.Of("::ffff:127.0.0.1", 7777), "an IPv4 address as a socket of both families says it");
            Assert.IsNull(Places.Of("fe80::1", 7777), "an IPv6 address has no kind yet: such a player isn't named");
            // An address that is letters and digits as it is (a Steam ID), 23 at the most
            Assert.AreEqual("n1e6176561198000000000", Places.Of("76561198000000000", 7777));
            Assert.IsTrue(Places.Read("n1e6176561198000000000", out address, out port));
            Assert.AreEqual("76561198000000000", address);
            Assert.AreEqual(7777, port);
            Assert.AreEqual("n000112345", Places.Of("12345", 1), "digits alone are an ID, not an address written as one number");
            Assert.IsNotNull(Places.Of("a2345678901234567890123", 1), "23 letters and digits");
            Assert.IsNull(Places.Of("a23456789012345678901234", 1), "24: one too many for what a match hands its players");
            Assert.IsNull(Places.Of("host.example", 7777), "a name is no address a player was seen at");
            Assert.IsNull(Places.Of("", 7777));
            // A relay's room is the place by itself
            Assert.IsTrue(Places.Read("r", out address, out port));
            Assert.IsNull(address);
            Assert.AreEqual(0, port);
            foreach (var bad in new[] { "", "x", "4", "41e61", "n1e61", "41e61c0a8010", "41e61c0a801055", "4zzzzc0a80105", "51e61c0a80105", "41e61c0a8010z" })
            {
                Assert.IsFalse(Places.Read(bad, out address, out port), $"'{bad}' is no place");
            }
            // Whatever is written is what a match hands its players: 28 letters and digits at the most
            foreach (var one in new[] { Places.Of("255.255.255.255", 65535), Places.Of("a2345678901234567890123", 65535) })
            {
                Assert.LessOrEqual(one.Length, 28);
                foreach (var c in one) Assert.IsTrue((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'), $"'{c}' in {one}");
            }
        }
    }

    [Category("MigrateHost")]
    public class MigrateHostTests : MatchFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator HostsAMatchAndGoes()
        {
            var role = Role.Read("host");
            var other = Migrating.Third();
            yield return Play(() => Loopback(role.port), null, 300);
            Assert.AreSame(carrier, runner.network);
            Assert.IsTrue(runner.Request(PurrRequest.Open), "as the game's Session.Open()");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            runner.NetworkState(out var asked);
            Assert.AreEqual(1, asked.migrates, "the game's matches change hands: this step's game is built with settings { hostMigration = true; }");
            Assert.AreEqual(0, asked.moved);
            Assert.IsFalse(carrier.Named, "nobody to name yet");
            role.Write($"room {runner.room}");

            // The heir joins first, and is the one named: the first player of the transport's list that the match takes
            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the heir's editor to join the match");
            yield return Until(() => carrier.Named, 30, "the Match Transport to name who takes the match over");
            role.Write("named");
            yield return Until(() => Said("roster 3 joined 0 left"), Role.Patience, "the third editor to join the match");
            yield return Until(() => role.Peer("in") != null && other.Peer("in") != null, 60, "both players to say they are in the match");
            Assert.AreEqual(2, Net.connections.Count);
            Assert.IsTrue(carrier.Named);
            // What a player needs to go on without this machine is sent with every update while it is new
            yield return Seconds(2);

            if (Migrating.Stops)
            {
                // The editor's transport stops under the match with no goodbye written: what a host that crashed or
                // lost its network looks like to the others. (This machine's own match ends, saying so.)
                role.Write("leaving");
                LogAssert.ignoreFailingMessages = true;
                Net.StopListening();
            }
            else
            {
                role.Write("leaving");
                Assert.IsTrue(runner.Request(PurrRequest.Leave), "as the game's Session.Leave()");
            }
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be out of its own match");
            yield return Until(() => Net.listenerState == ConnectionState.Disconnected, 15, "to listen no more: the port is the heir's to take");
            role.Write("left");

            // The match goes on without this machine
            yield return Until(() => role.Peer("done") != null && other.Peer("done") != null, Role.Patience, "the two others to play the match on");
            Assert.AreEqual(0, carrier.Dropped);
            role.Write("done");
        }
    }

    [Category("MigrateHeir")]
    public class MigrateHeirTests : MatchFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator TakesTheMatchOver()
        {
            var role = Role.Read("heir");
            var other = Migrating.Third();
            yield return Play(() => Loopback(FreePort()), null, 300);
            Assert.AreSame(carrier, runner.network);
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to open its match and say the room");
            Assert.IsTrue(runner.Request(PurrRequest.Join, room), "as the game's Session.Join(room)");
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, $"to be in the match at {room}");
            yield return Until(() => Said("roster 3 joined 0 left"), Role.Patience, "the match's world to show all three players");
            var me = runner.status.player;
            runner.NetworkState(out var before);
            Assert.AreEqual(1, before.migrates);
            Assert.AreEqual(0, before.moved);
            Assert.IsFalse(carrier.Moved);
            role.Write($"in {me}");
            // (Joining left the match this machine played alone, which its game heard as its own leaving)
            var gone = Times("gone ");

            // The host goes: this machine was the one named, and hosts the match from the last tick it verified.
            // (The match's ticks are counted from there again, as after any move: engine/src/session.c, "Adoption
            // restarts the network tick timeline". What says the match went on is its world, below.)
            yield return Until(() => role.Peer("leaving") != null, Role.Patience, "the host to go");
            var since = Time.realtimeSinceStartup;
            var out_of_it = false;
            yield return Until(() =>
            {
                out_of_it |= runner.state == PurrSessionState.Offline;
                return runner.status.server != 0 && runner.state == PurrSessionState.Connected;
            }, Migrating.Move, "this machine to take the match over");
            var took = Time.realtimeSinceStartup - since;
            Assert.IsFalse(out_of_it, "it was never out of the match");
            Assert.AreEqual(me, runner.status.player, "it is the player it was");
            runner.NetworkState(out var asked);
            Assert.AreEqual(PurrNetworkAsk.Host, asked.Ask);
            Assert.AreEqual(1, asked.moved, "the match's asking says that it changed hands");
            Assert.IsTrue(carrier.Moved);
            Assert.AreEqual($"127.0.0.1:{role.port}", runner.room, "what others join the match by now");
            Assert.AreEqual($"127.0.0.1:{role.port}", LoopbackMatchTransport.Bound(udp, true), "it listens on the loopback address and nowhere else, on the port the host had");
            Assert.AreEqual(gone, Times("gone "), $"the game heard no Disconnected as its match changed hands: {Last("gone ")}");
            role.Write($"hosting {took.ToString("F2", CultureInfo.InvariantCulture)}");

            // The host's player left the match, and nobody else did; the third editor's is in it still
            yield return Until(() => Said("roster 3 joined 1 left"), 60, "the match's world to show the host's player gone");
            yield return Until(() => Net.connections.Count == 1, 60, "the third editor's connection to this machine");
            yield return Until(() => other.Peer("followed") != null, 60, "the third editor to be in the match again");

            // The match went on from where it was: the shot the third editor made while the first host had it is
            // counted in the world this machine runs now
            Launcher gun = null;
            yield return Until(() => (gun = ShownLauncher()) != null, 30, "the match to show the scene's Launcher");
            var fired = gun.fired;
            var shot = other.Peer("shot");
            Assert.IsNotNull(shot, "the third editor shot once before the host went");
            Assert.AreEqual(shot, fired.ToString(CultureInfo.InvariantCulture), "the shot made before the match changed hands is in its world still");
            Assert.AreNotEqual("0", shot);

            // Its command reaches this machine's world, which is the match's now
            role.Write($"fire {fired}");
            yield return Until(() => gun.fired > fired, 120, "the third editor's Fire command to reach the match's world here");
            role.Write($"fired {gun.fired}");

            // The ticks the third editor verified after the move, by their worlds' hashes, against this machine's own
            yield return Until(() => other.Peer("hashed") != null, 120, "the third editor's file to have the hashes of its verified ticks");
            var theirs = other.PeerHashes();
            Assert.GreaterOrEqual(theirs.Count, 20, "the third editor hashed its last verified ticks");
            Assert.IsTrue(runner.Pause(), $"time travel pauses the match to show its kept ticks: state {runner.travel.state}, kept {runner.travel.kept}, last {runner.travel.last}");
            var same = 0;
            uint first = uint.MaxValue, last = 0;
            foreach (var pair in theirs)
            {
                Assert.IsTrue(runner.ShowTick(pair.Key), $"this machine kept tick {pair.Key} (it has {runner.travel.first} to {runner.travel.last})");
                Assert.AreEqual(pair.Value.ToString("x16"), runner.travel.hash.ToString("x16"), $"the third editor's world after tick {pair.Key} hashes as this machine's, which runs the match now");
                Assert.AreNotEqual(0ul, runner.travel.hash);
                first = Math.Min(first, pair.Key);
                last = Math.Max(last, pair.Key);
                same++;
            }
            Assert.IsTrue(runner.Resume());
            Assert.IsFalse(Said("roster 4 joined"), "nobody joined the match again: its players came back as who they were");
            Assert.AreEqual(gone, Times("gone "), $"the game heard no Disconnected in the match that changed hands: {Last("gone ")}");
            Assert.AreEqual(0, carrier.Dropped);
            Debug.Log($"[measured] a match of three editors over PurrNet's UDP on 127.0.0.1, Unity {Application.unityVersion}, its host {(Migrating.Stops ? "stopped with no goodbye" : "left")}: " +
                      $"the player it had named hosted the match {took.ToString("F2", CultureInfo.InvariantCulture)} s after the host began to go and the third was in it again {other.Peer("followed")} s after; " +
                      $"{same} of the third's verified ticks after the move ({first} to {last}) hash as the new host's; nobody left but the host's player and nobody joined again");
            role.Write($"same {same} from {first} to {last}");
            role.Write("done");

            // The third editor leaves before this one's test ends. A host that goes with a player in its match hands
            // the match on, here as anywhere: the third would be asked to host it on the port this editor has, which
            // on one machine is a port still taken (it happened: "Bind exception", and the third's test failed on it)
            yield return Until(() => other.Peer("done") != null && Net.connections.Count == 0, 60, "the third editor to leave the match before this one ends it");
        }
    }

    [Category("MigrateOther")]
    public class MigrateOtherTests : MatchFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator FollowsTheMatch()
        {
            var role = Role.Read("other");
            var heir = Migrating.Third();
            yield return Play(() => Loopback(FreePort()), null, 300);
            Assert.AreSame(carrier, runner.network);
            // After the heir, which the host's Match Transport has named by then
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null && role.Peer("named") != null, Role.Patience, "the host's editor to open its match and name the heir");
            Assert.IsTrue(runner.Request(PurrRequest.Join, room), "as the game's Session.Join(room)");
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, $"to be in the match at {room}");
            yield return Until(() => Said("roster 3 joined 0 left"), Role.Patience, "the match's world to show all three players");
            var me = runner.status.player;
            // A shot while the first host has the match: its count is in the match's world, and goes where that goes
            Launcher first = null;
            yield return Until(() => (first = ShownLauncher()) != null, 30, "the match to show the scene's Launcher");
            var shots = first.fired;
            first.Fire(new Vector3(0, 0, 1));
            yield return Until(() => first != null && first.fired > shots, 60, "the shot to count in the host's world as this machine sees it");
            role.Write($"shot {first.fired}");
            role.Write($"in {me}");
            // (Joining left the match this machine played alone, which its game heard as its own leaving)
            var gone = Times("gone ");

            // The host goes: this machine joins the heir's, as the player it was
            yield return Until(() => role.Peer("leaving") != null, Role.Patience, "the host to go");
            var since = Time.realtimeSinceStartup;
            var out_of_it = false;
            yield return Until(() =>
            {
                out_of_it |= runner.state == PurrSessionState.Offline;
                return carrier.Moved && carrier.Up && runner.state == PurrSessionState.Connected && Said("roster 3 joined 1 left");
            }, Migrating.Move + 20, "this machine to be in the match again, on the heir's machine");
            var took = Time.realtimeSinceStartup - since;
            Assert.IsFalse(out_of_it, "it was never out of the match");
            Assert.AreEqual(me, runner.status.player, "it is the player it was");
            Assert.AreEqual(0, runner.status.server);
            runner.NetworkState(out var asked);
            Assert.AreEqual(PurrNetworkAsk.Join, asked.Ask);
            Assert.AreEqual(1, asked.moved, "the match's asking says that it changed hands");
            Assert.AreEqual($"127.0.0.1:{role.port}", runner.room, "what the match is joined by now");
            StringAssert.StartsWith("127.0.0.1:", LoopbackMatchTransport.Bound(udp, false), "its socket is on the loopback address and nowhere else");
            Assert.AreEqual(ConnectionState.Connected, Net.clientState);
            Assert.AreEqual(gone, Times("gone "), $"the game heard no Disconnected as its match changed hands: {Last("gone ")}");
            role.Write($"followed {took.ToString("F2", CultureInfo.InvariantCulture)}");

            // A command from this machine, which the new host's world takes
            Launcher gun = null;
            yield return Until(() => heir.Peer("fire") != null && (gun = ShownLauncher()) != null, 60, "the heir to look for a shot, and the match to show the scene's Launcher");
            var before = gun.fired;
            gun.Fire(new Vector3(0, 0, 1));
            yield return Until(() => gun.fired > before, 60, "the shot to count in the match's world as this machine sees it");
            yield return Until(() => heir.Peer("fired") != null, 60, "the heir to see the shot in its world");
            Assert.AreEqual(gun.fired.ToString(CultureInfo.InvariantCulture), heir.Peer("fired"));

            // The match goes on: ticks the new host confirmed, each checked against its hash as it came. (They are
            // counted from where the new host took the match: the numbers start again, the world does not.)
            var from = runner.status.verifiedTick;
            yield return Until(() => runner.status.verifiedTick >= from + 150, 120, "150 more ticks to be verified");
            Assert.AreEqual(0u, runner.status.resyncs, "no tick the new host confirmed came out otherwise on this machine");
            yield return Seconds(0.5f);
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
            yield return Until(() => heir.Peer("done") != null, 120, "the heir to compare them with its own");
            Assert.IsFalse(Said("roster 4 joined"), "nobody joined the match again");
            Assert.AreEqual(0, carrier.Dropped);

            // It leaves the match while the heir still hosts it (the heir waits for that: were its editor to end
            // first, the match would change hands again, to this machine)
            Assert.IsTrue(runner.Request(PurrRequest.Leave), "as the game's Session.Leave()");
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline once it left");
            role.Write("done");
        }
    }
}
