#if UNITY_STANDALONE_WIN && !UNITY_EDITOR
using System;
using System.IO;
using System.Runtime.CompilerServices;
using System.Text;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using Unity.Collections;
using Unity.Jobs;
using UnityEngine;
using UnityEngine.Jobs;
using UnityEngine.Profiling;
using UnityEngine.Scripting;
using Clock = System.Diagnostics.Stopwatch;
using File = System.IO.File;
using Match = PurrNet.Cheetah.Match;
using Math = System.Math;

namespace Identities
{
    // The scenes every engine's front end is measured by, in
    // a release player: ten thousand shown entities at rest and walking, with a [View], heard events and plain C# that
    // reads them, each beside the loop a game with no framework would write over its own arrays. As CrowdRecord, it
    // advances the runner itself, so nothing of Unity's own frame is in a figure.
    //   <player> -purr-scenes <file> --frames <60 to 1000> [--hold <start of a figure's name> <seconds>]
    // `--hold` goes on with the figures so named for that long after they are taken, for a sampling profiler to look at.
    public sealed class SceneRecord : MonoBehaviour
    {
        const int Population = 10000, Callers = 1000;
        float step;
        PurrRunner runner;
        Crowd crowd;
        Gathering gathering;
        string path, held;
        int frames;
        double holds;
        readonly StringBuilder report = new StringBuilder();

        // A frame's parts, by the runner's own moments of it: what is before the game's frame; the game's (its
        // simulation and the packet's writing); the packet read and each entity's GameObject found; the objects placed;
        // the classes' fields stored; objects on and off, and components; handlers and views; what is after; and, taken
        // out of the views, the game's own pass between two of them, which a game with no view [After] another hasn't
        static readonly string[] parts = { "before", "game", "find", "place", "fields", "active", "views", "after", "pass" };
        long[][] taken;
        long began, mark;
        readonly long[] now = new long[9];
        bool inside;

        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
        static void Launch()
        {
            var args = Environment.GetCommandLineArgs();
            var at = Array.IndexOf(args, "-purr-scenes");
            var limit = Array.IndexOf(args, "--frames");
            if (at < 0 || at + 1 >= args.Length || limit < 0 || limit + 1 >= args.Length) return;
            if (!int.TryParse(args[limit + 1], out var n) || n < 60 || n > 1000) return;
            var record = new GameObject("Scenes benchmark").AddComponent<SceneRecord>();
            if (Camera.main == null) new GameObject("Scenes input camera") { tag = "MainCamera" }.AddComponent<Camera>();
            record.path = args[at + 1];
            record.frames = n;
            PurrNet.Cheetah.Session.Start(); // The scene has no runner of its own to start the match
            var hold = Array.IndexOf(args, "--hold");
            if (hold < 0 || hold + 2 >= args.Length) return;
            record.held = args[hold + 1];
            double.TryParse(args[hold + 2], System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out record.holds);
        }

        void Update()
        {
            runner = FindAnyObjectByType<PurrRunner>();
            if (runner == null || !runner.running || runner.packet.Tick == 0) return;
            enabled = false;
            try
            {
                crowd = FindAnyObjectByType<Crowd>();
                gathering = FindAnyObjectByType<Gathering>();
                step = 1f / runner.tickRate;
                Watch();
                report.AppendLine($"Unity {Application.unityVersion}, {runner.tickRate} ticks/s, {frames} frames a scene, microseconds (median/p95), parts are medians");
                Members();
                Onlookers();
                CallersCalling();
                Guests();
                File.WriteAllText(path, report.ToString());
                Application.Quit(0);
            }
            catch (Exception e)
            {
                Debug.LogException(e);
                Application.Quit(1);
            }
        }

        // The runner's moments (PurrRunner.Shown.cs), each with the clock read around it
        void Watch()
        {
            PurrRunner.Timed = true;
            var before = PurrRunner.BeforeFrame;
            PurrRunner.BeforeFrame = r =>
            {
                before(r);
                if (!inside) Part(0);
            };
            var leaving = PurrRunner.ViewsLeaving;
            PurrRunner.ViewsLeaving = r =>
            {
                Part(2);
                leaving(r);
            };
            var placed = PurrRunner.ViewsPlaced;
            PurrRunner.ViewsPlaced = r =>
            {
                if (!inside) Part(3);
                placed(r);
                if (!inside) Part(4);
            };
            var shown = PurrRunner.ViewsShown;
            PurrRunner.ViewsShown = r =>
            {
                Part(5);
                inside = true; // (A native view's pass stores the fields again in here)
                shown(r);
                inside = false;
                Part(6);
            };
        }

        void Part(int n)
        {
            var at = Clock.GetTimestamp();
            now[n] = at - mark;
            mark = at;
        }

        void Members()
        {
            crowd.Fill(Population);
            Warm();
            Expect<Member>(Population);
            Measure("S1 standing, a tick a frame");
            Measure("S1 standing, between ticks", half: true);
            var members = SceneObjects.All<Member>();
            Rest();
            ByHand(members);

            crowd.Walk(true);
            Warm();
            Measure("S2 walking, a tick a frame");
            Measure("S2 walking, between ticks", half: true);
            crowd.Walk(false);
            crowd.WalkEvery(100, true);
            Warm();
            Measure("S3 one in a hundred walking");
            crowd.Walk(false);
            Warm();
            var gone = 0;
            Measure("S4 one arriving and one leaving a tick", each: () =>
            {
                crowd.Fill(1);
                crowd.Drop(Population / 2 + gone++);
            });
            Warm();
            Expect<Member>(Population);

            // Plain C# that reads one field of each, once a frame
            members = SceneObjects.All<Member>();
            var plain = new Numbers[members.Length];
            for (var i = 0; i < plain.Length; i++) plain[i] = new Numbers { number = members[i].number };
            crowd.Load();
            Warm();
            var burdens = Match.FindAll<Burden>().Count;
            if (burdens != members.Length) throw new InvalidOperationException($"{burdens} burdens of {members.Length}");
            Measure("S7 standing, with a Burden each");
            var weight = 2f;
            Measure("S7 standing, one Burden in a hundred changed a tick", each: () => crowd.Weigh(100, weight++));
            Measure("S7 standing, each Burden changed a tick", each: () => crowd.Weigh(1, weight++));
            Warm();
            Read("by hand, objects in an array", () =>
            {
                long sum = 0;
                for (var i = 0; i < plain.Length; i++) sum += plain[i].number;
                return sum;
            });
            Read("a simulated class's field", () =>
            {
                long sum = 0;
                for (var i = 0; i < members.Length; i++) sum += members[i].number;
                return sum;
            });
            Read("foreach (Match.FindAll<Burden>())", () =>
            {
                long sum = 0;
                foreach (var b in Match.FindAll<Burden>()) sum += b.of;
                return sum;
            });
            Read("Match.FindAll<Burden>().Read", () =>
            {
                read = 0;
                Match.FindAll<Burden>().Read(rows =>
                {
                    long sum = 0;
                    foreach (ref readonly var b in rows) sum += b.of;
                    read = sum;
                });
                return read;
            });
            Read("entity.GetComponent<Burden>()", () =>
            {
                long sum = 0;
                for (var i = 0; i < members.Length; i++) sum += members[i].entity.GetComponent<Burden>().of;
                return sum;
            });
            Read("entity.GetComponent<Member>()", () =>
            {
                long sum = 0;
                for (var i = 0; i < members.Length; i++) sum += members[i].entity.GetComponent<Member>().number;
                return sum;
            });
            Read("GetComponent<Member>()", () =>
            {
                long sum = 0;
                for (var i = 0; i < members.Length; i++) sum += members[i].GetComponent<Member>().number;
                return sum;
            });
            Read("isOwner", () =>
            {
                long sum = 0;
                for (var i = 0; i < members.Length; i++) sum += members[i].isOwner ? 0 : members[i].number;
                return sum;
            });
            gathering.Disperse();
            Warm();
            Expect<Member>(0);
        }

        static long read;

        void Onlookers()
        {
            gathering.Watch(Population);
            Warm();
            Expect<Onlooker>(Population);
            Measure("S5 a one-line [View]");
            foreach (var one in SceneObjects.All<Onlooker>())
                if (one.seen != 100) throw new InvalidOperationException($"Onlooker {one.number} saw {one.seen}");
            var plain = new Numbers[Population];
            for (var i = 0; i < plain.Length; i++) plain[i] = new Numbers { health = 100 };
            Hand("a method of each, called over an array", () =>
            {
                for (var i = 0; i < plain.Length; i++) plain[i].Look();
            }, framed: true);
            var scripts = new Looker[Population];
            for (var i = 0; i < scripts.Length; i++) scripts[i] = new GameObject().AddComponent<Looker>();
            Hand("a method of each script that is on, called over an array", () =>
            {
                for (var i = 0; i < scripts.Length; i++)
                    if (scripts[i].isActiveAndEnabled) scripts[i].Look();
            }, framed: true);
            Hand("...each keeping whether it is on itself", () =>
            {
                for (var i = 0; i < scripts.Length; i++)
                    if (scripts[i].on) scripts[i].Look();
            }, framed: true);
            for (var i = 0; i < scripts.Length; i++) DestroyImmediate(scripts[i].gameObject);
            gathering.Disperse();
            Warm();
            Expect<Onlooker>(0);
        }

        void CallersCalling()
        {
            gathering.Assemble(Callers);
            Warm();
            Expect<Caller>(Callers);
            Measure("S6 a thousand that send nothing");
            gathering.CallOut(true);
            Warm();
            var all = SceneObjects.All<Caller>();
            long Heard()
            {
                long sum = 0;
                foreach (var one in all) sum += one.heard;
                return sum;
            }
            var before = Heard();
            var ticks = runner.packet.Tick;
            Measure("S6 a thousand events a tick, each heard", settle: false);
            var heard = Heard() - before;
            ticks = runner.packet.Tick - ticks;
            if (heard != (long)ticks * Callers) throw new InvalidOperationException($"{heard} events heard of {Callers} in each of {ticks} ticks");
            foreach (var one in all)
                if (one.loudest != one.number + 0.5f) throw new InvalidOperationException($"Caller {one.number} heard {one.loudest}");
            var hears = new Action<Called>[Callers];
            for (var i = 0; i < hears.Length; i++) hears[i] = new Numbers().Hear;
            var sent = new Called[Callers];
            Hand("as many C# events raised", () =>
            {
                for (var i = 0; i < sent.Length; i++) sent[i] = new Called { number = i, loud = i + 0.5f };
                for (var i = 0; i < sent.Length; i++) hears[sent[i].number](sent[i]);
            });
            gathering.Disperse();
            Warm();
            Expect<Caller>(0);
        }

        // On another layer than Default, with a player's id plain C# reads
        void Guests()
        {
            gathering.Invite(Population);
            Warm();
            Expect<Guest>(Population);
            var guests = SceneObjects.All<Guest>();
            foreach (var one in guests)
                if (one.gameObject.layer != 4 || one.host.id.value != guests[0].host.id.value) throw new InvalidOperationException($"Guest {one.number} is on layer {one.gameObject.layer} with host {one.host}");
            Measure("S1 standing, on another layer and with a PlayerID");
            gathering.Stroll(true);
            Warm();
            Measure("S2 walking, on another layer and with a PlayerID");
            gathering.Disperse();
            Warm();
            Expect<Guest>(0);
        }

        // A game's own script
        sealed class Looker : MonoBehaviour
        {
            internal float health = 100, seen;
            internal bool on;

            void OnEnable() => on = true;
            void OnDisable() => on = false;

            [MethodImpl(MethodImplOptions.NoInlining)]
            internal void Look() => seen = health;
        }

        // A game's own object
        sealed class Numbers
        {
            internal int number, heard;
            internal float health, seen, loudest;

            [MethodImpl(MethodImplOptions.NoInlining)]
            internal void Look() => seen = health;

            internal void Hear(Called called)
            {
                heard++;
                loudest = called.loud;
            }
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

        // The same objects moved from a game's own arrays, with no framework: all of them, and one in a hundred
        void ByHand(Member[] members)
        {
            var objects = Array.ConvertAll(members, m => m.transform);
            var positions = new NativeArray<Vector3>(objects.Length, Allocator.TempJob);
            var turns = new NativeArray<Quaternion>(objects.Length, Allocator.TempJob);
            for (var i = 0; i < objects.Length; i++)
            {
                objects[i].GetLocalPositionAndRotation(out var p, out var q);
                positions[i] = p;
                turns[i] = q;
            }
            var away = false;
            void Move(int every)
            {
                away = !away;
                for (var i = 0; i < objects.Length; i += every)
                {
                    var p = positions[i];
                    if (away) p.z += .01f;
                    objects[i].SetLocalPositionAndRotation(p, turns[i]);
                }
            }
            Hand("all moved by a loop", () => Move(1));
            var access = new TransformAccessArray(objects);
            Hand("all moved by a job", () =>
            {
                away = !away;
                new WritePose { positions = positions, turns = turns, offset = away ? .01f : 0 }.Schedule(access).Complete();
            });
            access.Dispose();
            Hand("one in a hundred moved by a loop", () => Move(100));
            var spare = objects[0].gameObject;
            Hand("one switched on and one off, each placed", () =>
            {
                spare.SetActive(false);
                objects[0].SetLocalPositionAndRotation(positions[0], turns[0]);
                spare.SetActive(true);
            });
            for (var i = 0; i < objects.Length; i++) objects[i].SetLocalPositionAndRotation(positions[i], turns[i]);
            positions.Dispose();
            turns.Dispose();
        }

        // What a standing frame makes for the garbage collector, which stands still for it
        void Rest()
        {
            GC.Collect();
            var mode = GarbageCollector.GCMode;
            GarbageCollector.GCMode = GarbageCollector.Mode.Disabled;
            for (var i = 0; i < 4; i++) runner.Frame(step);
            var before = Profiler.GetMonoUsedSizeLong();
            for (var i = 0; i < 1000; i++) runner.Frame(step);
            var made = Profiler.GetMonoUsedSizeLong() - before;
            GarbageCollector.GCMode = mode;
            report.AppendLine($"S8 at rest: {made} bytes of managed memory made in 1000 frames");
        }

        void Warm()
        {
            for (var i = 0; i < 40; i++) runner.Frame(step);
        }

        static void Expect<T>(int count) where T : Component
        {
            var found = 0;
            foreach (var one in SceneObjects.All<T>())
                if (one.gameObject.activeInHierarchy) found++;
            if (found != count) throw new InvalidOperationException($"Expected {count} of {typeof(T).Name}, found {found}");
        }

        static string At(long[] samples, double q)
        {
            Array.Sort(samples);
            return FormattableString.Invariant($"{samples[(int)Math.Ceiling(samples.Length * q) - 1] * 1e6 / Clock.Frequency:F1}");
        }

        static string Times(long[] samples) => At(samples, .5) + "/" + At(samples, .95);

        // `framed`: once in each frame, after the runner's own, so it finds the processor's caches as a script does
        void Hand(string label, Action work, bool framed = false)
        {
            var samples = new long[frames];
            for (var i = -30; i < frames; i++)
            {
                if (framed) runner.Frame(step);
                var start = Clock.GetTimestamp();
                work();
                if (i >= 0) samples[i] = Clock.GetTimestamp() - start;
            }
            report.AppendLine($"  by hand, {label}: {Times(samples)}");
        }

        // `reads` once in each frame, after the runner's own, as a script's Update does
        void Read(string label, Func<long> reads)
        {
            var samples = new long[frames];
            long sum = 0;
            for (var i = -10; i < frames; i++)
            {
                runner.Frame(step);
                var start = Clock.GetTimestamp();
                sum += reads();
                if (i >= 0) samples[i] = Clock.GetTimestamp() - start;
            }
            report.AppendLine($"  S7 read by {label}: {Times(samples)} (sum {sum})");
            Hold("S7 read by " + label, () => read = reads());
        }

        void Hold(string label, Action once)
        {
            if (held == null || !label.StartsWith(held, StringComparison.Ordinal)) return;
            for (var until = Clock.GetTimestamp() + (long)(holds * Clock.Frequency); Clock.GetTimestamp() < until;) once();
        }

        void Measure(string label, bool half = false, Action each = null, bool settle = true)
        {
            var total = new long[frames];
            taken = new long[parts.Length][];
            for (var n = 0; n < parts.Length; n++) taken[n] = new long[frames];
            for (var i = 0; i < frames;)
            {
                each?.Invoke();
                var tick = runner.packet.Tick;
                var game = runner.GameTicks;
                var pass = runner.PassTicks;
                Array.Clear(now, 0, now.Length);
                began = mark = Clock.GetTimestamp();
                runner.Frame(half ? step / 2 : step);
                Part(7);
                var elapsed = mark - began;
                if (half && tick != runner.packet.Tick) continue;
                now[1] = runner.GameTicks - game;
                now[2] -= now[1];
                now[8] = runner.PassTicks - pass;
                now[6] -= now[8];
                for (var n = 0; n < parts.Length; n++) taken[n][i] = now[n];
                total[i++] = elapsed;
            }
            report.Append($"{label}: {Times(total)} (");
            for (var n = 0; n < parts.Length; n++) report.Append($"{(n > 0 ? ", " : "")}{parts[n]} {At(taken[n], .5)}");
            report.AppendLine(")");
            Hold(label, () =>
            {
                each?.Invoke();
                runner.Frame(half ? step / 2 : step);
            });
            if (settle) Warm();
        }
    }
}
#endif
