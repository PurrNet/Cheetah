// What plain C# reads of a simulated class beyond numbers, and writes of its [Local] fields, proven in a match:
// a reference to another entity read as that object's class, a struct of the
// game's own read whole, lists read with nothing made, an Entity's own questions answered from the frame, and a
// [Local] field written in plain C# reaching the simulation's view, whose answer plain C# reads back.
//
// The Scout's Lookout is the game assembly's own plain code, which the Scout's own fill stores for; this assembly
// reads the same fields as another assembly does, and writes the Scout's [Local] fields as one.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;
using Debug = UnityEngine.Debug;
using Entity = PurrNet.Cheetah.Entity;
using Object = UnityEngine.Object;
// An Entity's GetComponent, TryGetComponent and HasComponent, without the rest of the API's names (its own Time,
// Math and Debug, which simulated code is written against)
using static PurrNet.Cheetah.Identities;

namespace Identities.Tests
{
    public partial class MatchTests
    {
        GameObject post;
        Scout scout;
        Lookout lookout;

        // The Scout, shown and past its first tick: it has found the Launcher, and its entity has its Badge
        IEnumerator TheScout()
        {
            post = GameObject.Find("Scout");
            Assert.IsNotNull(post, "the Arena scene has a Scout");
            scout = post.GetComponent<Scout>();
            lookout = post.GetComponent<Lookout>();
            yield return Until(() => Shown(post) && lookout.watched != null && lookout.known == 1 && lookout.hasBadge, 30, "the Scout to have found the Launcher");
        }

        // Where the value `path` (a field, or a struct's field by its path) is in a row of `type`, and its field
        int OffsetOf(int type, string path, out PurrSchemaField field)
        {
            var offset = 0;
            field = null;
            foreach (var part in path.Split('.'))
            {
                field = runner.schema.Type(type).Field(part);
                Assert.IsNotNull(field, $"the running game has {path}");
                offset += (int)field.offset;
                type = field.@ref;
            }
            return offset;
        }

        // The entity's local fields of `component` in the frame's packet: null where it has none there
        unsafe byte* LocalRow(GameObject item, string component, out int local)
        {
            var type = runner.schema.TypeIndex(component);
            Assert.GreaterOrEqual(type, 0, $"the running game has {component}");
            local = runner.schema.types[type].local;
            Assert.GreaterOrEqual(local, 0, $"{component} has local fields");
            runner.Read(component);
            var id = IdOf(item);
            var n = runner.packet.Rows((uint)local, out var stride, out var entities, out var values, true);
            for (var r = 0; r < n; r++)
            {
                if (runner.packet.Entity((int)entities[r]).id == id) return values + (long)r * stride;
            }
            return null;
        }

        unsafe int LocalInt(GameObject item, string component, string field)
        {
            var row = LocalRow(item, component, out var local);
            if (row == null) return int.MinValue;
            return *(int*)(row + runner.schema.types[local].Field(field).offset);
        }

        // The whole number of `size` bytes at `offset` in the entity's row of `component` in the frame's packet
        // (a float's bits, an entity's first word): long.MinValue where the packet hasn't the component for it
        unsafe long Raw(GameObject item, string component, int offset, int size)
        {
            var row = Row(item, component);
            if (row == null) return long.MinValue;
            return size == 1 ? *(row + offset) : size == 4 ? *(int*)(row + offset) : *(long*)(row + offset);
        }

        float RawFloat(GameObject item, string component, int offset)
        {
            return BitConverter.Int32BitsToSingle((int)Raw(item, component, offset, 4));
        }

        // The list of ints at `offset` in the entity's row of `component`, as the frame's packet has it
        unsafe int[] RawInts(GameObject item, string component, int offset)
        {
            var row = Row(item, component);
            Assert.IsTrue(row != null, $"the packet has {component}");
            var items = (int*)runner.packet.List(*(uint*)(row + offset), 4, out var count);
            var read = new int[count];
            for (var i = 0; i < count; i++) read[i] = items[i];
            return read;
        }

        // The runner's Update over `frames` frames, bracketed as ARunnersFrameAllocatesNothing brackets it, with
        // `each` run before each frame: its average in microseconds, and what it allocated (a frame that asked
        // Unity for the joysticks' names counted apart, as Frame says)
        double measuredAverage;
        long measuredAllocated;
        int measuredFrames;
        string measuredApart;

        IEnumerator Measured(int frames, Action<int> each)
        {
            var start = new GameObject("Frame start").AddComponent<FrameStart>();
            var end = new GameObject("Frame end").AddComponent<FrameEnd>();
            // The Glider's list is made in the match's first thirteen ticks, which are hundreds of frames where frames
            // are short: until then the packet's lists grow, and with them what is kept of them
            var glider = Object.FindAnyObjectByType<Glider>();
            yield return Until(() => glider.bearings.Count >= 13 * Bearings.Count, 20, "the Glider's bearings");
            for (var measure = 0; measure < 5; measure++)
            {
                // A rest first, as ARunnersFrameAllocatesNothing waits: what the pass keeps of the rows and lists to
                // compare grows as they did, up to that many frames late. And a measure in which an entity came or
                // went, which is no frame's ordinary work, is made again
                for (var i = 0; i < PurrIdentities.Resting + PurrIdentities.Restless + 5; i++)
                {
                    each?.Invoke(i);
                    yield return null;
                }
                AllocationsFound.Begin();
                Frame.Reset();
                var finds = runner.Finds;
                for (var i = 0; i < frames; i++)
                {
                    each?.Invoke(i);
                    yield return null;
                }
                measuredAllocated = Frame.Allocated;
                measuredFrames = Frame.Frames;
                measuredAverage = Frame.Ticks * 1e6 / Stopwatch.Frequency / Math.Max(1, measuredFrames);
                measuredApart = Frame.Apart;
                var others = runner.Finds != finds;
                yield return AllocationsFound.Settle();
                measuredApart += AllocationsFound.End();
                if (!others) break;
            }
            Object.Destroy(start.gameObject);
            Object.Destroy(end.gameObject);
        }

        [UnityTest]
        public IEnumerator PlainCodeReadsAReferenceAsTheOtherObjectsClass()
        {
            yield return TheScout();
            var shooter = launcher.GetComponent<Launcher>();
            // The class on the GameObject that shows the entity the field names: in the game's own Update, and in
            // this assembly's reading
            Assert.AreSame(shooter, lookout.watched, "the game's own Update read the Launcher");
            Assert.AreSame(shooter, scout.watched, "another assembly reads the same object");
            var type = runner.schema.TypeIndex("Identities.Scout");
            var at = OffsetOf(type, "watched", out var field);
            Assert.AreEqual("entity", field.kind, "the match has the reference as an entity's handle");
            Assert.AreEqual(IdOf(launcher).birth, (ulong)Raw(post, "Identities.Scout", at, 8), "...and it is the Launcher's");
            Assert.AreEqual(IdOf(launcher).lineage, (ulong)Raw(post, "Identities.Scout", at + 8, 8));
            // One that names nothing is null, and no destroyed object standing in for one
            Assert.IsTrue(ReferenceEquals(lookout.nobody, null) && ReferenceEquals(scout.nobody, null), "a reference that names nothing is null");
            // Frame after frame it is the same object, with nothing looked up
            for (var i = 0; i < 20; i++)
            {
                yield return null;
                Assert.AreSame(shooter, scout.watched);
                Assert.AreSame(shooter, lookout.watched);
            }
            // References in a list, and in a struct
            Assert.AreEqual(1, scout.known.Count);
            Assert.AreSame(shooter, scout.known[0], "a list of references holds the objects' classes");
            Assert.AreSame(shooter, lookout.firstKnown);
            Assert.AreSame(shooter, scout.last.of, "a reference inside a struct is the object's class");
            Assert.AreSame(shooter, lookout.last.of);
            // A field of the launcher that no plain code reads is still never written, though its class is followed
            // now that something refers to it
            shooter.Fire(new Vector3(0, 0, 1));
            yield return Until(() => lookout.last.shots == 1, 10, "the Scout to see the shot");
            Assert.AreEqual(0, (int)typeof(Launcher).GetField("fired").GetValue(shooter), "Launcher.fired is read by no plain code, and stays as the object was made");
        }

        [UnityTest]
        public IEnumerator PlainCodeReadsAStructOfTheGamesOwnWhole()
        {
            yield return TheScout();
            var shooter = launcher.GetComponent<Launcher>();
            var type = runner.schema.TypeIndex("Identities.Scout");
            var atX = OffsetOf(type, "last.at", out var place);
            var atShots = OffsetOf(type, "last.shots", out _);
            var atAlarm = OffsetOf(type, "last.alarm", out var alarm);
            var atOf = OffsetOf(type, "last.of", out _);
            Assert.AreEqual(12u, place.size);
            var changes = 0;
            var between = 0;
            var last = -1f;
            var started = Time.realtimeSinceStartup;
            while (changes < 5)
            {
                yield return null;
                Assert.AreNotEqual(long.MinValue, Raw(post, "Identities.Scout", atX, 4), "the packet has the Scout");
                var x = RawFloat(post, "Identities.Scout", atX);
                // Every value of the struct is this frame's, in this assembly's reading and in the game's own Update
                foreach (var read in new[] { scout.last, lookout.last })
                {
                    Assert.AreEqual(x, read.at.x, "a struct's vector is the frame's");
                    Assert.AreEqual(RawFloat(post, "Identities.Scout", atX + 8), read.at.z);
                    Assert.AreEqual((int)Raw(post, "Identities.Scout", atShots, 4), read.shots, "...and its number");
                    Assert.AreEqual((int)Raw(post, "Identities.Scout", atAlarm, alarm.size == 1 ? 1 : 4), (int)read.alarm, "...and its enum");
                    Assert.AreSame(Raw(post, "Identities.Scout", atOf, 8) != 0 ? shooter : null, read.of, "...and its reference");
                }
                // The Scout writes its ticks there, and a float of the match is the frame's blended value, as a
                // view's is: between the last tick's and this one's
                Assert.That(x, Is.InRange(scout.ticks - 1f, (float)scout.ticks), "a float is blended between the last tick's value and this one's");
                if (x != last) changes++;
                last = x;
                if (Mathf.Abs(x - Mathf.Round(x)) > 0.01f) between++;
                // The same struct in a list is the last tick's, a vector's numbers too
                Assert.AreEqual(1, scout.seen.Count);
                Assert.AreEqual(scout.ticks, scout.seen[0].at.x, "a float in a list is the last tick's value");
                if (Time.realtimeSinceStartup - started > 15) Assert.Fail($"Waited 15 seconds for the Scout's sighting to change five times: it is at {x}");
            }
            Assert.Greater(between, 0, "a frame showed the struct's float between two ticks");
            Assert.AreEqual(Alarm.Quiet, scout.last.alarm);
            shooter.Fire(new Vector3(0, 0, 1));
            yield return Until(() => scout.last.shots == 1, 10, "the Scout to see the shot");
            Assert.AreEqual(Alarm.Raised, scout.last.alarm);
            yield return Until(() => scout.last.at.z == 1f, 10, "the sighting's place to have blended to the shot's");
        }

        [UnityTest]
        public IEnumerator PlainCodeReadsAListWithNothingMade()
        {
            yield return TheScout();
            var type = runner.schema.TypeIndex("Identities.Scout");
            var at = OffsetOf(type, "counts", out var field);
            Assert.AreEqual("list", field.kind);
            var list = scout.counts;
            Assert.IsNotNull(list);
            Assert.AreEqual(0, list.Count, "empty as the match has it");
            scout.Count(10, 3);
            yield return Until(() => lookout.counted == 3, 10, "the match to count three");
            Assert.AreEqual(33, lookout.countSum, "the game's own Update read the three");
            CollectionAssert.AreEqual(new[] { 10, 11, 12 }, scout.counts, "another assembly reads the same list");
            Assert.AreSame(list, scout.counts, "the list is the object's own, filled again where it is");
            // ...which is the packet's own
            CollectionAssert.AreEqual(RawInts(post, "Identities.Scout", at), scout.counts);
            // Longer than it has had room for, and then empty
            scout.Count(100, 40);
            yield return Until(() => lookout.counted == 43, 10, "the match to count forty more");
            Assert.AreEqual(139, scout.counts[42]);
            Assert.AreEqual(10, scout.counts[0]);
            Assert.AreSame(list, scout.counts);

            // Read every frame, by the game's Update and from here, a list that doesn't grow makes nothing: nor does
            // the struct, the references or the rest of what the frame stores
            if (!Allocations.Find()) Assert.Ignore($"Unity {Application.unityVersion} counts managed allocations in none of the ways known here, so the frame's can't be measured: {Allocations.Tried}");
            var sum = 0L;
            yield return Measured(200, i => sum += scout.counts[i % 43] + scout.known.Count);
            var unit = Allocations.Unit;
            Allocations.Done();
            Assert.Greater(sum, 0);
            Debug.Log($"[measured] PurrRunner.Update with a list of 43 read each frame, Unity {Application.unityVersion}: {measuredAverage:F1} microseconds a frame on average over {measuredFrames} frames showing {runner.packet.EntityCount} entities; {measuredAllocated} {unit}{measuredApart}");
            Assert.AreEqual(0, measuredAllocated, $"the runner's Update made {measuredAllocated} {unit} over {measuredFrames} frames reading a list, a struct and references");

            // What a long list costs the frame's pass: it is compared whole with what the List<int> holds each frame
            // the Scout's fields are stored in, and written only where it differs (it was each element written
            // over every frame)
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            PurrIdentities.Timed = true;
            for (var i = 0; i < 200; i++) yield return null;
            PurrIdentities.Timed = false;
            var few = PurrIdentities.TimedTicks * 1e6 / Stopwatch.Frequency / Math.Max(1, PurrIdentities.TimedPasses);
            scout.Count(1000, 10000);
            yield return Until(() => lookout.counted == 10043, 10, "the match to count ten thousand more");
            Assert.AreEqual(10999, scout.counts[10042]);
            PurrIdentities.TimedTicks = 0;
            PurrIdentities.TimedPasses = 0;
            PurrIdentities.Timed = true;
            for (var i = 0; i < 200; i++) yield return null;
            PurrIdentities.Timed = false;
            var many = PurrIdentities.TimedTicks * 1e6 / Stopwatch.Frequency / Math.Max(1, PurrIdentities.TimedPasses);
            Debug.Log($"[measured] the frame's pass with a list of 10043 ints read, Unity {Application.unityVersion}: {many:F1} microseconds a frame on average over {PurrIdentities.TimedPasses} frames, against {few:F1} with 43: {(many - few) * 1000 / 10000:F2} nanoseconds an element");

            scout.Forget();
            yield return Until(() => lookout.counted == 0, 10, "the match to empty the list");
            Assert.AreEqual(0, scout.counts.Count);
            Assert.AreSame(list, scout.counts);
        }

        [UnityTest]
        public IEnumerator AnEntityAnswersItsQuestionsInPlainCode()
        {
            yield return TheScout();
            var shooter = launcher.GetComponent<Launcher>();
            // The game's own Update asked the Scout's entity and the Launcher's
            Assert.IsTrue(lookout.hasBadge && lookout.gotBadge, "the Scout's entity has the Badge its first tick gave it");
            Assert.AreEqual(3, lookout.rank, "an Entity's GetComponent of a component that is a struct is its value");
            Assert.AreEqual(3, lookout.triedRank);
            Assert.IsFalse(lookout.hasHealth, "...and it has no Health");
            Assert.AreSame(shooter, lookout.launcherOfEntity, "an Entity's GetComponent of a simulated class is the one on the object showing it");
            Assert.IsTrue(lookout.launcherHasLauncher);
            Assert.IsTrue(ReferenceEquals(lookout.scoutOfLauncher, null), "...and null for a class its entity hasn't");

            // ...and so does another assembly's plain code
            var self = scout.entity;
            Assert.AreNotEqual(default(Entity), self);
            Assert.IsTrue(self.HasComponent<Badge>());
            Assert.AreEqual(3, self.GetComponent<Badge>().rank);
            Assert.IsTrue(self.TryGetComponent<Badge>(out var badge) && badge.rank == 3);
            Assert.AreSame(scout, self.GetComponent<Scout>());
            Assert.IsTrue(self.TryGetComponent<Scout>(out var same) && ReferenceEquals(same, scout));
            Assert.IsTrue(self.HasComponent<Scout>());
            Assert.IsFalse(self.HasComponent<Launcher>());
            Assert.IsTrue(ReferenceEquals(self.GetComponent<Launcher>(), null));
            Assert.IsFalse(self.TryGetComponent<Launcher>(out var none) || !ReferenceEquals(none, null));
            Assert.AreSame(shooter, shooter.entity.GetComponent<Launcher>());
            Assert.IsFalse(shooter.entity.HasComponent<Badge>(), "the Launcher's entity has no Badge");
            Assert.AreEqual(0, shooter.entity.GetComponent<Badge>().rank, "...so its value is the default");
            Assert.IsFalse(shooter.entity.TryGetComponent<Badge>(out _));

            // No entity, and one the frame hasn't: nothing, and nothing thrown
            foreach (var entity in new[] { default(Entity), new Entity(0x7fff0001, 0x7fff0002) })
            {
                Assert.IsFalse(entity.HasComponent<Badge>());
                Assert.IsFalse(entity.HasComponent<Scout>());
                Assert.IsTrue(ReferenceEquals(entity.GetComponent<Scout>(), null));
                Assert.AreEqual(0, entity.GetComponent<Badge>().rank);
                Assert.IsFalse(entity.TryGetComponent<Badge>(out _));
            }

            // A class that comes and goes, asked of its entity
            var health = patient.GetComponent<Health>();
            var sick = health.entity;
            Assert.IsFalse(sick.HasComponent<Poisoned>());
            Assert.IsTrue(ReferenceEquals(sick.GetComponent<Poisoned>(), null));
            health.Poison();
            yield return Until(() => sick.HasComponent<Poisoned>(), 10, "the Patient to be poisoned");
            yield return Until(() => !ReferenceEquals(sick.GetComponent<Poisoned>(), null), 10, "the Patient's object to have its Poisoned");
            Assert.AreSame(patient.GetComponent<Poisoned>(), sick.GetComponent<Poisoned>());
            health.Cure();
            yield return Until(() => !sick.HasComponent<Poisoned>(), 10, "the Patient to be cured");
            yield return Until(() => ReferenceEquals(sick.GetComponent<Poisoned>(), null), 10, "the Patient's Poisoned to be off");
        }

        // Match.FindAll<T>() of a component struct in plain C#: this frame's rows, each
        // with its entity, read with nothing made; one kept into the next frame throws rather than read what is gone
        [UnityTest]
        public IEnumerator FindAllInPlainCodeReadsAComponentsRowsThisFrame()
        {
            yield return TheScout();
            var found = PurrNet.Cheetah.Match.FindAll<Badge>();
            Assert.AreEqual(1, found.Count, "the Scout's entity alone has a Badge");
            Assert.AreEqual(3, found[0].rank);
            Assert.AreEqual(scout.entity, found.Entity(0));
            var seen = 0;
            foreach (var badge in found)
            {
                Assert.AreEqual(3, badge.rank);
                seen++;
            }
            Assert.AreEqual(1, seen);
            Assert.Throws<ArgumentOutOfRangeException>(() => _ = found[1]);
            Assert.Throws<InvalidOperationException>(() => PurrNet.Cheetah.Match.FindAll<Scout>(), "a simulated class is found by Unity in plain C#");

            // A frame's reads, after the first: nothing for the GC
            var ranks = 0;
            var before = GC.GetAllocatedBytesForCurrentThread();
            for (var i = 0; i < 1000; i++)
            {
                var rows = PurrNet.Cheetah.Match.FindAll<Badge>();
                foreach (var badge in rows) ranks += badge.rank;
                ranks += rows.Entity(0) == scout.entity ? 1 : 0;
            }
            var made = GC.GetAllocatedBytesForCurrentThread() - before;
            Assert.AreEqual(4000, ranks);
            Assert.AreEqual(0, made, "FindAll, its foreach and its rows make nothing");

            // Kept into the next frame
            yield return null;
            Assert.Throws<InvalidOperationException>(() => _ = found[0]);
            Assert.Throws<InvalidOperationException>(() => found.Entity(0));
            Assert.AreEqual(3, PurrNet.Cheetah.Match.FindAll<Badge>()[0].rank, "found again, this frame's");
        }

        [UnityTest]
        public IEnumerator PlainCodeWritesALocalFieldTheSimulationsViewReads()
        {
            yield return TheScout();
            Assert.AreEqual(1, lookout.answered, "the view answers what nothing asked yet: 0 * 2 + 1");
            // The game's own plain code writes it (what a button would call), and the view's answer comes back: the
            // write goes to the simulation before the next frame's views run, and that frame stores the answer
            lookout.Ask(7);
            Assert.AreEqual(7, scout.asked, "the field is what was written, at once");
            yield return Until(() => lookout.answered == 15, 10, "the view to answer 7");
            Assert.AreEqual(15, scout.answered, "another assembly reads the answer too");
            Assert.AreEqual(7, LocalInt(post, "Identities.Scout", "asked"), "the simulation's local fields have what plain C# wrote");
            Assert.AreEqual(15, LocalInt(post, "Identities.Scout", "answered"));
            Assert.AreEqual(7, scout.asked, "a field the simulation only reads stays what plain C# wrote");

            // Another assembly's plain code writes it: this one
            scout.asked = 20;
            yield return Until(() => scout.answered == 41, 10, "the view to answer 20");
            Assert.AreEqual(41, lookout.answered);
            Assert.AreEqual(20, LocalInt(post, "Identities.Scout", "asked"));

            // Written again and again, the last one a frame is what the simulation has
            for (var i = 0; i < 10; i++)
            {
                scout.asked = 100 + i;
                scout.asked += 1;
                yield return null;
            }
            yield return Until(() => scout.answered == 221, 10, "the view to answer 110");

            // A field the view writes and reads is the simulation's to keep: plain C# reads it grow
            var shown = scout.shownFor;
            yield return Until(() => scout.shownFor > shown + 0.05f, 10, "the view's own count to grow");
            Assert.AreEqual(scout.shownFor, lookout.shownFor, "the game's own Update read this frame's");

            // A [Local] field nothing the simulation runs touches is plain C#'s own: it stays what was written, and
            // nothing of it is sent
            lookout.Keep(5);
            scout.mine += 4;
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(9, lookout.Kept);
            Assert.AreEqual(9, scout.mine);
            Assert.AreEqual(0, LocalInt(post, "Identities.Scout", "mine"), "the simulation's own value of it is as it was made");
            Assert.AreEqual(221, scout.answered, "...and the rest is as it was");

            // Two [Local] fields none of the game's C# touches in simulated code, which a view written as Purr
            // reads and writes (Hails.purr). The lowering says they are plain C#'s own; purr's build says what the
            // view does, and the scripts were compiled by it: the write is sent, and the answer is read here
            Assert.AreEqual(100, lookout.hailedBack, "the Purr view answers what nothing hailed yet: 0 + 100");
            lookout.Hail(4);
            Assert.AreEqual(4, scout.hailed, "the field is what was written, at once");
            yield return Until(() => lookout.hailedBack == 104, 10, "the view written as Purr to answer 4");
            Assert.AreEqual(104, scout.hailedBack, "another assembly reads the answer too");
            Assert.AreEqual(4, LocalInt(post, "Identities.Scout", "hailed"), "the simulation's local fields have what plain C# wrote");
            Assert.AreEqual(4, scout.hailed, "a field the simulation only reads stays what plain C# wrote");
            scout.hailed = 9;
            yield return Until(() => scout.hailedBack == 109, 10, "...and what another assembly's code writes");
            Assert.AreEqual(9, lookout.Kept, "what is plain C#'s own is still its own");

            // What a frame costs with a [Local] field written every frame, against one with none written: the
            // runner's Update, bracketed as ARunnersFrameAllocatesNothing brackets it
            if (!Allocations.Find()) Assert.Ignore($"Unity {Application.unityVersion} counts managed allocations in none of the ways known here, so the frame's can't be measured: {Allocations.Tried}");
            const int frames = 200;
            yield return Measured(frames, null);
            var quiet = measuredAverage;
            var quietAllocated = measuredAllocated;
            var quietApart = measuredApart;
            scout.asked = 1;
            yield return null;
            yield return null;
            yield return Measured(frames, i => scout.asked = 1000 + i);
            var unit = Allocations.Unit;
            Allocations.Done();
            Debug.Log($"[measured] PurrRunner.Update with a [Local] field written every frame, Unity {Application.unityVersion}: {measuredAverage:F1} microseconds a frame on average over {measuredFrames} frames, against {quiet:F1} with none written; {measuredAllocated} {unit}{measuredApart} ({quietAllocated}{quietApart} with none written)");
            Assert.AreEqual(0, quietAllocated, "a frame nothing wrote in makes nothing");
            Assert.AreEqual(0, measuredAllocated, $"the runner's Update made {measuredAllocated} {unit} over {measuredFrames} frames sending a [Local] field each");
            yield return Until(() => scout.answered == (1000 + frames - 1) * 2 + 1, 10, "the view to answer the last one written");
        }
    }
}
