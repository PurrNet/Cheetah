// What the runner's frame costs by how many objects are shown: the Crowd scene (Assets/Game/Crowd.cs, Member.cs; made
// by Assets/Editor/CrowdSetup.cs) with a thousand members and with ten thousand, standing, walking, one in a
// hundred of them walking, and with one more or one fewer each tick. A measurement,
// printed as a [measured] line: nothing is held to a number, since a number is this machine's and this moment's.
// Run by itself, with nothing else building:
//   node unity/tests/run.mjs ... --only play --filter CrowdTests
// And what makes the frame cheap, held: a frame with the last frame's entities looks none of them up, an object
// the simulation didn't move is asked nothing, and one that moves among many that stand is the only one written.
// The scene is not in Build Settings, so it is opened by its path, which an editor does: an editor's test.

#if UNITY_EDITOR
using System;
using System.Collections;
using System.Collections.Generic;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using Unity.Profiling;
using Unity.Collections;
using UnityEngine.Jobs;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using Object = UnityEngine.Object;
using static PurrNet.Cheetah.Identities;
using Stopwatch = System.Diagnostics.Stopwatch;

namespace Identities.Tests
{
    public class CrowdTests
    {
        const string Scene = "Assets/Scenes/Crowd.unity";
        const int Frames = 240;

        PurrRunner runner;
        Crowd crowd;
        int gone;

        [UnitySetUp]
        public IEnumerator StartTheMatch()
        {
            gone = 0;
            yield return EditorSceneManager.LoadSceneAsyncInPlayMode(Scene, new LoadSceneParameters(LoadSceneMode.Single));
            crowd = Object.FindAnyObjectByType<Crowd>();
            Assert.IsNotNull(crowd, "the Crowd scene has a Crowd");
            PurrIdentities.RunnerForOpenScenes();
            runner = Object.FindAnyObjectByType<PurrRunner>();
            Assert.IsNotNull(runner, "a scene with simulated classes gets a runner");
            Assert.IsTrue(runner.running, "the game started: Library/Purr has the build the run before this one made");
            yield return Until(() => Shown(crowd.gameObject), 30, "the match to show the scene's crowd");
        }

        [UnityTearDown]
        public IEnumerator EndTheMatch()
        {
            if (runner != null) Object.Destroy(runner.gameObject);
            yield return null;
        }

        static bool Shown(GameObject item)
        {
            return item.TryGetComponent<PurrEntity>(out var view) && view.showing;
        }

        static IEnumerator Until(Func<bool> done, float seconds, string what, Func<string> state = null)
        {
            var started = Time.realtimeSinceStartup;
            while (!done())
            {
                if (Time.realtimeSinceStartup - started > seconds) Assert.Fail($"Waited {seconds} seconds for {what}{(state == null ? "" : $" ({state()})")}");
                yield return null;
            }
        }

        // The job's counters, for a wait on them that ran out
        static string JobState(PurrRunner runner, int jobs, int holds)
        {
            return $"job frames {runner.JobFrames} from {jobs}, holds {runner.JobHolds} from {holds}, the array made {runner.JobBuilds} times and let go as no faster {runner.JobSlow}";
        }

        static double Median(List<double> samples)
        {
            var sorted = new List<double>(samples);
            sorted.Sort();
            return sorted.Count == 0 ? 0 : sorted.Count % 2 == 1 ? sorted[sorted.Count / 2] : (sorted[sorted.Count / 2 - 1] + sorted[sorted.Count / 2]) / 2;
        }

        static string Tails(List<double> samples)
        {
            var sorted = new List<double>(samples);
            sorted.Sort();
            return $"{sorted[(sorted.Count * 95 + 99) / 100 - 1]:F0}/{sorted[(sorted.Count * 99 + 99) / 100 - 1]:F0}";
        }

        // What marker `n` took, in microseconds, in the frame whose packet the runner has: this frame's so far where the
        // runner's frame came before the test's in it (the first marker, the game's frame, has run), else the last one's
        static double Taken(ProfilerRecorder[] recorders, int n)
        {
            return (recorders[0].CurrentValue > 0 ? recorders[n].CurrentValue : recorders[n].LastValue) / 1000.0;
        }

        // The median microseconds of the next frames inside each of the runner's markers: the game's own frame (the
        // ticks that were due and the packet's writing), the showing after it, and each of the showing's passes
        IEnumerator Measure(List<string> said, string doing, Action<int> ticked = null)
        {
            var names = new List<string> { "Frame", "Show" };
            foreach (var pass in PurrRunner.showPasses) names.Add("Show." + pass);
            names.Add("Show.Place.Workers");
            names.Add("Show.Place.Remaining");
            foreach (var phase in new[] { "Lines", "Views", "Write", "Native", "Read", "Fill", "Late" })
                names.Add("Show.Shown." + phase);
            var recorders = new ProfilerRecorder[names.Count];
            var samples = new List<double>[names.Count];
            for (var n = 0; n < names.Count; n++)
            {
                recorders[n] = ProfilerRecorder.StartNew(ProfilerCategory.Scripts, "PurrNet.Cheetah." + names[n]);
                samples[n] = new List<double>();
            }
            yield return null;
            yield return null;
            // The game's frame apart by how many ticks were due in it: one with none is the packet's writing alone
            List<double> none = new List<double>(), one = new List<double>(), more = new List<double>();
            // ...and the classes' pass in the frames with a tick, which are the ones a class's rows change in
            var classes = new List<double>();
            var placed = names.IndexOf("Show.Placed");
            // ...and the components' too (`ticked`: what the test asks of the match after each tick)
            var lives = new List<double>();
            var live = names.IndexOf("Show.Live");
            var tick = runner.packet.Tick;
            for (var i = 0; i < Frames; i++)
            {
                yield return null;
                for (var n = 0; n < names.Count; n++) samples[n].Add(Taken(recorders, n));
                var ticks = runner.packet.Tick - tick;
                tick = runner.packet.Tick;
                (ticks == 0 ? none : ticks == 1 ? one : more).Add(Taken(recorders, 0));
                if (ticks == 0) continue;
                if (placed >= 0) classes.Add(Taken(recorders, placed));
                if (live >= 0) lives.Add(Taken(recorders, live));
                ticked?.Invoke(i);
            }
            foreach (var recorder in recorders) recorder.Dispose();
            var passes = new List<string>();
            for (var n = 2; n < names.Count; n++) passes.Add($"{names[n].Substring("Show.".Length)} {Median(samples[n]):F0}");
            said.Add($"{doing}, the game's frame {Median(samples[0]):F0} (with no tick {Median(none):F0} in {none.Count} frames, with one {Median(one):F0} in {one.Count}, with more {Median(more):F0} in {more.Count}) and the showing {Median(samples[1]):F0} ({string.Join(", ", passes)}; Placed in the {classes.Count} frames with a tick {Median(classes):F0}, Live {Median(lives):F0}), frame p95/p99 {Tails(samples[0])}, showing p95/p99 {Tails(samples[1])}");
        }

        // The same of the frames in which an entity came, as a game that spawns something most ticks has them: one
        // more member is asked for after each tick, and the frames whose packet has more entities than the last one's
        // are measured, the first `Came` of them (the object that shows the new one is made in such a frame, which is
        // Unity's Instantiate and in the finding). Or, with `going`, of those in which one went: the member of the
        // next of those numbers is dropped after each tick, and the frames with fewer entities are measured.
        const int Came = 60;

        IEnumerator MeasureComing(List<string> said, string doing, int[] going = null, bool compareShifts = false, bool bullets = false)
        {
            var next = 0;
            var names = new List<string> { "Frame", "Show" };
            foreach (var pass in PurrRunner.showPasses) names.Add("Show." + pass);
            names.AddRange(new[] { "Show.Place.Map", "Show.Place.RemapJob", "Show.Place.Workers", "Show.Place.Remaining", "Show.Place.Keep" });
            var baseline = compareShifts ? names.ConvertAll(_ => new List<double>()).ToArray() : null;
            var recorders = new ProfilerRecorder[names.Count];
            var samples = new List<double>[names.Count];
            for (var n = 0; n < names.Count; n++)
            {
                recorders[n] = ProfilerRecorder.StartNew(ProfilerCategory.Scripts, "PurrNet.Cheetah." + names[n]);
                samples[n] = new List<double>();
            }
            yield return null;
            yield return null;
            var tick = runner.packet.Tick;
            var entities = runner.packet.EntityCount;
            var started = Time.realtimeSinceStartup;
            while (samples[0].Count < Came || (compareShifts && baseline[0].Count < Came))
            {
                if (Time.realtimeSinceStartup - started > 120) Assert.Fail($"Waited 120 seconds for {Came} frames in which a member {(going != null ? "went" : "came")}");
                yield return null;
                if (going != null ? runner.packet.EntityCount < entities : runner.packet.EntityCount > entities)
                {
                    var target = compareShifts && !runner.ReuseShiftedRows ? baseline : samples;
                    for (var n = 0; n < names.Count; n++) target[n].Add(Taken(recorders, n));
                    if (compareShifts) runner.ReuseShiftedRows = !runner.ReuseShiftedRows;
                }
                entities = runner.packet.EntityCount;
                if (runner.packet.Tick == tick) continue;
                tick = runner.packet.Tick;
                if (bullets) crowd.Fire(1);
                else if (going == null) crowd.Fill(1);
                else if (next < going.Length)
                {
                    crowd.Drop(going[next++]);
                    gone++;
                }
            }
            foreach (var recorder in recorders) recorder.Dispose();
            Report(samples, doing);
            if (compareShifts) Report(baseline, doing + " rechecking shifted rows");

            void Report(List<double>[] samples, string doing)
            {
                var passes = new List<string>();
                for (var n = 2; n < names.Count; n++) passes.Add($"{names[n].Substring("Show.".Length)} {Median(samples[n]):F0}");
                said.Add($"{doing}, the {Came} frames in which one {(going != null ? "went" : "came")}: the game's frame {Median(samples[0]):F0} and the showing {Median(samples[1]):F0} ({string.Join(", ", passes)})");
            }
        }

        // The numbers of `many` members from the middle of those
        static int[] FromTheMiddle(Member[] members, int many)
        {
            var numbers = new List<int>();
            foreach (var member in members) numbers.Add(member.number);
            numbers.Sort();
            return numbers.GetRange(numbers.Count / 2, many).ToArray();
        }

        // What to hold the walking crowd's placing against: as many GameObjects of Unity's own at the scene's root, with
        // nothing on them, each written a new place once a frame by a loop over an array of their Transforms in the
        // order they were made. The median microseconds of the loop.
        IEnumerator MeasurePlain(List<string> said, int count)
        {
            var plain = new Transform[count];
            for (var i = 0; i < count; i++) plain[i] = new GameObject("Plain").transform; // At the scene's root, as the members are
            yield return null;
            var samples = new List<double>();
            var watch = new System.Diagnostics.Stopwatch();
            for (var frame = 0; frame < Frames; frame++)
            {
                watch.Restart();
                for (var i = 0; i < plain.Length; i++)
                {
                    plain[i].SetLocalPositionAndRotation(new Vector3(i % 100 * 2, 0, 20 + i / 100 * 2 + frame * 0.01f), Quaternion.identity);
                }
                watch.Stop();
                samples.Add(watch.Elapsed.TotalMilliseconds * 1000.0);
                yield return null;
            }
            // ...and the same places written by a job of Unity's over the same Transforms (a TransformAccessArray, each
            // root a thread's own), waited for where it is scheduled: its places filled, the job and the wait
            var access = new UnityEngine.Jobs.TransformAccessArray(plain);
            var places = new Unity.Collections.NativeArray<Vector3>(count, Unity.Collections.Allocator.Persistent);
            var jobbed = new List<double>();
            for (var frame = 0; frame < Frames; frame++)
            {
                watch.Restart();
                for (var i = 0; i < count; i++) places[i] = new Vector3(i % 100 * 2, 1, 20 + i / 100 * 2 + frame * 0.01f);
                UnityEngine.Jobs.IJobParallelForTransformExtensions.Schedule(new PlainWrite { places = places }, access).Complete();
                watch.Stop();
                jobbed.Add(watch.Elapsed.TotalMilliseconds * 1000.0);
                yield return null;
            }
            Assert.AreEqual(1f, plain[count - 1].localPosition.y, "the job wrote them");
            var burst = "";
#if PURR_TEST_BURST
            // ...and by the same job compiled by Burst, where the project has it (PurrNet brings it)
            var compiled = new List<double>();
            UnityEngine.Jobs.IJobParallelForTransformExtensions.Schedule(new PlainWriteCompiled { places = places }, access).Complete();
            for (var frame = 0; frame < Frames; frame++)
            {
                watch.Restart();
                for (var i = 0; i < count; i++) places[i] = new Vector3(i % 100 * 2, 2, 20 + i / 100 * 2 + frame * 0.01f);
                UnityEngine.Jobs.IJobParallelForTransformExtensions.Schedule(new PlainWriteCompiled { places = places }, access).Complete();
                watch.Stop();
                compiled.Add(watch.Elapsed.TotalMilliseconds * 1000.0);
                yield return null;
            }
            Assert.AreEqual(2f, plain[count - 1].localPosition.y, "the compiled job wrote them");
            burst = $", by the job compiled by Burst {Median(compiled):F0}";
#endif
            // What a job over them costs when nearly none is to be written (each looked at, one in a hundred written),
            // which is what says from how many moved objects a job is worth scheduling
            var few = new List<double>();
            for (var frame = 0; frame < Frames; frame++)
            {
                watch.Restart();
                UnityEngine.Jobs.IJobParallelForTransformExtensions.Schedule(new PlainWriteSome { places = places, every = 100, height = 3 + frame }, access).Complete();
                watch.Stop();
                few.Add(watch.Elapsed.TotalMilliseconds * 1000.0);
                yield return null;
            }
            // ...and what keeping the job's array of them costs: made anew, given every Transform again, one set in
            // its place, and one taken out and put back
            var upkeep = new List<double>[4];
            for (var n = 0; n < upkeep.Length; n++) upkeep[n] = new List<double>();
            for (var round = 0; round < 40; round++)
            {
                watch.Restart();
                var again = new UnityEngine.Jobs.TransformAccessArray(plain);
                watch.Stop();
                upkeep[0].Add(watch.Elapsed.TotalMilliseconds * 1000.0);
                again.Dispose();
                watch.Restart();
                access.SetTransforms(plain);
                watch.Stop();
                upkeep[1].Add(watch.Elapsed.TotalMilliseconds * 1000.0);
                watch.Restart();
                for (var i = 0; i < 100; i++) access[i * (count / 100)] = plain[i * (count / 100)];
                watch.Stop();
                upkeep[2].Add(watch.Elapsed.TotalMilliseconds * 1000.0 / 100);
                watch.Restart();
                for (var i = 0; i < 100; i++)
                {
                    access.RemoveAtSwapBack(i * (count / 100));
                    access.Add(plain[i * (count / 100)]);
                }
                watch.Stop();
                upkeep[3].Add(watch.Elapsed.TotalMilliseconds * 1000.0 / 100);
                if (round % 8 == 0) yield return null;
            }
            access.Dispose();
            places.Dispose();
            foreach (var made in plain) Object.Destroy(made.gameObject);
            yield return null;
            said.Add($"{count} GameObjects of Unity's own written by a plain loop {Median(samples):F0}, by a job over them {Median(jobbed):F0}{burst}, by a job that writes one in a hundred of them {Median(few):F0}; the job's array of them made anew {Median(upkeep[0]):F0}, given them all again {Median(upkeep[1]):F0}, one set in its place {Median(upkeep[2]):F2}, one taken out and put back {Median(upkeep[3]):F2}");
        }

        struct PlainWriteSome : UnityEngine.Jobs.IJobParallelForTransform
        {
            [Unity.Collections.ReadOnly] public Unity.Collections.NativeArray<Vector3> places;
            public int every;
            public float height;

            public void Execute(int index, UnityEngine.Jobs.TransformAccess transform)
            {
                if (index % every != 0) return;
                var at = places[index];
                at.y = height;
                transform.SetLocalPositionAndRotation(at, Quaternion.identity);
            }
        }

#if PURR_TEST_BURST
        [Unity.Burst.BurstCompile(CompileSynchronously = true)]
        struct PlainWriteCompiled : UnityEngine.Jobs.IJobParallelForTransform
        {
            [Unity.Collections.ReadOnly] public Unity.Collections.NativeArray<Vector3> places;

            public void Execute(int index, UnityEngine.Jobs.TransformAccess transform)
            {
                transform.SetLocalPositionAndRotation(places[index], Quaternion.identity);
            }
        }
#endif

        struct PlainWrite : UnityEngine.Jobs.IJobParallelForTransform
        {
            [Unity.Collections.ReadOnly] public Unity.Collections.NativeArray<Vector3> places;

            public void Execute(int index, UnityEngine.Jobs.TransformAccess transform)
            {
                transform.SetLocalPositionAndRotation(places[index], Quaternion.identity);
            }
        }

        // (`gone`: how many the test dropped)
        IEnumerator Members(int count, Action<Member[]> found)
        {
            if (count > crowd.made - gone) crowd.Fill(count - (crowd.made - gone));
            Member[] members = null;
            yield return Until(() =>
            {
                members = SceneObjects.All<Member>();
                return members.Length == count && Array.TrueForAll(members, m => Shown(m.gameObject));
            }, 120, $"{count} members shown");
            found(members);
        }

        // The Purr component a Burden shows as (what purr generates, which this assembly can't name)
        static PurrComponent BurdenOf(Member member)
        {
            foreach (var component in member.GetComponents<PurrComponent>())
                if (component != null && component.PurrName == "Identities.Burden") return component;
            return null;
        }

        static int BurdenIsOf(PurrComponent burden) => (int)burden.GetType().GetField("of").GetValue(burden);

        // Each member's Burden on its GameObject, read
        IEnumerator Load(Member[] members)
        {
            crowd.Load();
            Assert.IsTrue(runner.Read("Identities.Burden"));
            yield return Until(() => Array.TrueForAll(members, m => BurdenOf(m) != null), 30, "every member's Burden to show");
        }

        static float BurdenWeighs(PurrComponent burden) => (float)burden.GetType().GetField("weight").GetValue(burden);

        // Writes a component's field, as a script would
        static PurrComponent Mark(Member member)
        {
            var burden = BurdenOf(member);
            burden.GetType().GetField("of").SetValue(burden, -1);
            return burden;
        }

        // A component is its own member's in every frame: when others leave and every row after them moves up, when
        // a script destroys one (it's made again), and when an object shows another entity. It is written where the
        // match changed it and nowhere else, so what a script put in a field stands until then
        [UnityTest]
        public IEnumerator AMembersComponentIsItsOwnAsOthersComeAndGo()
        {
            Member[] members = null;
            yield return Members(200, found => members = found);
            yield return Load(members);
            foreach (var member in members) Assert.AreEqual(member.number, BurdenIsOf(BurdenOf(member)), "each has its own");

            // While they stand, a frame looks for no component and writes none
            yield return null;
            var passes = runner.LiveHeldPasses;
            var stored = runner.LiveStored;
            var marked = Array.Find(members, m => m.number == 151);
            var written = Mark(marked);
            for (var i = 0; i < 10; i++) yield return null;
            Assert.GreaterOrEqual(runner.LiveHeldPasses, passes + 10, "each row went into the component the last frame's went into");
            Assert.AreEqual(stored, runner.LiveStored, "no component was written: the match changed none");
            Assert.AreEqual(-1, BurdenIsOf(written), "a field a script wrote stands");

            // Every other one changes, and not the marked: those are written
            crowd.Weigh(2, 3f);
            yield return Until(() => Array.TrueForAll(members, m => m.number % 2 != 0 || BurdenWeighs(BurdenOf(m)) == 3f), 30, "every other member's Burden to weigh 3");
            // (In more than one frame: a float goes from what it was to what it is over a tick)
            Assert.Greater(runner.LiveStored, stored);
            Assert.AreEqual(0, (runner.LiveStored - stored) % 100, "the hundred the match changed were written, and no other");
            Assert.AreEqual(-1, BurdenIsOf(written), "a field a script wrote stands while others' change");

            // Others go, before the marked and after it, and every row between them moves
            stored = runner.LiveStored;
            foreach (var number in new[] { 0, 77, 78, 199 }) crowd.Drop(number);
            gone += 4;
            yield return Members(196, found => members = found);
            yield return null;
            Assert.AreEqual(stored, runner.LiveStored, "none was written for having another row");
            Assert.AreEqual(-1, BurdenIsOf(written), "a field a script wrote stands as others go");
            foreach (var member in members)
            {
                Assert.AreEqual(1, Array.FindAll(member.GetComponents<PurrComponent>(), c => c.PurrName == "Identities.Burden").Length, "one each");
                if (member != marked) Assert.AreEqual(member.number, BurdenIsOf(BurdenOf(member)), "each still has its own, at another row");
            }

            // ...until the match changes it: all of it is the match's again
            crowd.Weigh(151, 4f);
            yield return Until(() => BurdenWeighs(written) == 4f, 30, "the marked member's Burden to weigh 4");
            Assert.AreEqual(151, BurdenIsOf(written), "the match changed the component, and every field of it is the match's");

            // What is typed in the Inspector is the match's again in the next frame, which the Inspector is to show
            using (var typed = new UnityEditor.SerializedObject(written))
            {
                typed.FindProperty("of").intValue = -5;
                typed.ApplyModifiedPropertiesWithoutUndo();
            }
            yield return null;
            yield return null;
            Assert.AreEqual(151, BurdenIsOf(written), "a field typed over in the Inspector is the match's again");

            var robbed = members[50];
            var had = BurdenOf(robbed);
            Object.Destroy(had);
            yield return null;
            yield return null;
            Assert.IsTrue(had == null);
            Assert.IsNotNull(BurdenOf(robbed), "one a script destroyed is made again");
            Assert.AreEqual(robbed.number, BurdenIsOf(BurdenOf(robbed)));

            // Four more, which have no Burden: the objects that show them have no component left of who they showed
            yield return Members(200, found => members = found);
            yield return null;
            yield return null;
            foreach (var member in members)
            {
                var burden = BurdenOf(member);
                if (member.number >= 200) Assert.IsNull(burden, "a new member has none");
                else Assert.AreEqual(member.number, BurdenIsOf(burden));
            }

            // ...and given one, each has its own, whatever a script left in what its object had
            foreach (var member in members) if (member.number < 200 && member.number % 10 == 3) Mark(member);
            foreach (var number in new[] { 3, 13, 23, 33 }) crowd.Drop(number);
            gone += 4;
            yield return Members(196, found => members = found);
            yield return Members(200, found => members = found);
            crowd.Load();
            crowd.Weigh(1, 5f);
            yield return Until(() => Array.TrueForAll(members, m => BurdenOf(m) is { } its && BurdenWeighs(its) == 5f), 30, "every member's Burden to weigh 5");
            foreach (var member in members) Assert.AreEqual(member.number, BurdenIsOf(BurdenOf(member)));
        }

        // A component plain C# reads of an entity is that entity's in every frame: as the rows of others come and go
        // before it, in a frame whose packet is written again between two reads (the first read of another type), and
        // none for one that was never given it
        [UnityTest]
        public IEnumerator AComponentReadOfAnEntityIsItsOwnAsOthersComeAndGo()
        {
            Member[] members = null;
            yield return Members(200, found => members = found);
            crowd.Load();
            yield return Until(() => Array.TrueForAll(members, m => m.entity.HasComponent<Burden>()), 30, "every member's Burden to be there");
            int read = 0, without = 0;
            void Read(string when)
            {
                foreach (var member in members)
                {
                    if (member == null || !Shown(member.gameObject)) continue; // Let go, and no other member's yet
                    var view = member.GetComponent<PurrEntity>();
                    var has = view.TryGet<Burden>(out var burden);
                    Assert.AreEqual(member.number < 200, has, $"{when}: the member {member.number} has a Burden");
                    Assert.AreEqual(has, view.Has<Burden>());
                    Assert.AreEqual(has ? member.number : 0, burden.of, $"{when}: the member {member.number} read by its object");
                    Assert.AreEqual(burden.of, member.entity.GetComponent<Burden>().of, $"{when}: the member {member.number} read by its entity");
                    Assert.IsFalse(member.isOwner, "nobody owns a member");
                    if (has) read++;
                    else without++;
                }
            }
            Read("before any went");
            Assert.AreEqual(200, read);
            for (var i = 0; i < 20; i++)
            {
                crowd.Drop(i * 3);
                crowd.Fill(1);
                gone++;
                yield return null;
                Read($"as {i} went");
                yield return null;
                Read($"after {i} went");
            }
            yield return Until(() =>
            {
                members = SceneObjects.All<Member>();
                return members.Length == 200 && Array.TrueForAll(members, m => Shown(m.gameObject)) && Array.FindAll(members, m => m.number >= 200).Length == 20;
            }, 60, "the twenty that came shown, and the twenty that went gone");
            var serial = runner.PacketSerial;
            Read("before another type is read");
            Assert.AreEqual(serial, runner.PacketSerial, "reading what the packet has writes nothing again");
            Assert.IsFalse(members[7].GetComponent<PurrEntity>().TryGet<CrowdBullet>(out _));
            Assert.Greater(runner.PacketSerial, serial, "the packet was written again, with the type read for the first time");
            without = 0;
            Read("after another type was read");
            Assert.AreEqual(20, without, "the twenty that came have none");
        }

        // A section the packet says is the last frame's (PurrPacket.Stamp) is read as that, with nothing of it compared.
        // Every frame, whatever was said of it, each member's fields, place and Burden are the packet's own: while all
        // stand, as a few walk and as all do, as they stop, and as others come and go
        [UnityTest]
        public IEnumerator WhatThePacketSaysIsTheLastFramesIsShownAsItWas()
        {
            Member[] members = null;
            yield return Members(200, found => members = found);
            crowd.Load();
            yield return Until(() => Array.TrueForAll(members, m => m.entity.HasComponent<Burden>()), 30, "every member's Burden to be there");
            int TypeOf(string name)
            {
                var type = Array.FindIndex(runner.schema.types, t => t.name == name);
                Assert.GreaterOrEqual(type, 0, name);
                return type;
            }
            int fields = TypeOf("Identities.Member"), places = TypeOf("Transform"), burdens = TypeOf("Identities.Burden");
            (uint, uint, uint, uint) Stamps() => (runner.packet.EntitiesStamp, runner.packet.Stamp((uint)fields), runner.packet.Stamp((uint)places), runner.packet.Stamp((uint)burdens));
            // How many of the next `count` frames had the last one's stamp of the members' rows
            IEnumerator Watch(int count, string doing, Action<int> same = null)
            {
                var alike = 0;
                var last = Stamps().Item2;
                for (var i = 0; i < count; i++)
                {
                    yield return null;
                    AsThePacketHasThem(fields, places, burdens, doing);
                    var now = Stamps().Item2;
                    if (now != 0 && now == last) alike++;
                    last = now;
                }
                same?.Invoke(alike);
            }

            // What the members gained is written for a tick or two more: until five have said the same
            IEnumerator Settled(string doing)
            {
                var last = Stamps();
                var since = runner.packet.Tick;
                return Until(() =>
                {
                    var now = Stamps();
                    if (now != last) since = runner.packet.Tick;
                    last = now;
                    return runner.packet.Tick >= since + 5;
                }, 30, $"{doing}: five ticks said to be the same", () => $"tick {runner.packet.Tick}, the last other one {since}: {last}");
            }

            yield return Settled("standing");
            var stood = Stamps();
            Assert.IsTrue(stood.Item1 != 0 && stood.Item2 != 0 && stood.Item3 != 0 && stood.Item4 != 0, $"each has a stamp: {stood}");
            var finds = runner.Finds;
            yield return Watch(40, "standing", same => Assert.AreEqual(40, same, "standing: every frame's rows are said to be the last one's"));
            Assert.AreEqual(stood, Stamps(), "standing: the entities, their places and what they carry are said to be the same");
            Assert.AreEqual(finds, runner.Finds);

            crowd.WalkEvery(20, true);
            yield return Until(() => members[0].walking || Array.Exists(members, m => m.walking), 30, "a few to walk");
            Assert.AreNotEqual(stood.Item2, Stamps().Item2, "other values, another stamp");
            yield return Watch(120, "a few walking");
            // All of them for long enough that their class is left uncompared (PurrIdentities.Unchanged), and then none
            crowd.Walk(true);
            yield return Until(() => Array.TrueForAll(members, m => m.walking), 30, "all to walk");
            yield return Watch(120, "all walking");
            crowd.Walk(false);
            yield return Until(() => Array.TrueForAll(members, m => !m.walking), 30, "all to stand");
            yield return Watch(80, "stopped");
            yield return Settled("stopped");
            var stopped = Stamps();
            Assert.AreNotEqual(stood.Item3, stopped.Item3, "they are elsewhere than they stood");
            yield return Watch(20, "standing again", same => Assert.AreEqual(20, same, "standing again: every frame's rows are said to be the last one's"));

            crowd.WalkEvery(7, true);
            for (var i = 0; i < 20; i++)
            {
                crowd.Drop(i * 3 + 1);
                crowd.Fill(1);
                gone++;
                yield return Watch(3, $"as {i} went");
            }
            crowd.Walk(false);
            yield return Until(() =>
            {
                members = SceneObjects.All<Member>();
                return members.Length == 200 && Array.TrueForAll(members, m => Shown(m.gameObject) && !m.walking) && Array.FindAll(members, m => m.number >= 200).Length == 20;
            }, 60, "the twenty that came shown, and the twenty that went gone");
            yield return Watch(20, "settled");
            Assert.AreNotEqual(stood.Item1, Stamps().Item1, "other entities, another stamp");
        }

        // Each shown member against the packet's rows, found by going through them: its fields, its place, and the
        // Burden its entity has, read by plain code
        unsafe void AsThePacketHasThem(int fields, int places, int burdens, string when)
        {
            var packet = runner.packet;
            var byRow = new Dictionary<int, Member>();
            var n = packet.Rows((uint)fields, out var stride, out var entities, out var values);
            Assert.AreEqual(16, stride);
            for (var i = 0; i < n; i++)
            {
                var view = runner.ByRow[entities[i]];
                if (view == null) continue; // (Its GameObject is made in the frame after)
                var m = view.GetComponent<Member>();
                var p = values + 16 * i;
                byRow.Add((int)entities[i], m);
                Assert.AreEqual(*(int*)p, m.number, $"{when}: the member of the row {i}");
                Assert.AreEqual(p[4] != 0, m.walking, $"{when}: whether {m.number} walks");
                Assert.AreEqual(*(int*)(p + 8), m.steps, $"{when}: the steps of {m.number}");
            }
            Assert.Greater(byRow.Count, 100, when);
            n = packet.Rows((uint)places, out stride, out entities, out values);
            var at = Array.Find(runner.schema.types[places].fields, f => f.name == "localPosition").offset;
            var placed = 0;
            for (var i = 0; i < n; i++)
            {
                if (!byRow.TryGetValue((int)entities[i], out var m)) continue;
                placed++;
                Assert.IsTrue(*(Vector3*)(values + i * stride + at) == m.transform.localPosition, $"{when}: where {m.number} is");
            }
            Assert.AreEqual(byRow.Count, placed, when);
            var carried = new Dictionary<int, int>();
            n = packet.Rows((uint)burdens, out stride, out entities, out values);
            for (var i = 0; i < n; i++) carried.Add((int)entities[i], *(int*)(values + i * stride));
            foreach (var pair in byRow)
            {
                var has = pair.Value.GetComponent<PurrEntity>().TryGet<Burden>(out var burden);
                Assert.AreEqual(carried.TryGetValue(pair.Key, out var of), has, $"{when}: whether {pair.Value.number} has a Burden");
                Assert.AreEqual(of, burden.of, $"{when}: the Burden of {pair.Value.number}");
            }
        }

        // Text within a container is the packet's own number in it, which another text takes where it is written over the
        // last one: the row is then byte for byte what it was, and only the text the number names is another. Each is
        // written over by one as long, with nothing else changed, and plain C# has it
        [UnityTest]
        public IEnumerator TextWithinAContainerIsShownWhereNothingElseChanged()
        {
            var gathering = Object.FindAnyObjectByType<Gathering>();
            var before = new[] { "anna", "bert", "carl", "dora", "egon" };
            var after = new[] { "finn", "gina", "hugo", "iris", "jane" };
            string Of(int where) => where switch
            {
                0 => string.Join(",", gathering.seats.Keys),
                1 => gathering.tables.TryGetValue(1, out var table) ? table[table.Count - 1] : "",
                2 => string.Join(",", gathering.dishes),
                3 => string.Join(",", gathering.toasts),
                _ => gathering.entity.TryGetComponent<Menu>(out var menu) ? menu.courses[1][1] : "",
            };
            for (var where = 0; where < before.Length; where++) gathering.Write(where, before[where]);
            for (var where = 0; where < before.Length; where++)
            {
                var at = where;
                yield return Until(() => Of(at) == before[at], 10, $"{before[at]} to be written", () => Of(at));
            }
            for (var where = 0; where < before.Length; where++)
            {
                var at = where;
                // At rest until then, so the class is left alone each frame
                var tick = runner.packet.Tick;
                yield return Until(() => runner.packet.Tick >= tick + 5, 10, "five ticks in which nothing is written");
                var fills = PurrIdentities.Fills(typeof(Gathering));
                for (var i = 0; i < 5; i++) yield return null;
                Assert.AreEqual(fills, PurrIdentities.Fills(typeof(Gathering)), "a Gathering nothing changed in is left alone");
                var row = RowOf(at < 4 ? "Identities.Gathering" : "Identities.Menu");
                gathering.Write(at, after[at]);
                yield return Until(() => Of(at) == after[at], 10, $"{after[at]} written over {before[at]}", () => Of(at));
                CollectionAssert.AreEqual(row, RowOf(at < 4 ? "Identities.Gathering" : "Identities.Menu"), $"the row with {after[at]} is what it was with {before[at]}: only the text says it");
            }
            for (var where = 0; where < after.Length; where++) Assert.AreEqual(after[where], Of(where), "and the others stay");
        }

        // The one row the packet has of a component
        unsafe byte[] RowOf(string component)
        {
            var type = Array.FindIndex(runner.schema.types, t => t.name == component);
            Assert.GreaterOrEqual(type, 0, component);
            Assert.AreEqual(1, runner.packet.Rows((uint)type, out var stride, out _, out var values), component);
            var row = new byte[stride];
            for (var i = 0; i < row.Length; i++) row[i] = values[i];
            return row;
        }

        // Of many that each send themselves an event every tick, each hears its own, once and with its value, while
        // others of the crowd come and go and every row after them moves
        [UnityTest]
        public IEnumerator EachOfManyHearsItsOwnEvents()
        {
            var gathering = Object.FindAnyObjectByType<Gathering>();
            Assert.IsNotNull(gathering, "the Crowd scene has a Gathering");
            yield return Members(40, _ => { });
            gathering.Assemble(60);
            Caller[] callers = null;
            yield return Until(() =>
            {
                callers = SceneObjects.All<Caller>();
                return callers.Length == 60 && Array.TrueForAll(callers, c => Shown(c.gameObject));
            }, 30, "sixty callers shown");
            var heard = PurrViews.Heard;
            gathering.CallOut(true);
            yield return Until(() => Array.TrueForAll(callers, c => c.heard > 0), 30, "each to hear a call");
            for (var i = 0; i < 10; i++)
            {
                crowd.Drop(i); // Before the callers in the match, so their rows move
                crowd.Fill(1);
                gone++;
                yield return null;
                yield return null;
            }
            gathering.CallOut(false);
            yield return Until(() => Array.TrueForAll(callers, c => !c.calling), 30, "the callers to be told to stop");
            for (var i = 0; i < 5; i++) yield return null;
            var each = callers[0].heard;
            Assert.Greater(each, 0);
            foreach (var one in callers)
            {
                Assert.AreEqual(each, one.heard, $"the caller {one.number} heard as many as the first");
                Assert.AreEqual(one.number + 0.5f, one.loudest, $"the caller {one.number} heard its own");
            }
            Assert.AreEqual(heard + each * 60, PurrViews.Heard, "and nothing else was heard");
        }

        // A [View] that throws on some objects is said in the Console for each and runs on all the others that frame,
        // once: two in a row throw, and one more
        [UnityTest]
        public IEnumerator AViewThatThrowsOnSomeRunsOnTheOthers()
        {
            const int count = 40;
            Object.FindAnyObjectByType<Gathering>().Watch(count);
            Onlooker[] onlookers = null;
            yield return Until(() =>
            {
                onlookers = SceneObjects.All<Onlooker>();
                return onlookers.Length == count && Array.TrueForAll(onlookers, o => o.seen == 100);
            }, 30, "forty onlookers shown, each having looked");
            var view = PurrNet.Cheetah.IdentityWeave.Views.Find(v => v.Class == typeof(Onlooker));
            var look = view.Call;
            var looked = new List<Onlooker>();
            var throws = new List<Onlooker>();
            Onlooker[] order;
            view.Call = one =>
            {
                look(one);
                looked.Add((Onlooker)one);
                if (throws.Contains((Onlooker)one)) throw new InvalidOperationException($"the onlooker {((Onlooker)one).number} looked away");
            };
            try
            {
                yield return null;
                CollectionAssert.AreEquivalent(onlookers, looked, "each looked once in a frame");
                order = looked.ToArray();
                looked.Clear();
                throws.AddRange(new[] { order[5], order[6], order[count - 1] });
                foreach (var one in throws) LogAssert.Expect(LogType.Exception, $"InvalidOperationException: the onlooker {one.number} looked away");
                yield return null;
            }
            finally
            {
                view.Call = look;
            }
            CollectionAssert.AreEqual(order, looked, "each looked once in the frame three threw in, in the same order");
        }

        // What it costs to write 10,000 objects' components each frame (Show.Live), standing and walking
        [UnityTest]
        public IEnumerator WhatAFrameOfComponentsCosts()
        {
            var said = new List<string>();
            Member[] members = null;
            yield return Members(10000, found => members = found);
            yield return Load(members);
            yield return Measure(said, "10000 members with a component, standing");
            yield return Measure(said, "10000 members with a component, one in a hundred given another weight each tick", i => crowd.Weigh(100, i));
            yield return Measure(said, "10000 members with a component, each given another weight each tick", i => crowd.Weigh(1, i));
            crowd.Walk(true);
            yield return Until(() => members[0].steps > 5, 30, "the whole crowd walking");
            yield return Measure(said, "10000 members with a component, walking");
            Debug.Log($"[measured] {string.Join("\n", said)}");
        }

        // A frame whose entities are the last frame's looks up no entity's GameObject and asks Unity of none whether
        // it is on, standing or walking; one more entity is a frame that does, and then none again
        [UnityTest]
        public IEnumerator AFrameWithTheLastFramesEntitiesLooksNoneUp()
        {
            Member[] members = null;
            yield return Members(200, found => members = found);
            for (var i = 0; i < 5; i++) yield return null; // What the last ones' waking asked is looked at
            int finds = runner.Finds, looks = runner.ActiveLooks;
            for (var i = 0; i < 60; i++) yield return null;
            Assert.AreEqual(finds, runner.Finds, "standing: no entity's GameObject was looked up");
            Assert.AreEqual(looks, runner.ActiveLooks, "standing: no object was asked whether it is on");

            var watched = members[0];
            var stoodAt = watched.steps;
            crowd.Walk(true);
            yield return Until(() => watched.steps > stoodAt, 30, "the members to walk");
            var from = watched.transform.position;
            finds = runner.Finds;
            looks = runner.ActiveLooks;
            for (var i = 0; i < 60; i++) yield return null;
            Assert.AreNotEqual(from, watched.transform.position, "the members walked, each placed where the match has it");
            Assert.AreEqual(finds, runner.Finds, "walking: the entities are the same ones, and none was looked up");
            Assert.AreEqual(looks, runner.ActiveLooks, "walking: no object was asked whether it is on");
            crowd.Walk(false);

            var lookups = runner.Lookups;
            yield return Members(201, found => members = found);
            Assert.Greater(runner.Finds, finds, "another entity came: a frame with other entities than the last one's");
            Assert.LessOrEqual(runner.Lookups - lookups, (runner.Finds - finds) * 16, "and the 200 that were there are shown by the objects that showed them, with none looked up by its handle");
            for (var i = 0; i < 5; i++) yield return null;
            finds = runner.Finds;
            for (var i = 0; i < 30; i++) yield return null;
            Assert.AreEqual(finds, runner.Finds, "and none again once it is shown");
        }

        // Members come and go from among the others, while all walk: each object goes on showing the entity it
        // showed, where the match has it, whichever row of the packet that entity has now; the ones that went have no
        // object, the ones that came have one; and none of it looks the others up by their handles
        [UnityTest]
        public IEnumerator ObjectsKeepTheirEntitiesAsOthersComeAndGo()
        {
            Member[] members = null;
            yield return Members(300, found => members = found);
            for (var i = 0; i < 5; i++) yield return null;
            var was = new Dictionary<GameObject, (int number, PurrEntityId entity)>();
            foreach (var member in members) was[member.gameObject] = (member.number, member.GetComponent<PurrEntity>().entity.id);
            var going = FromTheMiddle(members, 40);
            // Some from the first rows too, and the very last made
            going[1] = 0;
            going[5] = 7;
            going[9] = 299;
            crowd.Walk(true);
            var told = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= told + 5, 30, "five ticks after the members were told to walk");
            var lookups = runner.Lookups;
            var finds = runner.Finds;
            var tick = runner.packet.Tick;
            for (var next = 0; next < going.Length;)
            {
                yield return null;
                if (runner.packet.Tick == tick) continue;
                tick = runner.packet.Tick;
                crowd.Drop(going[next]);
                gone++;
                // One comes for each that goes, and two for every fourth
                crowd.Fill(next % 4 == 0 ? 2 : 1);
                next++;
            }
            var count = 300 - going.Length + going.Length + going.Length / 4;
            yield return Until(() =>
            {
                members = SceneObjects.All<Member>();
                return members.Length == count && Array.TrueForAll(members, m => Shown(m.gameObject));
            }, 60, $"{count} members shown, {going.Length} of the first 300 gone");
            Assert.Greater(runner.Finds - finds, going.Length / 2, "frames with other entities than the last one's");
            Assert.LessOrEqual(runner.Lookups - lookups, (runner.Finds - finds) * 16, "a few objects looked up by their handles in each, of some 300");
            crowd.Walk(false);
            told = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the members were told to stand");
            for (var i = 0; i < 3; i++) yield return null;

            members = SceneObjects.All<Member>();
            Assert.AreEqual(count, members.Length);
            var numbers = new HashSet<int>();
            var kept = 0;
            foreach (var member in members)
            {
                var view = member.GetComponent<PurrEntity>();
                Assert.IsTrue(view.showing, $"{member.name} shows an entity");
                Assert.IsTrue(numbers.Add(member.number), $"member {member.number} is shown once");
                Assert.IsFalse(Array.IndexOf(going, member.number) >= 0, $"member {member.number} went, and no object shows it");
                Assert.AreSame(member.gameObject, runner.GameObjectOf(view.entity.id), "the object made for an entity is the one that shows it");
                if (was.TryGetValue(member.gameObject, out var had) && had.entity == view.entity.id)
                {
                    kept++;
                    Assert.AreEqual(had.number, member.number, "an object that stayed shows the member it showed");
                }
                // Where the match has it: its place in the crowd by its number, and as far on as it walked
                var at = member.transform.position;
                Assert.AreEqual(member.number % 100 * 2, at.x, 1e-3f, $"member {member.number}");
                Assert.AreEqual(0, at.y, 1e-3f, $"member {member.number}");
                Assert.AreEqual(20 + member.number / 100 * 2 + member.steps * 0.01f, at.z, 2e-2f, $"member {member.number}, {member.steps} steps on");
            }
            Assert.AreEqual(300 - going.Length, kept, "each of the first 300 that stayed is shown by the object that showed it");
            for (var number = 300; number < 300 + going.Length + going.Length / 4; number++) Assert.IsTrue(numbers.Contains(number), $"member {number} came and is shown");
        }

        // An object the simulation didn't move since the last frame is asked nothing and written nothing: Unity's
        // Transform is what the runner last wrote. So one that plain code moves meanwhile stays there
        // (the simulation's place is only written for the view's side, and a view that moves a simulated
        // object is refused), until the simulation next moves it, which writes its place whole.
        [UnityTest]
        public IEnumerator AnObjectTheSimulationDidntMoveIsAskedNothing()
        {
            Member[] members = null;
            yield return Members(200, found => members = found);
            for (var i = 0; i < 5; i++) yield return null;
            var placings = runner.Placings;
            for (var i = 0; i < 60; i++) yield return null;
            Assert.AreEqual(placings, runner.Placings, "standing: Unity was asked of no object's place, and none was written");

            var watched = members[3];
            var stood = watched.transform.localPosition;
            var hand = stood + new Vector3(5, 7, 0);
            watched.transform.localPosition = hand;
            for (var i = 0; i < 30; i++) yield return null;
            Assert.AreEqual(hand, watched.transform.localPosition, "moved by plain code while it stands, it stays: nothing looks");
            Assert.AreEqual(placings, runner.Placings);

            var stoodAt = watched.steps;
            crowd.Walk(true);
            yield return Until(() => watched.steps > stoodAt, 30, "the members to walk");
            placings = runner.Placings;
            for (var i = 0; i < 30; i++) yield return null;
            Assert.GreaterOrEqual(runner.Placings - placings, 200, "walking: each member is written where the match has it");
            var now = watched.transform.localPosition;
            Assert.AreEqual(stood.x, now.x, 1e-4f, "the simulation moved it, so it is where the match has it, whole");
            Assert.AreEqual(stood.y, now.y, 1e-4f);
            Assert.Greater(now.z, stood.z, "and walked on from where the match had it");
            crowd.Walk(false);

            // Another member is one object asked where it is, once, and none again
            var told = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the members were told to stand");
            yield return Members(201, found => members = found);
            for (var i = 0; i < 5; i++) yield return null;
            placings = runner.Placings;
            for (var i = 0; i < 30; i++) yield return null;
            Assert.AreEqual(placings, runner.Placings, "standing again, with one more: none asked");
        }

        // One member walks among those that stand: it is the only object written, once a frame at most, and the one
        // beside it, which plain code moved, is left where that put it
        [UnityTest]
        public IEnumerator OnlyWhatTheSimulationMovedIsWritten()
        {
            Member[] members = null;
            yield return Members(200, found => members = found);
            for (var i = 0; i < 5; i++) yield return null;
            var walker = Array.Find(members, m => m.number == 0);
            var beside = Array.Find(members, m => m.number == 1);
            var hand = beside.transform.localPosition + new Vector3(0, 3, 0);
            beside.transform.localPosition = hand;

            var stoodAt = walker.steps;
            var from = walker.transform.localPosition;
            crowd.WalkEvery(200, true);
            yield return Until(() => walker.steps > stoodAt, 30, "the one member to walk");
            var placings = runner.Placings;
            for (var i = 0; i < 30; i++) yield return null;
            var written = runner.Placings - placings;
            Assert.Greater(written, 0, "the member that walks is written where the match has it");
            Assert.LessOrEqual(written, 30, "and it alone, once a frame at most: the 199 that stand are asked nothing");
            Assert.Greater(walker.transform.localPosition.z, from.z, "it walked");
            Assert.AreEqual(hand, beside.transform.localPosition, "the one beside it stands, and is where plain code put it");
            Assert.AreEqual(0, beside.steps);
            crowd.WalkEvery(200, false);
        }

        // A class's fields are stored for the instances whose values changed, and for no other: one member that
        // walks among those that stand, one that comes and one that goes are each a frame that stores a few, where
        // the whole class was gone through; and every member's fields are the match's all the while
        [UnityTest]
        public IEnumerator OnlyTheMembersWhoseValuesChangedAreStored()
        {
            Member[] members = null;
            yield return Members(200, found => members = found);
            for (var i = 0; i < 2 * PurrIdentities.Resting; i++) yield return null; // A class left uncompared is compared again
            var stored = PurrIdentities.Stored;
            for (var i = 0; i < 30; i++) yield return null;
            Assert.AreEqual(stored, PurrIdentities.Stored, "standing: no instance's fields are stored");

            var walker = Array.Find(members, m => m.number == 0);
            var stoodAt = walker.steps;
            crowd.WalkEvery(200, true);
            yield return Until(() => walker.steps > stoodAt, 30, "the one member to walk");
            stored = PurrIdentities.Stored;
            var fills = PurrIdentities.Fills(typeof(Member));
            var steps = walker.steps;
            // A batch editor runs many frames a tick: five ticks on, however many frames those are
            var frame = Time.frameCount;
            var told = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= told + 5, 30, "five ticks of the one member walking");
            yield return null;
            Assert.GreaterOrEqual(walker.steps, steps + 4, "the member that walks has its steps as the match counts them");
            Assert.Greater(PurrIdentities.Fills(typeof(Member)), fills, "its class was gone through for it");
            Assert.LessOrEqual(PurrIdentities.Stored - stored, Math.Min(Time.frameCount - frame, 100), "it alone is stored, once a frame at most: the 199 that stand are not");

            // One comes: it is stored, with its number, among the 200 that aren't
            stored = PurrIdentities.Stored;
            frame = Time.frameCount;
            yield return Members(201, found => members = found);
            for (var i = 0; i < 5; i++) yield return null;
            Assert.IsNotNull(Array.Find(members, m => m.number == 200), "the member that came is shown with its number");
            Assert.LessOrEqual(PurrIdentities.Stored - stored, (Time.frameCount - frame) * 2 + 8, "the one that came and the one that walks are stored, and no other");

            // One goes from among them: the others' fields are as they were, with none stored for it
            stored = PurrIdentities.Stored;
            frame = Time.frameCount;
            crowd.Drop(100);
            gone++;
            yield return Until(() =>
            {
                members = SceneObjects.All<Member>();
                return members.Length == 200 && Array.TrueForAll(members, m => Shown(m.gameObject));
            }, 60, "200 members shown, the member 100 gone");
            for (var i = 0; i < 5; i++) yield return null;
            Assert.LessOrEqual(PurrIdentities.Stored - stored, (Time.frameCount - frame) * 2 + 8, "the one that walks is stored, and no other");
            crowd.WalkEvery(200, false);
            told = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the member was told to stand");
            for (var i = 0; i < 3; i++) yield return null;
            var numbers = new HashSet<int>();
            foreach (var member in SceneObjects.All<Member>())
            {
                Assert.IsTrue(numbers.Add(member.number), $"member {member.number} is shown once");
                Assert.AreNotEqual(100, member.number, "the member that went is shown by no object");
                if (member.number != 0) Assert.AreEqual(0, member.steps, $"member {member.number} stood");
                Assert.AreEqual(100f, member.health, $"member {member.number}");
                // Its steps are the match's: where the match has it is as far on as it walked
                Assert.AreEqual(20 + member.number / 100 * 2 + member.steps * 0.01f, member.transform.position.z, 2e-2f, $"member {member.number}, {member.steps} steps on");
            }
            Assert.AreEqual(200, numbers.Count);
            Assert.Greater(walker.steps, steps, "and the walker walked on meanwhile");
        }

        // Thousands that walk are written by a job of Unity's, on its worker threads, once a few frames were placed
        // without going through every object: each is where the match has it all the while, as one comes and one goes
        // among them (the job's array is kept in step, not made again, and the one that came is put in it once it
        // walks), and once they stand
        [UnityTest]
        public IEnumerator ACrowdThatWalksIsWrittenByAJob()
        {
            if (Unity.Jobs.LowLevel.Unsafe.JobsUtility.JobWorkerCount < 1) Assert.Ignore("no worker threads here: the main thread writes every object");
            Member[] members = null;
            yield return Members(3000, found => members = found);
            for (var i = 0; i < 5; i++) yield return null;
            Assert.AreEqual(0, runner.JobHolds, "standing: nothing is kept for a job");
            runner.CheckKeptRows = true;
            var jobs = runner.JobFrames;
            crowd.Walk(true);
            yield return Until(() => runner.JobFrames >= jobs + 5 && runner.JobHolds > 0, 60, "a job to write the walking crowd in five frames");
            Assert.GreaterOrEqual(runner.JobHolds, 2900, "the job's array holds the members");
            yield return Until(() => runner.CheckedKeptFrames >= 3 && runner.JobHolds > 0, 30, "three complete pose jobs matching the packet");
            runner.CheckKeptRows = false;
            TheMembersAreWhereTheMatchHasThem(3000, 2e-2f);
            // The array is made again only after it was let go as no faster than the main thread, which a machine
            // whose worker threads are busy with other programs can make it, in the frame since the last wait too
            var builds = runner.JobBuilds - runner.JobSlow + (runner.JobHolds > 0 ? 0 : 1);
            var holds = runner.JobHolds;

            // One comes and one goes while they walk; the one that came stands (as the prefab has it) until told to
            // walk, and is put in the array once it moves
            yield return Members(3001, found => members = found);
            TheMembersAreWhereTheMatchHasThem(3001, 2e-2f);
            crowd.Walk(true);
            jobs = runner.JobFrames;
            yield return Until(() => runner.JobFrames >= jobs + 5 && runner.JobHolds > holds, 60, "the one that came put in the job's array as it walks", () => JobState(runner, jobs, holds));
            Assert.AreEqual(builds, runner.JobBuilds - runner.JobSlow, "the job's array was kept in step with the one that came, not made again");
            TheMembersAreWhereTheMatchHasThem(3001, 2e-2f);
            runner.CheckShiftedRows = true;
            // One goes in a frame the array holds the crowd. Where it was let go as no faster just before that frame
            // there is nothing to keep in step, and another one goes
            var count = 3001;
            for (var number = 1500; runner.CheckedShifts == 0; number++)
            {
                yield return Until(() => runner.JobHolds > 0, 60, "a job to write the crowd before one goes", () => JobState(runner, jobs, holds));
                var slow = runner.JobSlow;
                crowd.Drop(number);
                gone++;
                count--;
                yield return Until(() =>
                {
                    members = SceneObjects.All<Member>();
                    return members.Length == count && Array.TrueForAll(members, m => Shown(m.gameObject));
                }, 60, $"{count} members shown, the member {number} gone");
                Assert.IsTrue(runner.CheckedShifts > 0 || runner.JobSlow > slow, "shifted rows checked against their owners");
                Assert.Less(number, 1510, "the job's array was let go each time one went: " + JobState(runner, jobs, holds));
            }
            runner.CheckShiftedRows = false;
            jobs = runner.JobFrames;
            yield return Until(() => runner.JobFrames >= jobs + 5 && runner.JobHolds > 0, 60, "a job to write the crowd on, one gone");
            Assert.AreEqual(builds, runner.JobBuilds - runner.JobSlow, "the job's array was kept in step with the one that went, not made again");
            Assert.LessOrEqual(runner.JobHolds, count, "the one that went is out of the job's array");
            TheMembersAreWhereTheMatchHasThem(count, 2e-2f);

            // Standing: the last step of each was written, by the job or by the main thread
            crowd.Walk(false);
            var told = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the members were told to stand");
            for (var i = 0; i < 3; i++) yield return null;
            TheMembersAreWhereTheMatchHasThem(count, 5e-3f);
            var stood = runner.JobFrames;
            for (var i = 0; i < 30; i++) yield return null;
            Assert.AreEqual(stood, runner.JobFrames, "standing: no job is scheduled");

            // Hand the job's last rows back to the views. Moving a few on the main thread
            // leaves the rest untouched, so their saved poses must come from the job.
            PurrRunner.PlacesByJob = false;
            try
            {
                crowd.WalkEvery(100, true);
                yield return Until(() => runner.JobHolds == 0 && Array.Exists(members, m => m.walking),
                    60, "the main thread to take over placement");
                foreach (var member in members)
                {
                    if (member.walking) continue;
                    var view = member.GetComponent<PurrEntity>();
                    Assert.AreEqual(-1, view.JobAt);
                    Assert.AreEqual(member.transform.localPosition, view.PlacedPosition);
                    Assert.AreEqual(member.transform.localRotation, view.PlacedTurn);
                    Assert.AreEqual(member.transform.localScale, view.PlacedSize);
                }
            }
            finally
            {
                PurrRunner.PlacesByJob = true;
            }
        }

        // Each member's object where the match has the member: its place in the crowd by its number, and as far on as
        // it walked (a step is 0.01, so `within` under that holds every step)
        static void TheMembersAreWhereTheMatchHasThem(int count, float within)
        {
            var members = SceneObjects.All<Member>();
            Assert.AreEqual(count, members.Length);
            foreach (var member in members)
            {
                var at = member.transform.position;
                Assert.AreEqual(member.number % 100 * 2, at.x, 1e-3f, $"member {member.number}");
                Assert.AreEqual(0, at.y, 1e-3f, $"member {member.number}");
                Assert.AreEqual(20 + member.number / 100 * 2 + member.steps * 0.01f, at.z, within, $"member {member.number}, {member.steps} steps on");
            }
        }

        // A script destroys the GameObject that shows an entity: the entity is the match's, and is shown by another
        [UnityTest]
        public IEnumerator AShownObjectAScriptDestroysIsMadeAgain()
        {
            Member[] members = null;
            yield return Members(50, found => members = found);
            for (var i = 0; i < 5; i++) yield return null;
            var lost = members[7];
            var number = lost.number;
            var entity = lost.GetComponent<PurrEntity>().entity.id;
            var was = lost.gameObject;
            Object.Destroy(was);
            Member again = null;
            yield return Until(() =>
            {
                foreach (var member in SceneObjects.All<Member>())
                {
                    if (member != null && member.gameObject != was && member.number == number && Shown(member.gameObject)) again = member;
                }
                return again != null;
            }, 30, "the member's entity to be shown by another GameObject");
            Assert.AreEqual(entity, again.GetComponent<PurrEntity>().entity.id, "the same entity");
            Assert.AreEqual(50, SceneObjects.All<Member>().Length, "and the others as they were");
        }

        // A direct job on the same objects, with no row lookup, change detection or scale handling.
        // Alternate two poses and restore every object before Unity processes another frame.
        struct DirectJob : IJobParallelForTransform
        {
            [ReadOnly] public NativeArray<Vector3> positions;
            [ReadOnly] public NativeArray<Quaternion> turns;
            public float offset;

            public void Execute(int index, TransformAccess transform)
            {
                var point = positions[index];
                point.z += offset;
                transform.SetLocalPositionAndRotation(point, turns[index]);
            }
        }

        static void DirectPlacement(Member[] members, List<string> said)
        {
            var objects = Array.ConvertAll(members, member => member.transform);
            var positions = new NativeArray<Vector3>(objects.Length, Allocator.TempJob);
            var turns = new NativeArray<Quaternion>(objects.Length, Allocator.TempJob);
            var access = new TransformAccessArray(objects);
            try
            {
                for (var i = 0; i < objects.Length; i++)
                {
                    positions[i] = objects[i].localPosition;
                    turns[i] = objects[i].localRotation;
                }
                var times = new List<double>(Frames);
                for (var i = -10; i < Frames; i++)
                {
                    var job = new DirectJob { positions = positions, turns = turns, offset = (i & 1) == 0 ? 0.01f : 0f };
                    var start = System.Diagnostics.Stopwatch.GetTimestamp();
                    job.Schedule(access).Complete();
                    var elapsed = System.Diagnostics.Stopwatch.GetTimestamp() - start;
                    if (i >= 0) times.Add(elapsed * 1e6 / System.Diagnostics.Stopwatch.Frequency);
                }
                said.Add($"{objects.Length} direct position and rotation writes by job {Median(times):F0}, p95/p99 {Tails(times)}");
            }
            finally
            {
                access.Dispose();
                turns.Dispose();
                positions.Dispose();
            }
        }

        [UnityTest]
        public IEnumerator AnimatorOwnershipInvalidatesTheJobPrefix()
        {
            if (Unity.Jobs.LowLevel.Unsafe.JobsUtility.JobWorkerCount < 1) Assert.Ignore("no worker threads here");
            Member[] members = null;
            yield return Members(3000, found => members = found);
            crowd.Walk(true);
            yield return Until(() => runner.JobHolds >= 2900, 60, "the walking crowd in the job");
            var view = Array.Find(members, m => m.number == 1).GetComponent<PurrEntity>();
            Assert.GreaterOrEqual(view.JobAt, 0);
            var row = view.Row;
            view.Posed = true;
            try
            {
                yield return Members(3001, _ => { });
                Assert.AreEqual(row, view.Row);
                Assert.AreEqual(-1, view.JobAt);
                // A slow machine may let the job go as no faster, and take it up again
                yield return Until(() => runner.JobHolds > 2800, 60, "the rest of the crowd in the job");
                Assert.AreEqual(-1, view.JobAt);
            }
            finally
            {
                view.Posed = false;
            }
        }

        [UnityTest]
        public IEnumerator ScatteredSlotsRebuildWithoutLosingFields()
        {
            const int count = 4096;
            yield return Members(count, _ => { });
            crowd.Walk(true);
            var before = PurrIdentities.MatchFallbacks;
            var matches = PurrIdentities.MatchedFills;
            for (var i = 0; i < 48; i++)
            {
                crowd.Drop(1000 + (i * 37) % 479);
                var left = count - i - 1;
                yield return Until(() => SceneObjects.All<Member>().Length == left, 30, "the scattered member gone");
            }
            Assert.Greater(PurrIdentities.MatchFallbacks, before, $"matched {PurrIdentities.MatchedFills - matches} fills");
            DirectFields(SceneObjects.All<Member>(), null);
        }

        [UnityTest]
        public IEnumerator WhatMembershipChangesCost()
        {
            Member[] members = null;
            yield return Members(10000, found => members = found);
            var said = new List<string>();
            yield return MeasureComing(said, "standing arrivals");
            crowd.Walk(true);
            var tick = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= tick + 10, 30, "the members walking");
            var matches = PurrIdentities.MatchedFills;
            yield return MeasureComing(said, "walking arrivals");
            said.Add($"matched fills {PurrIdentities.MatchedFills - matches}");
            Assert.Greater(PurrIdentities.MatchedFills, matches);
            DirectFields(SceneObjects.All<Member>(), null);
            PurrIdentities.MatchSlots = false;
            try
            {
                yield return MeasureComing(said, "walking arrivals rebuilding slots");
            }
            finally
            {
                PurrIdentities.MatchSlots = true;
            }
            runner.ReuseJobPrefix = false;
            try
            {
                yield return MeasureComing(said, "walking arrivals checking every job member");
            }
            finally
            {
                runner.ReuseJobPrefix = true;
            }
            // Departures would supply pooled objects to only the first arrival measure.
            var going = FromTheMiddle(members, 24 * Came);
            matches = PurrIdentities.MatchedFills;
            try
            {
                yield return MeasureComing(said, "walking departures", new ArraySegment<int>(going, 0, 8 * Came).ToArray(), compareShifts: true);
            }
            finally
            {
                runner.ReuseShiftedRows = true;
            }
            said.Add($"matched fills {PurrIdentities.MatchedFills - matches}");
            Assert.Greater(PurrIdentities.MatchedFills, matches);
            var survivors = SceneObjects.All<Member>();
            DirectFields(survivors, null);
            TheMembersAreWhereTheMatchHasThem(survivors.Length, 2e-2f);
            PurrIdentities.MatchSlots = false;
            try
            {
                yield return MeasureComing(said, "walking departures rebuilding slots", new ArraySegment<int>(going, 8 * Came, 8 * Came).ToArray());
            }
            finally
            {
                PurrIdentities.MatchSlots = true;
            }
            crowd.Walk(false);
            tick = runner.packet.Tick;
            yield return Until(() => runner.packet.Tick >= tick + 10, 30, "the members standing");
            yield return MeasureComing(said, "standing departures", new ArraySegment<int>(going, 16 * Came, 8 * Came).ToArray());
            Debug.Log("[measured] membership: " + string.Join("; ", said));
        }

        [UnityTest]
        public IEnumerator WhatDenseMemberUpdatesCost()
        {
            Member[] members = null;
            yield return Members(10000, found => members = found);
            crowd.Walk(true);
            yield return Until(() => members[0].steps > 5, 30, "the whole crowd walking");
            var said = new List<string>();
            var reused = PurrIdentities.ReusedFills;
            yield return Measure(said, "dense members");
            Assert.Greater(PurrIdentities.ReusedFills, reused);
            DirectFields(members, said);
            PurrIdentities.ReuseRows = false;
            try
            {
                yield return Measure(said, "dense members rebuilding slots");
            }
            finally
            {
                PurrIdentities.ReuseRows = true;
            }
            crowd.Drop(100);
            yield return Until(() => SceneObjects.All<Member>().Length == 9999, 60, "member 100 removed");
            reused = PurrIdentities.ReusedFills;
            yield return Until(() => PurrIdentities.ReusedFills > reused, 60, "reuse after the removal");
            members = SceneObjects.All<Member>();
            Assert.IsFalse(Array.Exists(members, m => m.number == 100));
            DirectFields(members, said);
            Debug.Log("[measured] dense updates: " + string.Join("; ", said));
        }

        // Lower bound with the packet order and Member layout already known.
        unsafe void DirectFields(Member[] members, List<string> said)
        {
            var schema = Array.FindIndex(runner.schema.types, t => t.name == "Identities.Member");
            Assert.GreaterOrEqual(schema, 0);
            var n = runner.packet.Rows((uint)schema, out var stride, out var entities, out var values);
            Assert.AreEqual(members.Length, n);
            Assert.AreEqual(16, stride);
            var byRow = new Dictionary<int, Member>();
            foreach (var m in members) byRow.Add(m.GetComponent<PurrEntity>().Row, m);
            var ordered = new Member[n];
            for (var i = 0; i < n; i++)
            {
                var p = values + 16 * i;
                var m = ordered[i] = byRow[(int)entities[i]];
                Assert.AreEqual(*(int*)p, m.number);
                Assert.AreEqual(p[4] != 0, m.walking);
                Assert.AreEqual(*(int*)(p + 8), m.steps);
                Assert.AreEqual(*(float*)(p + 12), m.health);
            }
            if (said == null) return;
            var samples = new List<double>(Frames);
            for (var frame = -10; frame < Frames; frame++)
            {
                var start = System.Diagnostics.Stopwatch.GetTimestamp();
                for (var i = 0; i < n; i++)
                {
                    var m = ordered[i];
                    var p = values + 16 * i;
                    m.number = *(int*)p;
                    m.walking = p[4] != 0;
                    m.steps = *(int*)(p + 8);
                    m.health = *(float*)(p + 12);
                }
                var elapsed = System.Diagnostics.Stopwatch.GetTimestamp() - start;
                if (frame >= 0) samples.Add(elapsed * 1e6 / System.Diagnostics.Stopwatch.Frequency);
            }
            said.Add($"{n} direct fields {Median(samples):F0} us");
        }

        // A section can switch between entirely data-only and partly shown. Its size alone cannot
        // detect a component moving between objects or tell whether its fields still need writing.
        [UnityTest]
        public IEnumerator MixedBulletRowsFollowTheirViews()
        {
            Member[] members = null;
            yield return Members(2, found => members = found);
            var zero = Array.Find(members, m => m.number == 0);
            var one = Array.Find(members, m => m.number == 1);
            crowd.Fire(512);
            yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == 512, 30, "data-only rows");
            yield return null;
            yield return null;
            Assert.IsNull(ShownBullet(zero));
            Assert.IsNull(ShownBullet(one));
            crowd.HandoffBullet(0, -1);
            yield return Until(() => ShownBullet(zero) != null, 30, "first bullet on a member");
            Assert.AreEqual(987, PositionOf(zero).x);
            var z = PositionOf(zero).z;
            yield return Until(() => PositionOf(zero).z > z, 30, "continued field updates");
            Assert.AreEqual(513, PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count);
            crowd.HandoffBullet(1, 0);
            yield return Until(() => ShownBullet(one) != null && ShownBullet(zero) == null, 30, "same count on a new member");
            Assert.AreEqual(513, PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count);
            Assert.AreEqual(1, PositionOf(one).y);
            crowd.HandoffBullet(-1, 1);
            yield return Until(() => ShownBullet(one) == null, 30, "last shown component removed");
            Assert.AreEqual(512, PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count);
            yield return null;
            yield return null;
            crowd.HandoffBullet(0, -1);
            yield return Until(() => ShownBullet(zero) != null, 30, "one shown component comes back");
            Assert.AreEqual(987, PositionOf(zero).x);
        }

        static PurrComponent ShownBullet(UnityEngine.Component member) =>
            Array.Find(member.GetComponents<PurrComponent>(), c => c != null && c.PurrName == "Identities.CrowdBullet");

        static Vector3 PositionOf(Member member)
        {
            var c = ShownBullet(member);
            return (Vector3)c.GetType().GetField("position").GetValue(c);
        }

        // The CPU part of drawing data-only bullets. Hold one real interpolated packet fixed so neither
        // simulation nor packet construction is timed. No graphics device is needed for this comparison.
        [UnityTest]
        public IEnumerator FindAllForInstancedDrawing()
        {
            const int count = 10000;
            crowd.Fire(count);
            yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == count, 30, "the bullets to arrive");
            yield return null;
            yield return null;
            Assert.AreEqual(0, runner.WaitingSourceCount, "scene root container is not a waiting source");
            var retries = runner.UnshownDataRetries;
            var liveSkips = runner.LiveUnshownSkips;
            var liveVisits = runner.LiveRowVisits;
            var said = new List<string>();
            yield return Measure(said, $"{count} bullets without GameObjects");
            Assert.AreEqual(retries, runner.UnshownDataRetries, "unchanged frames do not retry data-only rows");
            Assert.GreaterOrEqual(runner.LiveUnshownSkips - liveSkips, Frames, "LiveOf skips all-unshown component sections on unchanged frames");
            Assert.Less(runner.LiveRowVisits - liveVisits, count, "LiveOf does not rescan 10,000 unshown rows every frame");
            Debug.Log($"[measured] {said[0]}");
            MeasureDrawing(count);
            int before = runner.Lookups;
            crowd.Fire(1);
            yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == count + 1, 30, "one more bullet");
            Assert.Less(runner.Lookups - before, 16, "adding one bullet should not retry the other ten thousand");
        }

        [UnityTest]
        public IEnumerator BulkRowsAndARuleAddedInPlay()
        {
            var empty = PurrNet.Cheetah.Match.FindAll<CrowdBullet>();
            empty.Read(rows => Assert.IsTrue(rows.IsEmpty));
            crowd.Fire(3);
            yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == 3, 30, "three bullets");
            yield return null;
            yield return null;
            var found = PurrNet.Cheetah.Match.FindAll<CrowdBullet>();
            var first = found.Entity(0);
            Assert.IsNull(runner.ViewFor(first.birth, first.lineage));
            var copy = new CrowdBullet[4];
            Assert.AreEqual(3, found.CopyTo(copy));
            var small = new Vector3[2];
            Assert.Throws<ArgumentException>(() => found.CopyTo(small, b => b.velocity));
            Assert.AreEqual(Vector3.zero, small[0]);
            var mapped = new Vector3[4];
            using (var native = new NativeArray<Vector3>(3, Allocator.Temp))
            {
                Assert.AreEqual(3, found.CopyTo(native.AsSpan(), b => b.position));
                Assert.AreEqual(copy[1].position, native[1]);
            }
            Assert.AreEqual(3, found.CopyTo(mapped.AsSpan(1), b => b.position + b.velocity));
            found.Read(rows =>
            {
                Assert.AreEqual(3, rows.Length);
                found.Read(nested => Assert.AreEqual(copy[2], nested[2]));
                for (int i = 0; i < rows.Length; i++)
                {
                    Assert.AreEqual(copy[i], rows[i]);
                    Assert.AreEqual(found[i].position + found[i].velocity, mapped[i + 1]);
                }
            });
            Assert.Throws<Exception>(() => found.Read(_ => throw new Exception("stop reading")));
            Assert.AreEqual(0, runner.Reading);
            var shape = new GameObject("bullet view");
            var rule = new PurrViewRule { match = "Identities.Unrelated", prefab = shape };
            runner.views.Add(rule);
            try
            {
                yield return null;
                yield return null;
                Assert.IsNull(runner.ViewFor(first.birth, first.lineage));
                rule.match = "Identities.CrowdBullet";
                yield return Until(() => runner.ViewFor(first.birth, first.lineage) != null, 10, "new view rule");
                var bulletView = runner.ViewFor(first.birth, first.lineage);
                var liveBullet = ShownBullet(bulletView);
                Assert.IsNotNull(liveBullet, "LiveOf attaches the generated component once a data-only entity gains a view");
                Assert.Throws<InvalidOperationException>(() => found.Read(_ => { }));
                Assert.Throws<InvalidOperationException>(() => found.CopyTo(copy));
            }
            finally
            {
                runner.views.Remove(rule);
                Object.Destroy(shape);
            }
        }

        // What shows a data-only entity is the first rule it matches now, whatever it matched as it came: once it has
        // another rule's component, once it has it no more, and once no rule is left for it. In a frame where nothing else
        // came or went, and in one where bullets came and a lamp went, whose rows move the others'
        [UnityTest]
        public IEnumerator AnEntityIsShownByTheRuleItMatchesNow()
        {
            GameObject lit = new GameObject("lit"), dark = new GameObject("dark");
            var rules = new[] { new PurrViewRule { match = "Identities.Lit", prefab = lit }, new PurrViewRule { match = "Identities.Lamp", prefab = dark } };
            runner.views.AddRange(rules);
            try
            {
                const int lamps = 6;
                crowd.Hang(lamps);
                yield return Until(() => PurrNet.Cheetah.Match.FindAll<Hung>().Count == lamps, 30, "the lamps");
                yield return null;
                yield return null;
                var had = Lamps();
                foreach (var pair in had) Assert.AreEqual("dark(Clone)", pair.Value.name, $"lamp {pair.Key} as it was hung");

                IEnumerator Lights(int nth, bool on, int fired, int dropped, Func<int, bool> burns, string when)
                {
                    var bullets = PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count + fired;
                    crowd.Light(nth, on, fired, dropped);
                    var left = had.Count - (had.ContainsKey(dropped) ? 1 : 0);
                    yield return Until(() => PurrNet.Cheetah.Match.FindAll<Lit>().Count == Enumerable.Range(0, lamps).Count(n => had.ContainsKey(n) && n != dropped && burns(n))
                        && PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == bullets && PurrNet.Cheetah.Match.FindAll<Hung>().Count == left, 30, when);
                    yield return null;
                    var has = Lamps();
                    Assert.AreEqual(left, has.Count, when);
                    foreach (var pair in has)
                    {
                        Assert.AreEqual(burns(pair.Key) ? "lit(Clone)" : "dark(Clone)", pair.Value.name, $"lamp {pair.Key}, {when}");
                        if (had[pair.Key].name == pair.Value.name) Assert.AreSame(had[pair.Key], pair.Value, $"lamp {pair.Key} keeps its object, {when}");
                    }
                    had = has;
                }

                yield return Lights(2, true, 0, -1, n => n % 2 == 0, "every other one lit");
                yield return Lights(2, false, 0, -1, n => false, "all put out");
                yield return Lights(3, true, 5, 1, n => n % 3 == 0, "every third lit as bullets came and lamp 1 went");
                yield return Lights(3, false, 5, 0, n => false, "all put out as bullets came and lamp 0 went");
                yield return Lights(1, true, 0, -1, n => true, "all lit");

                // With no rule for the unlit ones, one put out has no object
                runner.views.Remove(rules[1]);
                crowd.Light(2, false, 0, -1);
                yield return Until(() => PurrNet.Cheetah.Match.FindAll<Lit>().Count == 2, 30, "the even ones put out");
                yield return null;
                CollectionAssert.AreEquivalent(new[] { 3, 5 }, Lamps().Keys, "the ones still lit");
                yield return null;
                Assert.AreEqual(2, Object.FindObjectsByType<PurrEntity>(FindObjectsSortMode.None).Count(e => e.name.StartsWith("lit") || e.name.StartsWith("dark")), "nothing is left of the others");

                // A rule taken away as the match plays takes its objects, and another prefab in one replaces them
                rules[0].prefab = dark;
                yield return null;
                yield return null;
                foreach (var pair in Lamps()) Assert.AreEqual("dark(Clone)", pair.Value.name, $"lamp {pair.Key}, the rule with another prefab");
                runner.views.Clear();
                yield return null;
                yield return null;
                Assert.AreEqual(0, Lamps().Count, "no rule, no object");
            }
            finally
            {
                runner.views.Clear();
                Object.Destroy(lit);
                Object.Destroy(dark);
            }
        }

        // Each lamp's object that shows it, by its number
        Dictionary<int, GameObject> Lamps()
        {
            var shown = new Dictionary<int, GameObject>();
            var all = PurrNet.Cheetah.Match.FindAll<Hung>();
            for (var i = 0; i < all.Count; i++)
            {
                var entity = all.Entity(i);
                var view = runner.ViewFor(entity.birth, entity.lineage);
                if (view != null) shown[all[i].number] = view.gameObject;
            }
            return shown;
        }

        // A scene root (scene == true, node 0, empty path) is never a GameObject, while a prefab root (scene == false,
        // node 0) and scene children (node > 0) are. A waiting scene source retries on its own without forcing
        // unrelated data-only rows to retry, and rebinds as soon as its scene object is available again.
        [UnityTest]
        public IEnumerator WaitingSourceDoesNotRetryUnrelatedDataOnlyRows()
        {
            var map = new PurrUnityMap
            {
                assets = new[]
                {
                    new PurrUnityMap.Asset { scene = true, path = "Assets/Scenes/Crowd.unity", nodes = new[] { "", "Crowd" } },
                    new PurrUnityMap.Asset { scene = false, path = "Assets/Prefabs/Member.prefab", nodes = new[] { "", "Arm" } },
                }
            };
            Assert.IsTrue(PurrRunner.IsSceneContainer(map, 0, 0), "scene root container has no GameObject");
            Assert.IsFalse(PurrRunner.IsSceneContainer(map, 0, 1), "scene child object has a GameObject");
            Assert.IsFalse(PurrRunner.IsSceneContainer(map, 1, 0), "prefab root has a GameObject");
            Assert.IsFalse(PurrRunner.IsSceneContainer(map, 1, 1), "prefab child has a GameObject");
            Assert.IsFalse(PurrRunner.IsSceneContainer(map, 2, 0), "unknown asset stays waiting");
            map.assets[0].nodes[0] = null;
            Assert.IsFalse(PurrRunner.IsSceneContainer(map, 0, 0), "missing path stays waiting");
            Assert.IsFalse(PurrRunner.IsSceneContainer(map, 0, 5), "out-of-range node stays waiting");
            Assert.IsFalse(PurrRunner.IsSceneContainer(null, 0, 0), "null map stays waiting");

            const int bullets = 500;
            crowd.Fire(bullets);
            yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == bullets, 30, "bullets to arrive");
            yield return null;
            yield return null;
            Assert.AreEqual(0, runner.WaitingSourceCount, "settled scene has no waiting sources");

            // Hide the scene object so its UnityEngine.Source (node 1) waits like an async-loading scene object
            var originalName = crowd.gameObject.name;
            crowd.gameObject.name = "Crowd_Hidden";
            Object.Destroy(crowd.GetComponent<PurrEntity>());
            try
            {
                yield return Until(() => runner.WaitingSourceCount == 1, 10, "the missing scene object to become a waiting source");
                yield return null;
                var retries = runner.UnshownDataRetries;
                var finds = runner.Finds;
                for (var i = 0; i < 30; i++) yield return null;
                Assert.AreEqual(1, runner.WaitingSourceCount, "only the missing scene object waits, not the scene root");
                Assert.AreEqual(finds, runner.Finds, "steady frames stay on the unchanged path while a source waits");
                Assert.AreEqual(retries, runner.UnshownDataRetries, "a waiting source does not retry unrelated data-only bullets");

                crowd.gameObject.name = originalName;
                yield return Until(() => Shown(crowd.gameObject) && runner.WaitingSourceCount == 0, 10, "the waiting scene source to bind once available");
            }
            finally
            {
                if (crowd != null) crowd.gameObject.name = originalName;
            }
        }

        // Mixed views: shown prefab instances, an active PurrViewRule, and data-only bullets together.
        // Steady frames, carried arrivals/departures, and unrelated rule membership changes do not rescan data-only rows.
        [UnityTest]
        public IEnumerator MixedViewsAndCarriedRulesSkipUnrelatedDataOnlyRows()
        {
            const int bullets = 1000;
            yield return Members(20, _ => { });
            crowd.Fire(bullets);
            yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == bullets, 30, "bullets to arrive");

            var shape = new GameObject("rule view");
            var retries = runner.UnshownDataRetries;
            var rule = new PurrViewRule { match = "Identities.Burden", prefab = shape };
            runner.views.Add(rule);
            try
            {
                yield return null;
                yield return null;
                yield return null;
                Assert.AreEqual(0, runner.WaitingSourceCount);

                Assert.AreEqual(retries, runner.UnshownDataRetries, "adding an unrelated rule does not look up the bullets");
                var liveSkips = runner.LiveUnshownSkips;
                for (var i = 0; i < 30; i++) yield return null;
                Assert.AreEqual(retries, runner.UnshownDataRetries, "active view rule does not retry data-only rows when membership is unchanged");
                Assert.GreaterOrEqual(runner.LiveUnshownSkips - liveSkips, 20, "LiveOf skips all-unshown bullets in mixed scenes");

                // Carried arrival with an active view rule must not look up the 1,000 existing bullets
                var lookups = runner.Lookups;
                crowd.Fire(1);
                yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == bullets + 1, 30, "one more bullet");
                Assert.Less(runner.Lookups - lookups, 16, "carried arrival with an active rule does not retry existing data-only rows");

                // Carried departure with an active view rule shifts/swaps rows without retrying the 1,001 data-only bullets
                lookups = runner.Lookups;
                crowd.Drop(0);
                gone++;
                yield return Until(() => SceneObjects.All<Member>().Length == 19, 30, "one member removed");
                Assert.Less(runner.Lookups - lookups, 32, "carried departure with an active rule does not retry existing data-only rows");

                // Changing Burden membership on shown Members checks only Burden's rows, not the 1,001 data-only bullets
                retries = runner.UnshownDataRetries;
                yield return Load(SceneObjects.All<Member>());
                yield return null;
                Assert.Less(runner.UnshownDataRetries - retries, 64, "rule membership change checks rule candidates, not unrelated data-only rows");
            }
            finally
            {
                runner.views.Remove(rule);
                Object.Destroy(shape);
            }
        }

        // Measure the presentation passes separately from packet construction, both at rest and
        // in the frames where a bullet arrives. No wall-clock threshold on shared test machines.
        [UnityTest]
        public IEnumerator WhatDataOnlyPresentationCosts()
        {
            var said = new List<string>();
            var current = 0;
            foreach (var total in new[] { 1000, 10000, 50000 })
            {
                crowd.Fire(total - current);
                yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == total, 45, "bullets to arrive");
                current = total;
                for (var rep = 0; rep < 3; rep++) yield return Measure(said, $"{total} data-only bullets");
            }
            Debug.Log($"[measured] {string.Join("\n", said)}");
        }

        [UnityTest]
        public IEnumerator WhatMixedPresentationCosts()
        {
            var said = new List<string>();
            Member[] members = null;
            yield return Members(100, found => members = found);
            yield return Load(members);
            crowd.Fire(10000);
            yield return Until(() => PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count == 10000, 45, "bullets to arrive");
            var rule = new PurrViewRule { match = "Identities.Burden", prefab = new GameObject("member view") };
            runner.views.Add(rule);
            try
            {
                const string label = "10000 bullets with 100 shown members and a Burden rule";
                for (var rep = 0; rep < 3; rep++) yield return Measure(said, label);
                foreach (var member in members) Assert.AreEqual(member.number, BurdenIsOf(BurdenOf(member)));
                yield return MeasureComing(said, label, bullets: true);
                Debug.Log($"[measured] {string.Join("\n", said)}");
            }
            finally
            {
                runner.views.Remove(rule);
                Object.Destroy(rule.prefab);
            }
        }

        unsafe void MeasureDrawing(int count)
        {
            Assert.AreEqual(count, PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Count);
            var type = runner.schema.TypeIndex("Identities.CrowdBullet");
            Assert.GreaterOrEqual(type, 0);
            var field = runner.schema.types[type].Field("position");
            Assert.AreEqual(sizeof(Vector3), field.size);
            Assert.AreEqual(count, runner.packet.Rows((uint)type, out var stride, out _, out var values));
            Assert.LessOrEqual(field.offset + field.size, stride);
            var positions = values + field.offset;
            var found = new Matrix4x4[count];
            var direct = new Matrix4x4[count];
            var updated = new Matrix4x4[count];
            var reused = new Matrix4x4[count];
            Array.Fill(updated, Matrix4x4.identity);
            Array.Fill(reused, Matrix4x4.identity);
            var bulk = new Matrix4x4[count];
            Array.Fill(bulk, Matrix4x4.identity);
            var packed = new Vector3[count];
            var reference = new Vector3[count];
            PurrNet.Cheetah.Found<CrowdBullet>.ReadAction read = rows =>
            {
                for (int i = 0; i < rows.Length; i++)
                {
                    ref readonly var p = ref rows[i].position;
                    bulk[i].m03 = p.x;
                    bulk[i].m13 = p.y;
                    bulk[i].m23 = p.z;
                }
            };
            var samples = new List<double>[7];
            for (var i = 0; i < samples.Length; i++) samples[i] = new List<double>(Frames);
            long allocated = 0;
            for (var round = -14; round < Frames; round++)
            for (var step = 0; step < samples.Length; step++)
            {
                var which = (step + round + 14) % samples.Length;
                var before = GC.GetAllocatedBytesForCurrentThread();
                var start = Stopwatch.GetTimestamp();
                if (which == 0)
                {
                    var bullets = PurrNet.Cheetah.Match.FindAll<CrowdBullet>();
                    for (int i = 0; i < bullets.Count; i++)
                        found[i] = Matrix4x4.Translate(bullets[i].position);
                }
                else if (which == 1)
                {
                    for (int i = 0; i < count; i++)
                        direct[i] = Matrix4x4.Translate(*(Vector3*)(positions + i * stride));
                }
                else if (which == 2)
                {
                    var bullets = PurrNet.Cheetah.Match.FindAll<CrowdBullet>();
                    for (int i = 0; i < bullets.Count; i++)
                    {
                        var p = bullets[i].position;
                        updated[i].m03 = p.x;
                        updated[i].m13 = p.y;
                        updated[i].m23 = p.z;
                    }
                }
                else if (which == 3)
                {
                    for (int i = 0; i < count; i++)
                    {
                        var p = (Vector3*)(positions + i * stride);
                        reused[i].m03 = p->x;
                        reused[i].m13 = p->y;
                        reused[i].m23 = p->z;
                    }
                }
                else if (which == 4) PurrNet.Cheetah.Match.FindAll<CrowdBullet>().Read(read);
                else if (which == 5) PurrNet.Cheetah.Match.FindAll<CrowdBullet>().CopyTo(packed, b => b.position);
                else for (int i = 0; i < count; i++) reference[i] = *(Vector3*)(positions + i * stride);
                var elapsed = Stopwatch.GetTimestamp() - start;
                if (round < 0) continue;
                allocated += GC.GetAllocatedBytesForCurrentThread() - before;
                samples[which].Add(elapsed * 1e6 / Stopwatch.Frequency);
            }
            Assert.AreEqual(0, allocated, "preparing the matrices after warm-up");
            CollectionAssert.AreEqual(direct, found);
            CollectionAssert.AreEqual(direct, updated);
            CollectionAssert.AreEqual(direct, reused);
            CollectionAssert.AreEqual(direct, bulk);
            CollectionAssert.AreEqual(reference, packed);
            Debug.Log($"[measured] {count} bullet matrices, median us: Translate with FindAll {Median(samples[0]):F1}, direct {Median(samples[1]):F1}, " +
                      $"updating translations with FindAll {Median(samples[2]):F1}, direct {Median(samples[3]):F1}, Read {Median(samples[4]):F1}, " +
                      $"positions with CopyTo {Median(samples[5]):F1}, direct {Median(samples[6]):F1}, {allocated} B allocated");
        }

        [UnityTest]
        public IEnumerator WhatThePacketCostsBySection()
        {
            Member[] members = null;
            yield return Members(10000, found => members = found);
            crowd.Walk(true);
            yield return Until(() => members[0].steps > 5, 30, "the whole crowd walking");
            MeasurePacket();
        }

        // Hold one interpolated frame fixed. ViewAgain runs the writer without advancing the session. A packet keeps
        // what the last one had, so each sample comes after a packet of the entities alone: what it writes is the
        // selected sections, whole. Change only those, then restore the runner.
        unsafe void MeasurePacket()
        {
            const System.Reflection.BindingFlags flags = System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic;
            var library = (PurrLibrary)typeof(PurrRunner).GetField("library", flags).GetValue(runner);
            var embed = (IntPtr)typeof(PurrRunner).GetField("embed", flags).GetValue(runner);
            var normal = (ulong[])typeof(PurrRunner).GetField("reads", flags).GetValue(runner);
            var types = runner.schema.types;
            var prefabs = (uint)runner.schema.prefabs.Length;
            var empty = (ulong[])normal.Clone();
            Array.Clear(empty, 0, (types.Length + 63) / 64);
            var live = (ulong[])normal.Clone();
            var cases = new List<(string name, ulong[] mask)> { ("entities", empty) };
            int absent = 0;
            for (var i = 0; i < types.Length; i++)
            {
                var bit = 1UL << (i & 63);
                if ((normal[i >> 6] & bit) == 0) continue;
                var rows = runner.packet.Rows((uint)i, out _, out _, out _);
                if (rows == 0 && runner.packet.Singleton((uint)i, out _) == null)
                {
                    live[i >> 6] &= ~bit;
                    absent++;
                    continue;
                }
                if (rows < 1000) continue;
                var only = (ulong[])empty.Clone();
                only[i >> 6] |= bit;
                cases.Add((types[i].name, only));
            }
            cases.Add(($"populated only ({absent} requests removed)", live));
            cases.Add(("normal", normal));
            var results = new List<string>();
            var samples = cases.ConvertAll(_ => new List<double>(Frames));
            var sizes = new uint[cases.Count];
            uint size = 0;
            var source = library.View(embed, &size);
            var saved = new byte[size];
            System.Runtime.InteropServices.Marshal.Copy((IntPtr)source, saved, 0, saved.Length);
            try
            {
                // Each mask gets every position in the measurement order.
                for (var round = 0; round < cases.Count; round++)
                for (var index = 0; index < cases.Count; index++)
                {
                    var slot = (index + round) % cases.Count;
                    for (var i = -3; i < (round + 1) * Frames / cases.Count - round * Frames / cases.Count; i++)
                    {
                        fixed (ulong* bits = empty) library.ViewWant(embed, bits, (uint)types.Length, prefabs);
                        if (library.ViewAgain(embed) == 0) Assert.Fail("Packet rewrite failed");
                        fixed (ulong* bits = cases[slot].mask) library.ViewWant(embed, bits, (uint)types.Length, prefabs);
                        var start = System.Diagnostics.Stopwatch.GetTimestamp();
                        var ok = library.ViewAgain(embed);
                        var elapsed = System.Diagnostics.Stopwatch.GetTimestamp() - start;
                        if (ok == 0) Assert.Fail("Packet rewrite failed");
                        if (i >= 0) samples[slot].Add(elapsed * 1e6 / System.Diagnostics.Stopwatch.Frequency);
                    }
                    library.View(embed, &size);
                    sizes[slot] = size;
                }
                for (var i = 0; i < cases.Count; i++)
                    results.Add($"{cases[i].name} {Median(samples[i]):F1} us ({sizes[i]} bytes)");
            }
            finally
            {
                fixed (ulong* bits = normal) library.ViewWant(embed, bits, (uint)types.Length, prefabs);
                var restore = typeof(PurrRunner).GetMethod("Reread", flags, null, Type.EmptyTypes, null);
                Assert.IsTrue((bool)restore.Invoke(runner, null));
            }
            source = library.View(embed, &size);
            Assert.AreEqual(saved.Length, (int)size);
            fixed (byte* original = saved)
            {
                Unstamped(original);
                Unstamped(source);
                Assert.AreEqual(0, Unity.Collections.LowLevel.Unsafe.UnsafeUtility.MemCmp(original, source, size));
            }
            Debug.Log($"[measured] packet writer, 10000 walking, median of {Frames}: {string.Join("; ", results)}");
        }

        // A packet without its stamps (purr/embed_game.h): the numbers alone that a packet written again has others of
        static unsafe void Unstamped(byte* packet)
        {
            *(uint*)(packet + 44) = 0;
            var at = 48u + *(uint*)(packet + 36) * 32u;
            for (var left = *(uint*)(packet + 40); left > 0; left--)
            {
                at = (at + 7) & ~7u;
                *(uint*)(packet + at + 20) = 0;
                at += 24 + *(uint*)(packet + at + 16);
            }
        }

        [UnityTest]
        public IEnumerator WhatAFrameCostsByHowManyObjectsAreShown()
        {
            var said = new List<string>();
            foreach (var count in new[] { 1000, 10000 })
            {
                Member[] members = null;
                yield return Members(count, found => members = found);
                // Scene enumeration can put any multiple of 100 first. Member 1 always stands during WalkEvery(100).
                var watched = Array.Find(members, m => m.number == 1);

                var stoodAt = watched.steps;
                yield return Measure(said, $"{count} members standing");
                Assert.AreEqual(stoodAt, watched.steps, "the members stood as they were measured");

                crowd.Walk(true);
                yield return Until(() => watched.steps > stoodAt, 30, "the members to walk");
                var from = watched.transform.position;
                var jobs = runner.JobFrames;
                var jobTicks = runner.JobTicks;
                yield return Measure(said, $"{count} members walking");
                said[said.Count - 1] += $", a job writing them in {runner.JobFrames - jobs} of the frames, {(runner.JobTicks - jobTicks) * 1e6 / System.Diagnostics.Stopwatch.Frequency / Math.Max(1, runner.JobFrames - jobs):F0} each (in the match so far: {runner.JobFrames} jobs of {runner.JobTicks * 1e6 / System.Diagnostics.Stopwatch.Frequency / Math.Max(1, runner.JobFrames):F0} each, the array made {runner.JobBuilds} times and let go as no faster {runner.JobSlow} times)";
                Assert.AreNotEqual(from, watched.transform.position, "the members walked as they were measured");
                if (count == 10000)
                {
                    said.Add($"job holds {runner.JobHolds} of {count} members");
                    DirectPlacement(members, said);
                    runner.KeepInJob = false;
                    try
                    {
                        yield return Measure(said, $"{count} members walking, bulk copy after job");
                    }
                    finally
                    {
                        runner.KeepInJob = true;
                    }
                }
                // To hold its placing against: the same with each object written by the main thread
                PurrRunner.PlacesByJob = false;
                try
                {
                    yield return Measure(said, $"{count} members walking, each written by the main thread");
                }
                finally
                {
                    PurrRunner.PlacesByJob = true;
                }

                // Take the baseline from the view that has received the stop command.
                crowd.Walk(false);
                yield return Until(() => !watched.walking, 30, "the watched member to stand");

                // A few that move among many that stand: the members whose number is a multiple of a hundred
                stoodAt = watched.steps;
                var first = Array.Find(members, m => m.number == 0);
                var firstAt = first.steps;
                crowd.WalkEvery(100, true);
                yield return Until(() => first.steps > firstAt, 30, "one member in a hundred to walk");
                yield return Measure(said, $"{count} members, one in a hundred walking");
                Assert.AreEqual(stoodAt, watched.steps, "member 1 stood while every hundredth member walked");
                // To hold its classes' pass against: the same with a class gone through whole where a row of it changed
                PurrIdentities.FillsRows = false;
                try
                {
                    yield return Measure(said, $"{count} members, one in a hundred walking, each class gone through whole");
                }
                finally
                {
                    PurrIdentities.FillsRows = true;
                }
                crowd.WalkEvery(100, false);
                yield return Until(() => !first.walking, 30, "the first member to stand");
                yield return MeasurePlain(said, count);

                // One more member a tick, the others standing and then walking (the crowd is some sixty more after each)
                yield return MeasureComing(said, $"{count} members standing and one more a tick");
                crowd.Walk(true);
                var told = runner.packet.Tick;
                yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the members were told to walk");
                var comingJobs = runner.JobFrames;
                yield return MeasureComing(said, $"{count} members walking and one more a tick");
                said[said.Count - 1] += $", a job writing them in {runner.JobFrames - comingJobs} of the measure's frames";
                PurrRunner.PlacesByJob = false;
                try
                {
                    yield return MeasureComing(said, $"{count} members walking and one more a tick, each written by the main thread");
                }
                finally
                {
                    PurrRunner.PlacesByJob = true;
                }
                crowd.Walk(false);
                told = runner.packet.Tick;
                yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the members were told to stand");

                // ...and one fewer a tick, from the middle of them
                var going = FromTheMiddle(members, 8 * Came);
                yield return MeasureComing(said, $"{count} members standing and one fewer a tick", going);
                told = runner.packet.Tick;
                yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the last member was dropped");

                // To hold those against: the same with each class gone through whole in such a frame
                PurrIdentities.FillsRows = false;
                try
                {
                    yield return MeasureComing(said, $"{count} members standing and one more a tick, each class gone through whole");
                    told = runner.packet.Tick;
                    yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the last member was asked for");
                }
                finally
                {
                    PurrIdentities.FillsRows = true;
                }

                // ...and with every object gone through too, as the first frame's are
                PurrRunner.CarriesRows = false;
                PurrIdentities.FillsRows = false;
                try
                {
                    yield return MeasureComing(said, $"{count} members standing and one more a tick, every object gone through");
                    told = runner.packet.Tick;
                    yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the last member was asked for");
                    var more = new int[going.Length / 2];
                    Array.Copy(going, going.Length / 2, more, 0, more.Length);
                    yield return MeasureComing(said, $"{count} members standing and one fewer a tick, every object gone through", more);
                    told = runner.packet.Tick;
                    yield return Until(() => runner.packet.Tick >= told + 10, 30, "ten ticks after the last member was dropped");
                }
                finally
                {
                    PurrRunner.CarriesRows = true;
                    PurrIdentities.FillsRows = true;
                }
            }
            Debug.Log($"[measured] the runner's frame by how many objects are shown, Unity {Application.unityVersion}, the median microseconds of {Frames} frames (the game's frame is the ticks that were due and the packet's writing; the showing comes after it, and its passes are in the brackets): {string.Join("; ", said)}");
        }
    }
}
#endif
