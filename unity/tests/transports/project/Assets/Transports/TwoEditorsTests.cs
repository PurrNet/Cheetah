// One match between two Unity editors on this machine, over PurrNet's UDP Transport on the loopback address: one
// editor runs HostsAMatch and the other JoinsIt, started together by unity/tests/transports.mjs, which says who is
// who in the environment. They tell each other what a player would tell another (the address to join by) and what
// only a test wants (which ticks to compare) through a file each writes and the other reads.
//
//   PURR_MATCH_ROLE     host or client: the test of the other role is skipped
//   PURR_MATCH_PORT     host: the port to listen on
//   PURR_MATCH_OUT      the file this editor writes, a line at a time
//   PURR_MATCH_PEER     the file the other editor writes
//   PURR_MATCH_LOSS     percent of packets each end drops as they arrive (PurrNet's network simulation), 0 for none
//   PURR_MATCH_DELAY    "least-most": milliseconds each end holds a packet that arrived, "" for none
//   PURR_MATCH_FRAMES   frames a second each editor runs at, 0 for as many as it can
//   PURR_MATCH_CARRIER  udp, tcp for the tests' own carrier with one reliable channel (TcpCarrier.cs), or relay
//                       for PurrNet's Purr Transport, which reaches a relay outside this machine: only where
//                       transports.mjs was given --relay
//   PURR_MATCH_RELAY    relay: the master server's address, "default" for the one PurrNet ships with
//   PURR_MATCH_KEY      relay: the project's key, "" for the relay's anonymous rooms

using System;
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
using IPacket = PurrNet.Cheetah.IPacket;
using Object = UnityEngine.Object;
using PlayerID = PurrNet.PlayerID;
using Session = PurrNet.Cheetah.Session;

namespace MatchTransportTests
{
    // What the environment says of this editor's part
    public sealed class Role
    {
        public string output, peer;
        public ushort port;
        public int loss, delayLeast, delayMost, frames;
        public string carrier = "udp", relay = "", key = "";
        public bool reliable => carrier == "tcp";
        public bool relayed => carrier == "relay";
        public string Carrier => reliable ? "the tests' own TCP carrier (one reliable channel)" : relayed ? "PurrNet's relay (Purr Transport)" : "PurrNet's UDP";
        public string Where => relayed ? "through a relay" : "on 127.0.0.1";
        public const float Patience = 240; // Seconds one editor waits for the other, which may still be starting

        public static Role Read(string wanted)
        {
            var name = Environment.GetEnvironmentVariable("PURR_MATCH_ROLE") ?? "";
            if (name != wanted) Assert.Ignore($"This editor isn't the match's {wanted} (PURR_MATCH_ROLE is '{name}'): unity/tests/transports.mjs starts an editor for each");
            var role = new Role
            {
                output = Environment.GetEnvironmentVariable("PURR_MATCH_OUT"),
                peer = Environment.GetEnvironmentVariable("PURR_MATCH_PEER"),
            };
            Assert.IsFalse(string.IsNullOrEmpty(role.output) || string.IsNullOrEmpty(role.peer), "PURR_MATCH_OUT and PURR_MATCH_PEER name the two editors' files");
            ushort.TryParse(Environment.GetEnvironmentVariable("PURR_MATCH_PORT"), NumberStyles.None, CultureInfo.InvariantCulture, out role.port);
            int.TryParse(Environment.GetEnvironmentVariable("PURR_MATCH_LOSS"), NumberStyles.None, CultureInfo.InvariantCulture, out role.loss);
            int.TryParse(Environment.GetEnvironmentVariable("PURR_MATCH_FRAMES"), NumberStyles.None, CultureInfo.InvariantCulture, out role.frames);
            var delay = (Environment.GetEnvironmentVariable("PURR_MATCH_DELAY") ?? "").Split('-');
            if (delay.Length == 2)
            {
                int.TryParse(delay[0], NumberStyles.None, CultureInfo.InvariantCulture, out role.delayLeast);
                int.TryParse(delay[1], NumberStyles.None, CultureInfo.InvariantCulture, out role.delayMost);
            }
            role.carrier = Environment.GetEnvironmentVariable("PURR_MATCH_CARRIER") ?? "udp";
            role.relay = Environment.GetEnvironmentVariable("PURR_MATCH_RELAY") ?? "";
            role.key = Environment.GetEnvironmentVariable("PURR_MATCH_KEY") ?? "";
            if (role.relayed && role.relay.Length == 0) Assert.Ignore("The relay's match runs only where unity/tests/transports.mjs was given --relay: it reaches a service outside this machine");
            File.WriteAllText(role.output, "");
            return role;
        }

        public void Write(string line) => File.AppendAllText(output, line + "\n");

        // The other editor's lines so far: whole ones only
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

        // What follows `key` on the other editor's line that starts with it, or null while it has no such line
        public string Peer(string key)
        {
            foreach (var line in Lines())
            {
                if (line == key) return "";
                if (line.StartsWith(key + " ", StringComparison.Ordinal)) return line.Substring(key.Length + 1);
            }
            return null;
        }

        // The other editor's "hash <tick> <hash>" lines
        public Dictionary<uint, ulong> PeerHashes()
        {
            var hashes = new Dictionary<uint, ulong>();
            foreach (var line in Lines())
            {
                var words = line.Split(' ');
                if (words.Length == 3 && words[0] == "hash") hashes[uint.Parse(words[1], CultureInfo.InvariantCulture)] = ulong.Parse(words[2], NumberStyles.HexNumber, CultureInfo.InvariantCulture);
            }
            return hashes;
        }

        public static long Number(string words, string name)
        {
            var parts = (words ?? "").Split(' ');
            for (var i = 0; i + 1 < parts.Length; i++)
            {
                if (parts[i] == name) return long.Parse(parts[i + 1], CultureInfo.InvariantCulture);
            }
            Assert.Fail($"'{words}' has no {name}");
            return 0;
        }
    }

    // Packets between the two editors' code, beside the match (Session.SendPacket): one to everyone else, one to the
    // other by its player, and one to an empty list, which is nobody
    public struct Spoken : IPacket
    {
        public int number;
        public byte[] sound;
        public Launcher about;
    }

    public static class Talk
    {
        public static IEnumerator Both(Role role, PurrRunner runner, Launcher about)
        {
            var heard = new Dictionary<int, Spoken>();
            PlayerID other = default;
            void Hears(PlayerID sender, Spoken spoken)
            {
                other = sender;
                heard[spoken.number] = spoken;
            }
            var sound = new byte[300];
            for (var i = 0; i < sound.Length; i++) sound[i] = (byte)i;
            Session.Subscribe<Spoken>(Hears);
            var said = false;
            float started = Time.realtimeSinceStartup, next = 0;
            // Some are lost where the network loses some, so each says its own again until the other has heard it
            while (!said || role.Peer("talked") == null)
            {
                var now = Time.realtimeSinceStartup;
                Assert.Less(now - started, Role.Patience, $"the other editor's packets came: {string.Join(", ", heard.Keys)}");
                if (now >= next)
                {
                    next = now + 0.1f;
                    Assert.IsTrue(Session.SendPacket(new Spoken { number = 1, sound = sound, about = about }));
                    if (other != default) Assert.IsTrue(Session.SendPacket(new Spoken { number = 2 }, other));
                    Assert.IsTrue(Session.SendPacket(new Spoken { number = 3 }, new List<PlayerID>()));
                }
                if (!said && heard.ContainsKey(1) && heard.ContainsKey(2))
                {
                    said = true;
                    role.Write("talked");
                }
                yield return null;
            }
            Session.Unsubscribe<Spoken>(Hears);
            Assert.IsFalse(heard.ContainsKey(3), "what goes to an empty list reaches nobody");
            CollectionAssert.AreEqual(sound, heard[1].sound);
            Assert.AreSame(about, heard[1].about, "a field that names an object is this machine's own of that entity");
            Assert.AreEqual(2, Session.players.Count);
            CollectionAssert.Contains(Session.players, other);
        }
    }

    [Category("MatchHost")]
    public class HostTests : MatchFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator HostsAMatch()
        {
            var role = Role.Read("host");
            if (role.frames > 0) Application.targetFrameRate = role.frames;
            yield return Play(() =>
            {
                if (role.relayed) Relayed(role.relay, role.key);
                else Loopback(role.port, role.loss, role.delayLeast, role.delayMost, role.reliable);
            }, null, 300);
            Assert.AreSame(carrier, runner.network);
            // UDP Transport has a port of its own, which a match opens on where the game names none; a transport
            // the adapter knows nothing of opens on the port the game says
            Assert.IsTrue(role.reliable ? runner.Request(PurrRequest.Open, null, role.port) : runner.Request(PurrRequest.Open), "as the game's Session.Open()");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, role.relayed ? 60 : 30, "the match to open and say its room");
            runner.NetworkState(out var asked);
            if (role.relayed)
            {
                // The room's name is what others join by, and the relay keeps 16 bytes of each datagram
                Assert.AreEqual(((PurrTransport)carried).roomName, runner.room);
                Assert.AreEqual(1007u, asked.datagram);
            }
            else
            {
                Assert.AreEqual($"127.0.0.1:{role.port}", runner.room);
                Assert.AreEqual($"127.0.0.1:{role.port}", role.reliable ? tcp.Listening : LoopbackMatchTransport.Bound(udp, true), "it listens on the loopback address and nowhere else");
                Assert.AreEqual(role.reliable ? 0u : 1023u, asked.datagram, "what the transport carries in one piece, as the match was told: 0 is 1,200 bytes or more");
            }
            role.Write($"room {runner.room}");

            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the other editor's player to join the match");
            Assert.AreEqual(1, Net.connections.Count, "one connection, the other editor's");
            role.Write("joined");

            // Its command reaches this machine's world, which is the match's
            var gun = launcher.GetComponent<Launcher>();
            yield return Until(() => gun.fired >= 1, 120, "the client's Fire command to reach the server's world");
            role.Write($"fired {gun.fired}");
            yield return Talk.Both(role, runner, gun);

            // It leaves, which the match sees as a player leaving and the transport as a connection that ended.
            // Meanwhile its file says what it had received when it counted, and when it began to leave: what this
            // machine had sent by the first, and how long the second took to be seen, are read off as each appears
            long sentWhenCounted = -1, receivedWhenCounted = -1;
            float leavingSince = -1;
            yield return Until(() =>
            {
                if (sentWhenCounted < 0 && role.Peer("counted") != null)
                {
                    sentWhenCounted = carrier.Sent;
                    receivedWhenCounted = carrier.Received;
                }
                if (leavingSince < 0 && role.Peer("leaving") != null) leavingSince = Time.realtimeSinceStartup;
                return Said("roster 2 joined 1 left");
            }, Role.Patience, "the client leaving to be seen in the match");
            var seenAfter = leavingSince < 0 ? 0 : Time.realtimeSinceStartup - leavingSince;
            yield return Until(() => Net.connections.Count == 0, 15, "the transport to have no connection left");
            role.Write("left");
            Assert.AreEqual(1, runner.status.server);
            Assert.AreEqual(PurrSessionState.Connected, runner.state, "the match goes on without it");

            // The ticks the client verified, by their worlds' hashes: its file has what it made of each, and this
            // machine's match kept its own worlds of them
            yield return Until(() => role.Peer("hashed") != null, 30, "the client's file to have the hashes of its verified ticks");
            var theirs = role.PeerHashes();
            Assert.GreaterOrEqual(theirs.Count, 20, "the client hashed its last verified ticks");
            Assert.IsTrue(runner.Pause(), $"time travel pauses the match to show its kept ticks: {Why(runner.travel)}");
            var same = 0;
            uint first = uint.MaxValue, last = 0;
            foreach (var pair in theirs)
            {
                Assert.IsTrue(runner.ShowTick(pair.Key), $"this machine kept tick {pair.Key} (it has {runner.travel.first} to {runner.travel.last}): {Why(runner.travel)}");
                Assert.AreEqual(pair.Key, runner.travel.shown);
                Assert.AreEqual(pair.Value.ToString("x16"), runner.travel.hash.ToString("x16"), $"the client's world after tick {pair.Key} hashes as the server's");
                Assert.AreNotEqual(0ul, runner.travel.hash);
                first = Math.Min(first, pair.Key);
                last = Math.Max(last, pair.Key);
                same++;
            }
            Assert.IsTrue(runner.Resume());
            role.Write($"same {same} from {first} to {last}");

            // What the two ends counted of the datagrams between them
            var counted = role.Peer("counted");
            Assert.IsNotNull(counted, "the client's file says what it counted");
            Assert.GreaterOrEqual(sentWhenCounted, 0, "the client counted while it was in the match");
            long sent = sentWhenCounted, arrived = Role.Number(counted, "received"), ping = Role.Number(counted, "ping");
            var lost = sent - arrived;
            Debug.Log($"[measured] a match of two editors over {role.Carrier} {role.Where}, Unity {Application.unityVersion}, {(role.loss > 0 || role.delayMost > 0 ? $"{role.loss}% dropped and {role.delayLeast} to {role.delayMost} ms held at each end" : "nothing dropped or held")}" +
                      $"{(role.frames > 0 ? $", {role.frames} frames a second" : "")}: {same} verified ticks ({first} to {last}) hash the same on both; the host had sent {sent} datagrams when the client had received {arrived} ({lost} fewer); " +
                      $"the host had received {receivedWhenCounted} when the client had sent {Role.Number(counted, "sent")}; the client's ping {ping} ms, its resyncs {Role.Number(counted, "resyncs")} and world resends {Role.Number(counted, "resends")}; dropped by the adapter {carrier.Dropped} and {Role.Number(counted, "dropped")}; the client's leaving was seen {seenAfter:F2} s after it began");
            Assert.AreEqual(0, carrier.Dropped, "the adapter dropped nothing: every datagram was a session's");
            if (role.loss > 0)
            {
                // Half of what was said at the least (the two ends count at moments a few milliseconds apart), and
                // three times at the most, with what was on its way and held as the client counted
                Assert.GreaterOrEqual(lost * 200, sent * role.loss, $"datagrams were lost on the way to the client: {lost} of {sent} at {role.loss}% said");
                Assert.LessOrEqual(lost * 100, sent * role.loss * 3, $"and no more than were said to be: {lost} of {sent} at {role.loss}% said");
            }
            else if (!role.relayed)
            {
                Assert.LessOrEqual(lost, sent / 50 + 50, $"nothing loses datagrams on the loopback address: the difference is what was on its way as the client counted, {lost} of {sent}");
                // Its goodbye and its connection's close say it left: no waiting out a silence (the UDP Transport's is 5 seconds)
                Assert.Less(seenAfter, 3f, "the client's leaving is seen as it leaves, not when its silence runs out");
            }
            role.Write("done");
        }

        static string Why(PurrTravel travel)
        {
            return $"state {travel.state}, kept {travel.kept}, last {travel.last}, followed {travel.followed}";
        }
    }

    [Category("MatchClient")]
    public class ClientTests : MatchFixture
    {
        // The middle one of the round trips some frames found
        static uint Middle(List<uint> trips)
        {
            var sorted = new List<uint>(trips);
            sorted.Sort();
            return sorted.Count > 0 ? sorted[sorted.Count / 2] : 0;
        }

        [UnityTest, Timeout(900000)]
        public IEnumerator JoinsIt()
        {
            var role = Role.Read("client");
            if (role.frames > 0) Application.targetFrameRate = role.frames;
            yield return Play(() =>
            {
                if (role.relayed) Relayed(role.relay, role.key);
                else Loopback(FreePort(), role.loss, role.delayLeast, role.delayMost, role.reliable);
            }, null, 300);
            Assert.AreSame(carrier, runner.network);

            // The host's Session.room, as it wrote it down, is what Session.Join takes
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to open its match and say the room");
            Assert.IsTrue(runner.Request(PurrRequest.Join, room), "as the game's Session.Join(room)");
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, $"to be in the match at {room}");
            if (udp != null) StringAssert.StartsWith("127.0.0.1:", LoopbackMatchTransport.Bound(udp, false), "its socket is on the loopback address and nowhere else");
            Assert.AreEqual(ConnectionState.Connected, Net.clientState);
            yield return Until(() => Said("roster 2 joined 0 left"), 30, "the match's world to show both players");
            role.Write($"connected {runner.status.player}");
            // Where the world was taken again, should it be: as the match was joined, around the shot, or in the
            // ticks after (the failure says which)
            var joinedAt = runner.status.verifiedTick;
            var whenJoined = WorldsAgain();

            // A command from this machine, which the server's world takes and this one sees come back
            Launcher gun = null;
            yield return Until(() => (gun = ShownLauncher()) != null, 30, "the match to show the scene's Launcher as its own entity");
            // The scene it played alone in is the match's now, with the Launcher it had (JoinScenesTests.cs has the rest)
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(1, Instances(), "one instance of the scene");
            Assert.AreEqual(1, Launchers(), "one Launcher");
            Assert.AreSame(gun, ShownLauncher(), "the match's Launcher is shown still");
            Assert.AreSame(launcher, gun.gameObject, "the one this machine played alone with: a match joined is shown in the scene already open");
            var before = gun.fired;
            gun.Fire(new Vector3(0, 0, 1));
            yield return Until(() => gun.fired > before, 60, "the shot to count in the match's world as this machine sees it");
            yield return Until(() => role.Peer("fired") != null, 60, "the host to see the shot in its world");
            Assert.AreEqual(gun.fired.ToString(CultureInfo.InvariantCulture), role.Peer("fired"));
            yield return Talk.Both(role, runner, gun);

            // The match goes on: ticks the server confirmed, each checked against its hash as it came
            var from = runner.status.verifiedTick;
            var whenShot = WorldsAgain();
            uint roseAt = 0;
            var trips = new List<uint>(); // The round trip as each frame of those ticks found it
            yield return Until(() =>
            {
                if (roseAt == 0 && WorldsAgain() != whenShot) roseAt = runner.status.verifiedTick;
                trips.Add(runner.status.pingMs);
                return runner.status.verifiedTick >= from + 150;
            }, 120, "150 more ticks to be verified");
            // The server sent this machine the world once, as it joined. A second one says why it came
            var when = $"it had {whenJoined} when both players showed, at tick {joinedAt}; {whenShot} when the shot had counted, at tick {from}{(roseAt != 0 ? $"; and more by tick {roseAt}" : "")}; this editor's frames came {FrameWatch.Longest:F2} s apart at the most, and the host's log says where its own stood still";
            Assert.AreEqual(0u, runner.status.resyncs,
                $"no tick the server confirmed came out otherwise on this machine: a resync is the world sent again because one did, which is the game's code or the framework's doing something that isn't the same on both machines ({when})");
            Assert.AreEqual(0u, runner.status.worldResends,
                $"this machine kept up with the match: a world sent again with nothing wrong with the one it had is a machine more than the four seconds of ticks the server keeps behind ({when})");
            var ping = runner.status.pingMs;
            // (PurrNet's simulated latency is a round trip's, half held as a packet leaves and half as one arrives,
            // at each end: a packet waits the least at least each way)
            if (role.delayLeast > 0) Assert.GreaterOrEqual(ping, (uint)(2 * role.delayLeast), "each end held what it sent and what arrived: the round trip has the least delay twice at least");
            // At a set frame rate the round trip, which has no arrival times and so counts the waits for a frame, is
            // whole frames of this machine: one where what it sent at a frame's end is answered by the next frame's
            // start (the host reads it at its next frame's start and answers at that frame's end), two where the
            // answer just misses, and one more for every frame anything waits that it needn't. One reading says
            // little: a frame of either editor that comes late makes that round trip two frames, and 67 ms was
            // read once on a busy machine (Unity 7000.0.0a22), where a look every 2 ms across the frame found no
            // place at which the answer misses on a quiet one. So the round trip is the middle one of the frames'
            // over the 150 ticks, and of five more runs of 20 frames, this machine holding one frame a sixth
            // longer before each (an editor's frame begins a frame's length after the one before it, so the runs
            // aren't all taken with the host's frames falling the same way between its own); and the least of
            // the six is what must be one frame. A frame that is waited needlessly is waited in all of them.
            if (role.frames > 0 && role.delayMost == 0)
            {
                var frame = 1000 / role.frames;
                var most = (uint)(2 * frame - 6);
                var found = new List<uint> { Middle(trips) };
                while (found.Count < 6)
                {
                    System.Threading.Thread.Sleep(frame + frame / 6);
                    trips.Clear();
                    for (var i = 0; i < 20; i++)
                    {
                        yield return null;
                        trips.Add(runner.status.pingMs);
                    }
                    found.Add(Middle(trips));
                }
                ping = uint.MaxValue;
                foreach (var one in found) ping = Math.Min(ping, one);
                var each = string.Join(", ", found);
                Debug.Log($"[measured] the round trip at {role.frames} frames a second, Unity {Application.unityVersion}, the middle one of the frames' over 150 ticks and over five more runs of 20 frames, a frame held a sixth longer before each: {each} ms");
                Assert.Less(ping, most, $"the round trip at {role.frames} frames a second is one frame, {frame} ms: nothing waits a frame it needn't (the middle one of the frames' round trips over 150 ticks and over five more runs of 20 frames, a frame held a sixth longer before each: {each} ms, none of them under two frames; this editor's frames came {FrameWatch.Longest:F2} s apart at the most)");
            }
            role.Write($"counted sent {carrier.Sent} received {carrier.Received} dropped {carrier.Dropped} ping {ping} resyncs {runner.status.resyncs} resends {runner.status.worldResends}");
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
            Assert.AreEqual(3, travel.followed, "another machine's match in a game that hides nothing: recorded here from what it sends");
            role.Write("hashed");

            // It leaves: the host sees a player leave
            role.Write("leaving");
            Assert.IsTrue(runner.Request(PurrRequest.Leave), "as the game's Session.Leave()");
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline once it left");
            yield return Until(() => role.Peer("left") != null, 60, "the host to see this machine leave");
            Assert.AreEqual(ConnectionState.Disconnected, Net.clientState);
            Assert.AreEqual(0, carrier.Dropped);
            role.Write("done");
        }
    }
}
