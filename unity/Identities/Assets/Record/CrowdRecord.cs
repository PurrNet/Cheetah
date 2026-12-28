#if UNITY_STANDALONE_WIN && !UNITY_EDITOR
using System;
using System.IO;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.Jobs;
using Unity.Jobs;
using UnityEngine.SceneManagement;
using Unity.Collections;
using Clock = System.Diagnostics.Stopwatch;

namespace Identities
{
    // Bounded release-player benchmark. Advance the runner directly so editor scheduling,
    // rendering and global Unity frame pacing do not enter the timed interval.
    public sealed class CrowdRecord : MonoBehaviour
    {
        const int Population = 10000;
        float step;
        PurrRunner runner;
        Crowd crowd;
        string path;
        int frames;
        readonly StringBuilder report = new StringBuilder();

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void Launch()
        {
            var args = Environment.GetCommandLineArgs();
            var at = Array.IndexOf(args, "-purr-crowd");
            var limit = Array.IndexOf(args, "--frames");
            if (at < 0 || at + 1 >= args.Length || limit < 0 || limit + 1 >= args.Length) return;
            if (!int.TryParse(args[limit + 1], out var n) || n < 60 || n > 1000) return;
            var record = new GameObject("Crowd benchmark").AddComponent<CrowdRecord>();
            if (Camera.main == null)
            {
                var camera = new GameObject("Crowd input camera") { tag = "MainCamera" };
                camera.AddComponent<Camera>();
            }
            record.path = args[at + 1];
            record.frames = n;
            PurrNet.Cheetah.Session.Start(); // The scene has no runner of its own to start the match
        }

        async void Update()
        {
            runner = FindAnyObjectByType<PurrRunner>();
            if (runner == null || !runner.running || runner.packet.Tick == 0) return;
            enabled = false;
            try
            {
                crowd = FindAnyObjectByType<Crowd>();
                step = 1f / runner.tickRate;
                crowd.Fill(Population);
                Warm();
                Check(Population);
                var reuse = Array.IndexOf(Environment.GetCommandLineArgs(), "-purr-rebuild") < 0;
                SetReuse(reuse);
                PurrIdentities.Timed = true;
                report.AppendLine($"Unity {Application.unityVersion}, {Population} members, {runner.tickRate} ticks/s, {frames} samples per case, microseconds (median/p95/p99)");
                Measure("standing");
                crowd.Walk(true);
                Warm();
                Measure("walking");
                Measure("walking between ticks", half: true);
                Measure("arrival", change: 1);
                Check(Population + frames);
                crowd.Walk(true);
                Warm();
                Measure("departure", change: -1);
                Check(Population);
                StandingPairs();
                TransformPairs(reuse);
                Check(Population);
                PurrIdentities.Timed = false;
                SetReuse(true);
                await CheckPoolLifetime();
                File.WriteAllText(path, report.ToString());
                Application.Quit(0);
            }
            catch (Exception e)
            {
                Debug.LogException(e);
                Application.Quit(1);
            }
            finally
            {
                PurrIdentities.Timed = false;
                SetReuse(true);
            }
        }

        async Awaitable CheckPoolLifetime()
        {
            var scene = SceneManager.CreateScene("Pool guest scene");
            var owner = new GameObject("Pool owner");
            owner.SetActive(false);
            var dense = new GameObject("Dense guest").AddComponent<PoolProbe>();
            var kept = new GameObject("Root guest").AddComponent<PoolProbe>();
            SceneManager.MoveGameObjectToScene(dense.gameObject, scene);
            SceneManager.MoveGameObjectToScene(kept.gameObject, scene);
            for (var i = 0; i < 2; i++)
            {
                dense.gameObject.SetActive(false);
                kept.gameObject.SetActive(false);
                dense.transform.SetParent(owner.transform, false);
                if (i == 0)
                {
                    dense.transform.SetParent(null, false);
                    dense.gameObject.SetActive(true);
                    kept.gameObject.SetActive(true);
                }
            }
            if (dense.enables != 2 || kept.enables != 2 || dense.disables != 2 || kept.disables != 2 ||
                dense.gameObject.scene != owner.scene || kept.gameObject.scene != scene)
                throw new InvalidOperationException("Unexpected pool lifecycle or scene ownership");
            report.AppendLine($"pool callbacks: dense {dense.parents}, same parent {kept.parents} parent changes, both enabled and disabled twice");
            await SceneManager.UnloadSceneAsync(scene);
            if (kept != null || dense == null) throw new InvalidOperationException("Unexpected guest survival on scene unload");
            Destroy(owner);
            await Awaitable.NextFrameAsync();
            if (dense != null) throw new InvalidOperationException("Owner destruction left pooled child alive");
            report.AppendLine("pool ownership: root guest lost on scene unload, pooled child survived until owner destruction");
        }

        void SetReuse(bool reuse)
        {
            PurrIdentities.ReuseRows = PurrIdentities.MatchSlots = reuse;
            runner.ReuseShiftedRows = runner.ReuseJobPrefix = runner.KeepInJob = reuse;
        }

        void StandingPairs()
        {
            crowd.Walk(false);
            Warm();
            var rebuild = new long[frames];
            var reuse = new long[frames];
            var tick = runner.packet.Tick;
            var jobs = runner.JobFrames;
            var fills = PurrIdentities.Fills(typeof(Member));
            for (var i = 0; i < frames; i++)
            for (var j = 0; j < 2; j++)
            {
                var keep = (i & 1) == j;
                SetReuse(keep);
                var start = Clock.GetTimestamp();
                runner.Frame(step);
                (keep ? reuse : rebuild)[i] = Clock.GetTimestamp() - start;
            }
            if (runner.packet.Tick - tick != 2 * frames || runner.JobFrames != jobs || PurrIdentities.Fills(typeof(Member)) != fills)
                throw new InvalidOperationException("Expected full standing ticks without placement jobs or member fills");
            report.AppendLine($"paired standing: rebuild {Times(rebuild)}, reuse {Times(reuse)}");
        }

        struct WritePose : IJobParallelForTransform
        {
            [ReadOnly] public NativeArray<Vector3> positions;
            [ReadOnly] public NativeArray<Quaternion> turns;
            public float offset;

            public void Execute(int index, TransformAccess transform)
            {
                var p = positions[index];
                p.z += offset;
                transform.SetLocalPositionAndRotation(p, turns[index]);
            }
        }

        void TransformPairs(bool reverse)
        {
            var members = SceneObjects.All<Member>();
            var objects = Array.ConvertAll(members, m => m.transform);
            using var positionBuffer = new NativeArray<Vector3>(objects.Length, Allocator.TempJob);
            using var turnBuffer = new NativeArray<Quaternion>(objects.Length, Allocator.TempJob);
            var positions = positionBuffer;
            var turns = turnBuffer;
            for (var i = 0; i < objects.Length; i++)
            {
                objects[i].GetLocalPositionAndRotation(out var p, out var q);
                positions[i] = p;
                turns[i] = q;
            }
            // Reverse the sweep in the second process to expose order effects.
            for (var k = 0; k <= 4; k++)
                TransformPairs(objects, positions, turns, 1 << (reverse ? 4 - k : k));
            for (var k = 0; k < 2; k++)
                Churn(objects, positions, turns, (k == 0) == reverse);
            // Only the last transform changes ownership. Keep lifecycle callbacks
            // off the real game objects while exercising Unity's pool hierarchy.
            var pool = new GameObject("Slot test pool");
            var guest = new GameObject("Slot test guest");
            try
            {
                pool.SetActive(false);
                objects[objects.Length - 1] = guest.transform;
                for (var k = 0; k < 4; k++)
                    SlotPairs(objects, positions, turns, pool.transform, (SlotMode)(reverse ? 3 - k : k));
            }
            finally
            {
                Destroy(guest);
                Destroy(pool);
            }
        }

        struct PoolWrite : IJobParallelForTransform
        {
            public WritePose write;
            [ReadOnly] public NativeArray<byte> asleep;
            public void Execute(int index, TransformAccess transform)
            {
                if (asleep[index] == 0) write.Execute(index, transform);
            }
        }

        void Churn(Transform[] source, NativeArray<Vector3> positions, NativeArray<Quaternion> turns, bool keep)
        {
            const int guests = 60;
            var objects = (Transform[])source.Clone();
            var first = objects.Length - guests;
            var pool = new GameObject("Churn pool");
            pool.SetActive(false);
            for (var k = first; k < objects.Length; k++)
                objects[k] = new GameObject("Churn guest").transform;
            using var mask = new NativeArray<byte>(objects.Length, Allocator.TempJob);
            var asleep = mask;
            var access = new TransformAccessArray(objects);
            var leave = new long[frames];
            var join = new long[frames];
            var marker = new Vector3(-700, -800, -900);
            try
            {
                for (var i = -guests; i < frames; i += guests)
                for (var phase = 0; phase < 2; phase++)
                for (var j = 0; j < guests; j++)
                {
                    var at = phase == 0 ? objects.Length - 1 - j : first + j;
                    var guest = objects[at];
                    if (phase == 0) guest.localPosition = marker;
                    var write = new WritePose { positions = positions, turns = turns, offset = (j & 1) == 0 ? .01f : 0 };
                    var start = Clock.GetTimestamp();
                    if (phase == 0)
                    {
                        if (keep) asleep[at] = 1;
                        else access.RemoveAtSwapBack(at);
                        guest.gameObject.SetActive(false);
                        if (!keep) guest.SetParent(pool.transform, false);
                    }
                    else if (keep) asleep[at] = 0;
                    else
                    {
                        guest.SetParent(null, false);
                        access.Add(guest);
                    }
                    if (keep) new PoolWrite { write = write, asleep = asleep }.Schedule(access).Complete();
                    else write.Schedule(access).Complete();
                    if (phase == 1) guest.gameObject.SetActive(true);
                    var took = Clock.GetTimestamp() - start;
                    if (i >= 0 && i + j < frames) (phase == 0 ? leave : join)[i + j] = took;
                    if (phase == 1 || j == guests - 1)
                        for (var k = first; k < objects.Length; k++)
                        {
                            var expected = positions[k];
                            expected.z += write.offset;
                            if (objects[k].localPosition != (phase == 1 && k <= at ? expected : marker))
                                throw new InvalidOperationException($"Incorrect churn pose at {k}");
                        }
                }
            }
            finally
            {
                access.Dispose();
                for (var k = first; k < objects.Length; k++) Destroy(objects[k].gameObject);
                Destroy(pool);
            }
            report.AppendLine($"churn keep={keep}: leave {Times(leave)}, return {Times(join)}");
        }

        enum SlotMode { Dense, Vacant, Retained, SameParent }

        struct SkipGuest : IJobParallelForTransform
        {
            public WritePose write;
            public int vacant;

            public void Execute(int index, TransformAccess transform)
            {
                if (index != vacant) write.Execute(index, transform);
            }
        }

        void SlotPairs(Transform[] objects, NativeArray<Vector3> positions, NativeArray<Quaternion> turns,
            Transform pool, SlotMode mode)
        {
            var last = objects.Length - 1;
            var guest = objects[last];
            var marker = new Vector3(-700, -800, -900);
            var stable = new long[frames];
            var leave = new long[frames];
            var join = new long[frames];
            var access = new TransformAccessArray(objects);
            try
            {
                for (var i = -20; i < frames; i++)
                {
                    // Three distinct poses, including across iteration boundaries.
                    for (var phase = 0; phase < 3; phase++)
                    {
                        if (phase == 1) guest.localPosition = marker;
                        var write = new WritePose { positions = positions, turns = turns, offset = phase == 0 ? .01f : phase == 1 ? .02f : 0 };
                        var start = Clock.GetTimestamp();
                        if (phase == 1)
                        {
                            if (mode == SlotMode.Dense) access.RemoveAtSwapBack(last);
                            if (mode == SlotMode.Vacant) access[last] = null;
                            guest.gameObject.SetActive(false);
                            if (mode != SlotMode.SameParent) guest.SetParent(pool, false);
                        }
                        if (phase == 2)
                        {
                            if (mode != SlotMode.SameParent) guest.SetParent(null, false);
                            if (mode == SlotMode.Dense) access.Add(guest);
                            if (mode == SlotMode.Vacant) access[last] = guest;
                        }
                        if (mode == SlotMode.Retained || mode == SlotMode.SameParent)
                            new SkipGuest { write = write, vacant = phase == 1 ? last : -1 }.Schedule(access).Complete();
                        else write.Schedule(access).Complete();
                        var elapsed = Clock.GetTimestamp() - start;
                        if (i >= 0) (phase == 0 ? stable : phase == 1 ? leave : join)[i] = elapsed;
                        var expected = positions[last];
                        expected.z += write.offset;
                        if (guest.localPosition != (phase == 1 ? marker : expected))
                            throw new InvalidOperationException($"Incorrect guest pose for {mode} phase {phase}");
                        if (phase == 2) guest.gameObject.SetActive(true);
                    }
                }
            }
            finally { access.Dispose(); }
            report.AppendLine($"slot {mode}: stable {Times(stable)}, leave {Times(leave)}, return {Times(join)}");
        }

        void TransformPairs(Transform[] objects, NativeArray<Vector3> positions, NativeArray<Quaternion> turns, int parts)
        {
            var stable = new long[frames];
            var edited = new long[frames];
            var edit = new long[frames];
            var access = new TransformAccessArray[parts];
            var jobs = new WritePose[parts];
            using var handles = new NativeArray<JobHandle>(parts, Allocator.TempJob);
            var pending = handles;
            var size = objects.Length / parts;
            if (size * parts != objects.Length) throw new InvalidOperationException("Uneven partitions");
            try
            {
                for (var k = 0; k < parts; k++)
                {
                    var slice = new Transform[size];
                    Array.Copy(objects, k * size, slice, 0, size);
                    access[k] = new TransformAccessArray(slice);
                    jobs[k] = new WritePose
                    {
                        positions = positions.GetSubArray(k * size, size),
                        turns = turns.GetSubArray(k * size, size)
                    };
                }
                // Rotate edits through the partitions, preserving each local ordering.
                // Move and restore every pose, alternating which job follows the edit.
                for (var i = -20; i < frames; i++)
                for (var j = 0; j < 2; j++)
                {
                    var change = (i & 1) == j;
                    if (change)
                    {
                        var part = (i + 20) % parts;
                        var before = Clock.GetTimestamp();
                        access[part].RemoveAtSwapBack(size - 1);
                        access[part].Add(objects[(part + 1) * size - 1]);
                        if (i >= 0) edit[i] = Clock.GetTimestamp() - before;
                    }
                    var offset = j == 0 ? .01f : 0;
                    var start = Clock.GetTimestamp();
                    if (parts == 1)
                    {
                        jobs[0].offset = offset;
                        jobs[0].Schedule(access[0]).Complete();
                    }
                    else
                    {
                        for (var k = 0; k < parts; k++)
                        {
                            jobs[k].offset = offset;
                            pending[k] = jobs[k].Schedule(access[k]);
                        }
                        JobHandle.CompleteAll(pending);
                    }
                    var elapsed = Clock.GetTimestamp() - start;
                    if (i >= 0) (change ? edited : stable)[i] = elapsed;
                    if (i == -20 || i == frames - 1)
                        for (var k = 0; k < objects.Length; k++)
                        {
                            var expected = positions[k];
                            expected.z += offset;
                            if (objects[k].localPosition != expected || objects[k].localRotation != turns[k])
                                throw new InvalidOperationException($"Incorrect pose at {k} with {parts} partitions");
                        }
                }
            }
            finally
            {
                for (var k = 0; k < parts; k++)
                    if (access[k].isCreated) access[k].Dispose();
            }
            report.AppendLine($"paired transform job ({parts} arrays): stable {Times(stable)}, after edit {Times(edited)}, edit alone {Times(edit)}");
        }

        void Warm()
        {
            for (var i = 0; i < 30; i++) runner.Frame(step);
        }

        static string Times(long[] samples)
        {
            Array.Sort(samples);
            double At(double q) => samples[(int)Math.Ceiling(samples.Length * q) - 1] * 1e6 / Clock.Frequency;
            return FormattableString.Invariant($"{At(.5):F1}/{At(.95):F1}/{At(.99):F1}");
        }

        void Measure(string label, bool half = false, int change = 0)
        {
            var total = new long[frames];
            var managed = new long[frames];
            var jobs = new long[frames];
            var tick = runner.packet.Tick;
            var jobFrames = 0;
            var entities = runner.packet.EntityCount;
            var measured = 0;
            // A command may take a tick to land. Drain the queue and count only
            // actual changes, never the first frame just because a command was sent.
            var limit = half ? 2 * frames : frames + 4;
            var iterations = 0;
            for (var i = 0; i < limit && (half || measured < frames); i++)
            {
                if (i < frames && change > 0) crowd.Fill(1);
                if (i < frames && change < 0) crowd.Drop(Population / 2 + i);
                var previous = runner.packet.Tick;
                var before = runner.packet.EntityCount;
                var scheduled = runner.JobFrames;
                var pass = PurrIdentities.TimedTicks;
                var workers = runner.JobTicks;
                var start = Clock.GetTimestamp();
                runner.Frame(half ? step / 2 : step);
                var elapsed = Clock.GetTimestamp() - start;
                iterations++;
                if (half && previous != runner.packet.Tick) continue;
                if (change != 0 && runner.packet.EntityCount == before) continue;
                if (runner.packet.EntityCount - before != change) throw new InvalidOperationException($"Unexpected membership change during {label}");
                if (measured >= frames) throw new InvalidOperationException("Unexpected extra frame without a tick");
                jobFrames += runner.JobFrames - scheduled;
                total[measured] = elapsed;
                managed[measured] = PurrIdentities.TimedTicks - pass;
                jobs[measured++] = runner.JobTicks - workers;
            }
            var ticks = runner.packet.Tick - tick;
            var delta = runner.packet.EntityCount - entities;
            report.AppendLine($"{label}: runner {Times(total)}, managed {Times(managed)}, job {Times(jobs)}, jobs {jobFrames}, ticks {ticks}, entities {delta}");
            if (measured != frames || ticks != (half ? frames : iterations) || delta != change * frames)
                throw new InvalidOperationException(report.ToString());
            Warm();
        }

        static void Check(int count)
        {
            var members = SceneObjects.All<Member>();
            if (members.Length != count) throw new InvalidOperationException($"Expected {count} members, found {members.Length}");
            foreach (var m in members)
            {
                var p = m.transform.position;
                if (Math.Abs(p.x - m.number % 100 * 2) > .001f || Math.Abs(p.z - (20 + m.number / 100 * 2 + m.steps * .01f)) > .03f)
                    throw new InvalidOperationException($"Incorrect pose for member {m.number} at step {m.steps}: {p}");
            }
        }
    }
}
#endif
