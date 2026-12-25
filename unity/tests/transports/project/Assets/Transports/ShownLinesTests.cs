// Shown lines between two Unity editors: a host's editor and a
// client's in one match over PurrNet's UDP Transport on the loopback address, as TwoEditorsTests.cs has them, with
// each end holding what it sends and what arrives, so that the client predicts well ahead of what the host has told
// it. unity/tests/transports.mjs starts both (the step `shown`) and says who is who.
//
// The line is the Flood's pulse (unity/Identities, Assets/Game/Shown/Flood.cs): every 15 ticks a View that is
// handed which pulse it is and a count the simulation has. No input decides a pulse, so the client plays
// each ahead of the server's tick; the host's commands (a count changed, the pulses stopped) are what it can't
// know of until the server says. Plain C# keeps what each machine was told and when (Dial.Tallies), the host writes
// its own down, and the client compares:
//
//   - a pulse the client predicted and the server's tick confirmed was played once, and before anything the host
//     could have said of that tick can have arrived;
//   - a pulse the client predicted with one count, where the server's tick had another, was played once, with the
//     count it was predicted with: the corrected tick plays nothing again;
//   - a pulse the client predicted in a tick that never had one on the server (the pulses were stopped) stays
//     played: nothing takes it back, and the simulation's own values are the server's;
//   - what was shown once before the client joined (a hit, a spawn's Awake) is not shown to it, and what a [View]
//     shows (a health bar) is true from its first frame.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;
using Dial = Shown.Dial;
using Flood = Shown.Flood;
using Object = UnityEngine.Object;
using SimulatedIdentity = PurrNet.Cheetah.SimulatedIdentity; // Not the namespace: it has a Debug, an Application and a Math of its own
using Spark = Shown.Spark;
using Struck = Shown.Health;

namespace MatchTransportTests
{
    public abstract class ShownFixture : MatchFixture
    {
        protected const int Every = 15; // Ticks from one pulse to the next: half a second at the game's 30 a second
        protected const int Ahead = 3;  // Ticks before a pulse at which the host calls the command that changes it
        protected const int Rounds = 3; // Pulses whose count the host changes, and pulses it stops

        // The match's own object of a simulated class, by its name where one is given: a machine that joined
        // another's match is shown that match's instance of the scene, and the one it played alone in shows nothing
        protected static T Of<T>(string name) where T : SimulatedIdentity
        {
            foreach (var one in SceneObjects.All<T>())
            {
                if ((name == null || one.name == name) && Shown(one.gameObject) && one.entity != default) return one;
            }
            return null;
        }

        protected static int Told(int pulse)
        {
            var count = 0;
            foreach (var one in Dial.Tallies)
            {
                if (one.pulse == pulse) count++;
            }
            return count;
        }

        protected static Dial.Tallied Last(int pulse)
        {
            for (var i = Dial.Tallies.Count - 1; i >= 0; i--)
            {
                if (Dial.Tallies[i].pulse == pulse) return Dial.Tallies[i];
            }
            Assert.Fail($"pulse {pulse} wasn't told");
            return default;
        }

        protected static string Each(List<Dial.Tallied> told)
        {
            var text = new StringBuilder();
            foreach (var one in told) text.Append(text.Length > 0 ? " " : "").Append(one.pulse).Append(':').Append(one.made);
            return text.ToString();
        }
    }

    [Category("ShownHost")]
    public class ShownHostTests : ShownFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator HostsAMatchWhoseLinesAClientPredicts()
        {
            var role = Role.Read("host");
            Dial.Tallies.Clear();
            yield return Play(() => Loopback(role.port, role.loss, role.delayLeast, role.delayMost), null, 300);
            Assert.IsTrue(runner.Request(PurrRequest.Open), "as the game's Session.Open()");
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");

            // Before anyone joins: a hit, whose lines shown once are played here, and a spark, whose Awake's are
            Flood flood = null;
            Struck target = null;
            yield return Until(() => (flood = Of<Flood>("Flood")) != null && (target = Of<Struck>("Target")) != null, 30, "the match to show the scene's Flood and Target");
            target.Strike(25);
            flood.Kindle(5);
            Spark spark = null;
            yield return Until(() => target.health == 55 && (spark = Of<Spark>(null)) != null, 30, "the hit and the spark to be in the match");
            Assert.IsTrue(target.animator.GetBool("Hit"), "the hit's line shown once was played on this machine");
            Assert.AreEqual(0.55f, target.healthBar.fillAmount);
            Assert.AreEqual(1, spark.dial.woke, "the spark's Awake lines were played on this machine");
            Assert.AreEqual(6, spark.dial.wokeWith);
            role.Write($"room {runner.room}");

            yield return Until(() => Said("roster 2 joined 0 left"), Role.Patience, "the other editor's player to join the match");
            role.Write("joined");
            yield return Until(() => role.Peer("ready") != null, 120, "the client to find the match's objects");

            // Pulses, which this machine plays as its ticks run: it is the server, and predicts nothing
            flood.Pace(Every);
            yield return Until(() => Dial.Tallies.Count >= 4, 30, "four pulses to be told here");

            // A count changed a few ticks before a pulse: the server's tick of that pulse has the new one. (A
            // command that came a tick too late for it leaves the pulse as it was here too, and is tried again.)
            var values = new StringBuilder();
            var changed = 0;
            for (var tries = 0; changed < Rounds && tries < 4 * Rounds; tries++)
            {
                yield return Until(() => flood.wait == Ahead, 30, $"a frame that shows the flood {Ahead} ticks from its next pulse");
                var pulse = flood.pulses + 1;
                var old = flood.made;
                flood.Tally(100);
                yield return Until(() => Told(pulse) > 0, 30, $"pulse {pulse} to be told here");
                var with = Last(pulse).made;
                Assert.IsTrue(with == old || with == old + 100, $"pulse {pulse} was handed {with}: the count was {old} before the command and is {old + 100} after it");
                if (with != old + 100) continue;
                values.Append(changed > 0 ? " " : "").Append(pulse).Append(':').Append(old).Append(':').Append(with);
                changed++;
            }
            Assert.AreEqual(Rounds, changed, $"the host's command reached its world before the pulse it was called {Ahead} ticks ahead of, {Rounds} times in {4 * Rounds} (this editor's frames came {FrameWatch.Longest:F2} s apart at the most)");

            // The pulses stopped a few ticks before one: the server never has that pulse. They start again after,
            // but for the last time
            var removed = new StringBuilder();
            var late = new StringBuilder(); // The pulses a stop took where it came too late for the one it was called ahead of
            var stopped = 0;
            for (var tries = 0; stopped < Rounds && tries < 4 * Rounds; tries++)
            {
                yield return Until(() => flood.every == Every && flood.wait == Ahead, 30, $"a frame that shows the flood {Ahead} ticks from its next pulse");
                var pulse = flood.pulses + 1;
                var count = Dial.Tallies.Count;
                flood.Pace(0);
                yield return Until(() => flood.every == 0, 10, "the pulses to stop in this machine's world");
                yield return Seconds(1f); // Two pulses' time, and what the client needs to hear of it
                // The pulse the stop took is the next one this machine's world would have had: the one the command
                // was called ahead of, or, where it reached the world after that one (an editor that stood still for
                // a while), a later one, which a client far enough ahead of the server's word predicted all the same
                var gone = flood.pulses + 1;
                var caught = gone == pulse;
                Assert.AreEqual(count + gone - pulse, Dial.Tallies.Count, "a pulse is told once, and none is with the pulses stopped");
                if (caught)
                {
                    removed.Append(stopped > 0 ? " " : "").Append(pulse);
                    stopped++;
                    if (stopped == Rounds) break;
                }
                else late.Append(late.Length > 0 ? " " : "").Append(gone);
                flood.Pace(Every);
                var next = flood.pulses + 2;
                yield return Until(() => Told(next) > 0, 30, "two pulses more once they start again");
            }
            Assert.AreEqual(Rounds, stopped, $"the host's command reached its world before the pulse it was called {Ahead} ticks ahead of, {Rounds} times in {4 * Rounds} (this editor's frames came {FrameWatch.Longest:F2} s apart at the most)");
            if (flood.every != 0)
            {
                flood.Pace(0);
                yield return Until(() => flood.every == 0, 10, "the pulses to stop in this machine's world");
            }

            // What this machine was told: each pulse the server had, once, in order
            for (var i = 0; i < Dial.Tallies.Count; i++) Assert.AreEqual(i + 1, Dial.Tallies[i].pulse, $"the server's machine is told each pulse once, in order: {Each(Dial.Tallies)}");
            Assert.AreEqual(flood.pulses, Dial.Tallies.Count);
            var told = new StringBuilder();
            foreach (var one in Dial.Tallies) told.Append(told.Length > 0 ? " " : "").Append(one.pulse).Append(':').Append(one.made).Append(':').Append(one.at.ToString(CultureInfo.InvariantCulture));
            role.Write($"pulses {told}");
            role.Write($"values {values}");
            role.Write($"removed {removed}");
            role.Write($"late {late}");
            role.Write($"final pulses {flood.pulses} made {flood.made} health {target.health}");

            string check = null;
            yield return Until(() => (check = role.Peer("checked")) != null, 120, "the client to compare what it was told with this");
            Debug.Log($"[measured] shown lines between two editors over {role.Carrier} {role.Where}, Unity {Application.unityVersion}, {role.delayLeast} to {role.delayMost} ms held each way: the host was told {Dial.Tallies.Count} pulses, each once; the client says: {check}");
            yield return Until(() => role.Peer("left") != null, 60, "the client to leave");
            role.Write("done");
        }
    }

    [Category("ShownClient")]
    public class ShownClientTests : ShownFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator PlaysWhatItPredictsOnceAndTakesNothingBack()
        {
            var role = Role.Read("client");
            Assert.Greater(role.delayLeast, 0, "this test needs each end to hold what it sends and what arrives (PURR_MATCH_DELAY), or the client has nothing to predict ahead of");
            Dial.Tallies.Clear();
            yield return Play(() => Loopback(FreePort(), role.loss, role.delayLeast, role.delayMost), null, 300);
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to open its match and say the room");
            Assert.IsTrue(runner.Request(PurrRequest.Join, room), "as the game's Session.Join(room)");
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, $"to be in the match at {room}");
            yield return Until(() => Said("roster 2 joined 0 left"), 30, "the match's world to show both players");

            // A machine that joins later. What a [View] shows is true from the first frame it shows the object: the
            // bar is the health the host's hit left. What was shown once before it joined is not shown to it: no
            // hit on the Animator, and the spark, which is here with what its Awake left it, never told its Dial.
            Flood flood = null;
            Struck target = null;
            Spark spark = null;
            yield return Until(() => (flood = Of<Flood>("Flood")) != null && (target = Of<Struck>("Target")) != null && target.health == 55 && (spark = Of<Spark>(null)) != null, 30,
                "the match's own Flood, its Target with the health the host's hit left, and the spark the host made");
            Assert.AreEqual(0.55f, target.healthBar.fillAmount, "the bar is the [View]'s: the match's health, from the first frame this machine shows it");
            Assert.IsFalse(target.animator.GetBool("Hit"), "the hit's lines were shown once, to the machines in the match as it landed: not to one that joined after");
            Assert.AreEqual(6, spark.power, "the spark is here with what its Awake left it in the simulation");
            Assert.AreEqual(0, spark.dial.woke, "the spark's Awake lines were shown once, as it was made: a machine that joins later is shown the spark without them");
            Assert.AreEqual(0, Dial.Tallies.Count);
            role.Write("ready");

            // The host's rounds. Meanwhile: how far ahead of the server's word this machine runs
            string final = null;
            uint lead = 0, frames = 0, verified = 0;
            var trips = new List<uint>(1024); // The round trip as each newly verified tick found it
            yield return Until(() =>
            {
                if (runner.status.predictedTick > runner.status.verifiedTick)
                {
                    lead += runner.status.predictedTick - runner.status.verifiedTick;
                    frames++;
                }
                if (runner.status.verifiedTick != verified)
                {
                    verified = runner.status.verifiedTick;
                    trips.Add(runner.status.pingMs);
                }
                return (final = role.Peer("final")) != null;
            }, 300, "the host to end its rounds");
            trips.Sort();
            var ping = trips.Count > 0 ? trips[trips.Count / 2] : 0;
            int pulses = (int)Role.Number(final, "pulses"), made = (int)Role.Number(final, "made");
            yield return Until(() => flood.every == 0 && flood.pulses == pulses && flood.made == made, 30, $"this machine's world to have what the host's has at the end ({final})");
            var settled = runner.status.predictedTick;
            yield return Until(() => runner.status.verifiedTick >= settled + 10, 30, "ten ticks more to be verified");
            Assert.AreEqual(pulses, flood.pulses, "the simulation's own values are the server's, whatever was predicted on the way");
            Assert.AreEqual(made, flood.made);
            Assert.AreEqual((int)Role.Number(final, "health"), target.health);
            Assert.AreEqual(0u, runner.status.resyncs, "the world was sent once, as this machine joined: a predicted tick that went otherwise is run again, not sent again");
            Assert.GreaterOrEqual(ping, (uint)(2 * role.delayLeast), $"each end held what it sent and what arrived: the round trip, the middle one of {trips.Count} ticks', has the least delay twice at least");

            // What the host was told (the server's ticks, each pulse once) against what this machine was
            var theirs = new Dictionary<int, (int made, long at)>();
            foreach (var word in role.Peer("pulses").Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries))
            {
                var parts = word.Split(':');
                theirs[int.Parse(parts[0], CultureInfo.InvariantCulture)] = (int.Parse(parts[1], CultureInfo.InvariantCulture), long.Parse(parts[2], CultureInfo.InvariantCulture));
            }
            var values = new Dictionary<int, (int old, int now)>();
            foreach (var word in role.Peer("values").Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries))
            {
                var parts = word.Split(':');
                values[int.Parse(parts[0], CultureInfo.InvariantCulture)] = (int.Parse(parts[1], CultureInfo.InvariantCulture), int.Parse(parts[2], CultureInfo.InvariantCulture));
            }
            var removed = new HashSet<int>();
            foreach (var word in role.Peer("removed").Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries)) removed.Add(int.Parse(word, CultureInfo.InvariantCulture));
            var late = new HashSet<int>(); // ...and the pulses its stops took that came too late for the one they were called ahead of
            foreach (var word in role.Peer("late").Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries)) late.Add(int.Parse(word, CultureInfo.InvariantCulture));
            Assert.AreEqual(Rounds, values.Count);
            Assert.AreEqual(Rounds, removed.Count);

            // What this machine was told, taken apart. The server's pulses are 1 to `pulses`, each once, in order. A
            // pulse this machine predicted in a tick that had none on the server (the pulses were stopped) was played
            // and stays played, and the server's next pulse, once they start again, has its number: so an entry is
            // such a pulse where the numbers come back to it later, or where it is past the server's last. One stop
            // leaves as many of them as this machine was pulses ahead: one at this delay, and more where an editor
            // stood still for a second and this machine ran further ahead (seen on a machine busy with other work).
            // A stop that came too late for the pulse it was called ahead of took the one after, half a second on:
            // one this machine predicted only where it ran that far ahead.
            var mine = Dial.Tallies;
            var all = $"this machine was told {Each(mine)}; the host's pulses, with their counts: {role.Peer("pulses")}; changed {role.Peer("values")}; stopped {role.Peer("removed")}; stopped too late for the pulse before {role.Peer("late")}";
            var before = pulses + 1; // The first pulse a stop of the host's took: every one before it is the server's own
            foreach (var one in removed) before = Math.Min(before, one);
            foreach (var one in late) before = Math.Min(before, one);
            for (var pulse = 1; pulse < before; pulse++) Assert.AreEqual(1, Told(pulse), $"pulse {pulse} is told once here, however often its tick ran: {all}");

            var never = new bool[mine.Count];
            for (var i = 0; i < mine.Count; i++)
            {
                never[i] = mine[i].pulse > pulses;
                for (var k = i + 1; k < mine.Count && !never[i]; k++) never[i] = mine[k].pulse <= mine[i].pulse;
            }
            var real = new List<Dial.Tallied>();
            int staleStops = 0, predicted = 0;
            for (var i = 0; i < mine.Count; i++)
            {
                if (!never[i])
                {
                    real.Add(mine[i]);
                    continue;
                }
                // Predicted in a tick that never had it on the server: played, and not taken back
                predicted++;
                if (i > 0 && never[i - 1])
                {
                    Assert.AreEqual(mine[i - 1].pulse + 1, mine[i].pulse, $"the pulses this machine predicted past a stop are the stopped one and those after it, each once: {all}");
                    continue;
                }
                Assert.IsTrue(removed.Contains(mine[i].pulse) || late.Contains(mine[i].pulse), $"pulse {mine[i].pulse} is told once here, however often its tick ran, and a second time only where the host stopped it and this machine had predicted it: {all}");
                Assert.AreEqual(real.Count + 1, mine[i].pulse, $"a pulse this machine predicted past a stop is told where the server's own pulse of that number would be: {all}");
                if (removed.Contains(mine[i].pulse)) staleStops++;
            }
            Assert.AreEqual(theirs.Count, real.Count, $"what this machine was told is what the server's machine was, and the pulses it predicted that never were: {all}");
            Assert.AreEqual(pulses, real.Count);

            // The server's pulses: each once, with the count the server's tick had or, where this machine predicted
            // the tick before it heard of a command, an earlier one. Such a line was played once, as predicted: the
            // corrected tick's line is the same line, and plays nothing again
            var counts = new HashSet<int>();
            foreach (var one in theirs.Values) counts.Add(one.made);
            foreach (var one in values.Values) counts.Add(one.old);
            var staleValues = 0;
            var early = new List<double>(); // Milliseconds from this machine's playing of a pulse to the host's: more is earlier
            for (var i = 0; i < real.Count; i++)
            {
                var pulse = i + 1;
                var with = real[i];
                Assert.AreEqual(pulse, with.pulse, $"the server's pulses are told in order, each once: {all}");
                Assert.IsTrue(with.made <= theirs[pulse].made && counts.Contains(with.made), $"pulse {pulse} was handed {with.made} here: the server's tick had {theirs[pulse].made}, and this machine predicts it with that or with a count the match had before. {all}");
                if (values.TryGetValue(pulse, out var value))
                {
                    Assert.AreEqual(value.now, theirs[pulse].made);
                    if (with.made != value.now) staleValues++;
                    continue;
                }
                if (with.made == theirs[pulse].made && !removed.Contains(pulse) && !late.Contains(pulse)) early.Add((theirs[pulse].at - with.at) / (double)TimeSpan.TicksPerMillisecond);
            }
            var ahead = frames > 0 ? lead / (double)frames : 0;
            Assert.GreaterOrEqual(staleValues, 1, $"this machine predicted none of the {Rounds} pulses whose count the host changed {Ahead} ticks ahead before it heard of the change: it ran {ahead:F1} ticks ahead of the last verified one on average, and its frames came {FrameWatch.Longest:F2} s apart at the most. {all}");
            Assert.GreaterOrEqual(staleStops, 1, $"this machine predicted none of the {Rounds} pulses the host stopped {Ahead} ticks ahead before it heard of the stop: it ran {ahead:F1} ticks ahead of the last verified one on average, and its frames came {FrameWatch.Longest:F2} s apart at the most. {all}");

            // Predicted, and not waited for: the middle one of the pulses nothing changed was played here before
            // the host's own playing of it could have reached this machine, were it sent the moment it was played
            early.Sort();
            Assert.GreaterOrEqual(early.Count, 4, all);
            var middle = early[early.Count / 2];
            Assert.Greater(middle, -role.delayLeast, $"a pulse is played as this machine predicts its tick: the middle one of {early.Count} was played {-middle:F0} ms after the host played it, and what the host sends takes {role.delayLeast} ms at the least (from {early[0]:F0} ms before the host to {early[early.Count - 1]:F0} ms before it)");

            var said = $"told {mine.Count} pulses where the host was told {theirs.Count}; of {Rounds} pulses whose count the host changed {Ahead} ticks ahead, {staleValues} were played once with the count predicted and never again with the server's; of {Rounds} the host stopped {Ahead} ticks ahead, {staleStops} were played and not taken back ({predicted} pulses that never were, with the ones predicted after them); " +
                       $"the middle one of {early.Count} unchanged pulses was played {middle:F0} ms before the host played it ({early[0]:F0} to {early[early.Count - 1]:F0}); {ahead:F1} ticks ahead of the last verified one on average; the round trip {ping} ms, the middle one of {trips.Count} ticks'";
            role.Write($"checked {said}");

            Assert.IsTrue(runner.Request(PurrRequest.Leave), "as the game's Session.Leave()");
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline once it left");
            role.Write("left");
        }
    }
}
