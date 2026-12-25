// What a frame costs with the match on a PurrNet transport: the runner's whole Update (the transport's receive, the
// game's frame, its entities shown, the transport's send) in microseconds, and the adapter's two halves of it by
// themselves, for a host playing alone, a host with its match open, a host with the clients the run has, and a
// client; then the managed allocations of the same frames by the part of the Update that made them, which are none
// in the transport's halves and in the game's frame but for what PurrNet's LiteNetLib makes itself (its packet
// pool growing a packet's array, now and then), which the editor's Profiler tells apart by the method that made
// each. Two or more editors, started together by unity/tests/transports.mjs (--only cost and --only cost8), each
// at sixty frames a second so a frame has the work a player's has: a batch editor with no graphics otherwise runs
// thousands of frames a second, nearly all of them with nothing to send or read.
//
//   PURR_MATCH_CLIENTS  host: how many clients join before it measures
//
// The other variables are TwoEditorsTests.cs's. Every client reads the host's file; the host reads none.

using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.Text;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using Unity.Profiling;
using UnityEngine;
using UnityEngine.Profiling;
using UnityEngine.TestTools;
#if UNITY_EDITOR
using UnityEditor.Profiling;
using UnityEditorInternal;
#endif
using Debug = UnityEngine.Debug;
using Object = UnityEngine.Object;

namespace MatchTransportTests
{
    // The runner's network with a clock around each half: what the adapter and the transport under it take of a
    // frame. While allocations are counted (Cost.Splitting) it's also where one part of the Update ends and the next
    // begins: what came before the receive, the receive, the game's frame, the send, and what comes after.
    public sealed class TimedNetwork : IPurrNetwork
    {
        readonly IPurrNetwork inner;
        public long Before, After;

        public TimedNetwork(IPurrNetwork inner) => this.inner = inner;

        public int Datagram => inner.Datagram;

        public void BeforeFrame(PurrRunner runner)
        {
            if (Cost.Splitting)
            {
                Cost.Made[Cost.Part] += Allocations.End();
                Cost.Part = Cost.Receive;
                Allocations.Begin();
            }
            var started = Stopwatch.GetTimestamp();
            inner.BeforeFrame(runner);
            var took = Stopwatch.GetTimestamp() - started;
            Before += took;
            if (Cost.Frames < Cost.In.Length) Cost.In[Cost.Frames] = took;
            if (Cost.Splitting)
            {
                Cost.Made[Cost.Part] += Allocations.End();
                Cost.Part = Cost.Game;
                Allocations.Begin();
            }
        }

        public void AfterFrame(PurrRunner runner)
        {
            if (Cost.Splitting)
            {
                Cost.Made[Cost.Part] += Allocations.End();
                Cost.Part = Cost.Send;
                Allocations.Begin();
            }
            var started = Stopwatch.GetTimestamp();
            inner.AfterFrame(runner);
            var took = Stopwatch.GetTimestamp() - started;
            After += took;
            if (Cost.Frames < Cost.Out.Length) Cost.Out[Cost.Frames] = took;
            if (Cost.Splitting)
            {
                Cost.Made[Cost.Part] += Allocations.End();
                Cost.Part = Cost.Rest;
                Allocations.Begin();
            }
        }

        public void Stop(PurrRunner runner) => inner.Stop(runner);
    }

    // Counts the managed allocations made on this thread between Begin and End, as the identities project's tests
    // count them (unity/Identities/Assets/Tests/Play/MatchTests.cs, whose words these are): which way counts them
    // differs by Unity's version and runtime, so each is tried on an allocation made here, and the first that sees it
    // is used.
    static class Allocations
    {
        enum Way { None, Profiler, Recorder, Bytes }

        static Way way;
        static ProfilerRecorder profiler;
        static Recorder recorder;
        static long before;
        public static byte[] kept;

        public static string Unit => way == Way.Bytes ? "bytes allocated" : "managed allocations";
        public static string Tried = "";

        public static bool Find()
        {
            Tried = "";
            foreach (var tried in new[] { Way.Profiler, Way.Recorder, Way.Bytes })
            {
                Done();
                way = tried;
                var name = way == Way.Profiler ? "a ProfilerRecorder of GC.Alloc" : way == Way.Recorder ? "a Recorder of GC.Alloc" : "GC.GetAllocatedBytesForCurrentThread";
                if (way == Way.Profiler)
                {
                    profiler = new ProfilerRecorder("GC.Alloc", 1, ProfilerRecorderOptions.SumAllSamplesInFrame | ProfilerRecorderOptions.CollectOnlyOnCurrentThread);
                    if (!profiler.Valid)
                    {
                        Tried += name + " isn't valid; ";
                        continue;
                    }
                }
                if (way == Way.Recorder)
                {
                    recorder = Recorder.Get("GC.Alloc");
                    recorder.enabled = false;
                    recorder.FilterToCurrentThread();
                }
                Begin();
                kept = new byte[4096];
                var first = End();
                Begin();
                kept = new byte[kept.Length];
                var second = End();
                Begin();
                var none = End();
                var least = way == Way.Bytes ? kept.Length : 1;
                if (first >= least && second >= least && none == 0) return true;
                Tried += $"{name} saw {first} and {second} of two arrays made, and {none} of nothing; ";
            }
            Done();
            return false;
        }

        public static void Begin()
        {
            if (way == Way.Profiler)
            {
                profiler.Reset();
                profiler.Start();
            }
            else if (way == Way.Recorder) recorder.enabled = true;
            else if (way == Way.Bytes) before = GC.GetAllocatedBytesForCurrentThread();
        }

        public static long End()
        {
            if (way == Way.Profiler)
            {
                profiler.Stop();
                return profiler.Count == 1 ? profiler.GetSample(0).Count : 0;
            }
            if (way == Way.Recorder)
            {
                recorder.enabled = false; // Which is when it has its count
                return recorder.sampleBlockCount;
            }
            return way == Way.Bytes ? GC.GetAllocatedBytesForCurrentThread() - before : 0;
        }

        public static void Done()
        {
            if (way == Way.Profiler) profiler.Dispose();
            if (way == Way.Recorder) recorder.enabled = false;
            way = Way.None;
        }
    }

    // Which method made each allocation the count finds: the editor's Profiler, keeping a call stack for every managed
    // allocation while the count runs, each counted frame's main thread read as it ends for the GC.Alloc samples under
    // the runner's Update. It is what tells an allocation of the adapter's or the runner's, which fails the test,
    // from one PurrNet's LiteNetLib makes in its own packet pool, which the test says.
    static class Culprits
    {
        public static readonly List<string> Found = new List<string>(); // Each different one, once, sixteen at the most
        public static readonly long[] Pool = new long[5]; // By the Update's part: those made by LiteNetLib's packet pool
        public static bool Works; // It named the method of an allocation made here to try it
        public static bool Probed;
        public static byte[] kept;
#if UNITY_EDITOR
        public static readonly ProfilerMarker Counted = new ProfilerMarker("MatchTransportTests.Counted");
        static readonly ProfilerMarker probing = new ProfilerMarker("MatchTransportTests.Probe");
        static readonly Dictionary<int, byte> kinds = new Dictionary<int, byte>(); // By marker: 1 the runner's Update, 2 the try
        static readonly List<int> open = new List<int>();
        static readonly List<int> left = new List<int>();
        static readonly List<ulong> stack = new List<ulong>();
        static readonly StringBuilder under = new StringBuilder(), text = new StringBuilder();
        static int seen;

        public static void Begin()
        {
            Found.Clear();
            Array.Clear(Pool, 0, Pool.Length);
            Works = Probed = false;
            kinds.Clear();
            ProfilerDriver.ClearAllFrames();
            ProfilerDriver.profileEditor = false;
            Profiler.enableAllocationCallstacks = true;
            // What the Profiler window's "Call Stacks" sets, where this editor has it by this name
            var mode = typeof(ProfilerDriver).GetProperty("memoryRecordMode");
            if (mode != null && mode.CanWrite) mode.SetValue(null, Enum.ToObject(mode.PropertyType, 1));
            ProfilerDriver.enabled = true;
            seen = ProfilerDriver.lastFrameIndex;
        }

        public static void End()
        {
            ProfilerDriver.enabled = false;
            Profiler.enableAllocationCallstacks = false;
            var mode = typeof(ProfilerDriver).GetProperty("memoryRecordMode");
            if (mode != null && mode.CanWrite) mode.SetValue(null, Enum.ToObject(mode.PropertyType, 0));
            ProfilerDriver.ClearAllFrames();
        }

        // An allocation of its own, outside what is counted, which a Profiler that names methods names
        public static void Probe()
        {
            Probed = true;
            probing.Begin();
            kept = new byte[32];
            probing.End();
        }

        // What a sample's marker is, its name read once: reading a frame makes no allocation for a sample that
        // isn't the runner's, or each would be a sample of the next frame's, and each of those several more
        static byte Kind(RawFrameDataView view, int marker)
        {
            if (kinds.TryGetValue(marker, out var kind)) return kind;
            var name = view.GetMarkerName(marker) ?? "";
            kind = (byte)(name == "MatchTransportTests.Probe" ? 2 : name.Contains("PurrRunner.Update") ? 1 : 0);
            kinds[marker] = kind;
            return kind;
        }

        // The frames that ended since the last call
        public static void Read()
        {
            var last = ProfilerDriver.lastFrameIndex;
            for (var frame = Math.Max(seen + 1, ProfilerDriver.firstFrameIndex); frame <= last; frame++) Frame(frame);
            seen = Math.Max(seen, last);
        }

        static void Frame(int frame)
        {
            using var view = ProfilerDriver.GetRawFrameDataView(frame, 0); // The main thread
            if (view == null || !view.valid) return;
            var alloc = view.GetMarkerId("GC.Alloc");
            var counted = view.GetMarkerId("MatchTransportTests.Counted");
            if (alloc == FrameDataView.invalidMarkerId || counted == FrameDataView.invalidMarkerId) return;
            open.Clear();
            left.Clear();
            var counting = false; // CostStart said so in this frame, before the runner's Update
            // The samples come parents first, each with how many children it has
            for (int i = 0, n = view.sampleCount; i < n; i++)
            {
                if (left.Count > 0) left[left.Count - 1]--;
                var marker = view.GetSampleMarkerId(i);
                if (marker == counted) counting = true;
                else if (marker == alloc && counting) Note(view, i);
                var children = view.GetSampleChildrenCount(i);
                if (children > 0)
                {
                    open.Add(i);
                    left.Add(children);
                    continue;
                }
                while (left.Count > 0 && left[left.Count - 1] == 0)
                {
                    open.RemoveAt(open.Count - 1);
                    left.RemoveAt(left.Count - 1);
                }
            }
        }

        static void Note(RawFrameDataView view, int sample)
        {
            bool runner = false, probe = false;
            foreach (var parent in open)
            {
                var kind = Kind(view, view.GetSampleMarkerId(parent));
                if (kind == 1) runner = true;
                else if (kind == 2) probe = true;
            }
            if (!runner && !probe) return; // Another script's, or the editor's own
            under.Clear();
            text.Clear();
            runner = false;
            foreach (var parent in open)
            {
                if (runner) under.Append(under.Length > 0 ? " > " : "").Append(view.GetSampleName(parent));
                else runner = Kind(view, view.GetSampleMarkerId(parent)) == 1;
            }
            view.GetSampleCallstack(sample, stack);
            int named = 0, part = -1;
            var pool = false;
            foreach (var address in stack)
            {
                var method = view.ResolveMethodInfo(address).methodName; // None for an address in native code
                if (string.IsNullOrEmpty(method)) continue;
                // The pool gives a packet a longer array, or a peer does it to one of the unreliable ones it keeps for itself
                if (method.Contains("PoolGetPacket") || named == 0 && method.Contains("LiteNetPeer.SendInternal")) pool = true;
                if (method.Contains("TimedNetwork") && method.Contains("BeforeFrame")) part = Cost.Receive;
                if (method.Contains("TimedNetwork") && method.Contains("AfterFrame")) part = Cost.Send;
                if (method.Contains("PurrRunner:Update") || method.Contains("PurrRunner.Update")) break; // From here down it's Unity's
                if (named < 12) text.Append(named > 0 ? " < " : "").Append(method);
                named++;
            }
            if (probe)
            {
                Works |= named > 0; // A method of this file, whichever the compiler left of them
                return;
            }
            if (pool && part >= 0) Pool[part]++;
            long size = view.GetSampleMetadataCount(sample) > 0 ? view.GetSampleMetadataAsLong(sample, 0) : 0;
            var line = $"{size} bytes{(under.Length > 0 ? " under " + under : "")}, made by {(named > 0 ? text.ToString() : $"a stack of {stack.Count} addresses this editor names none of")}";
            if (Found.Count < 16 && !Found.Contains(line)) Found.Add(line);
        }
#else
        public static void Begin() {}
        public static void End() {}
        public static void Probe() {}
        public static void Read() {}
#endif
    }

    // What CostStart and CostEnd measured between them: the runner's Update, which runs before every other script's
    // (execution order -10000), so one script just before it and one just after bracket exactly it. Timed frames
    // count no allocations and counted frames aren't timed: the counting has calls of its own in the frame.
    static class Cost
    {
        public const int Start = 0, Receive = 1, Game = 2, Send = 3, Rest = 4; // The Update's parts, in their order
        public static readonly long[] Made = new long[5];  // Allocations by part, while Splitting
        public static readonly long[] Each = new long[4096];  // Each timed frame's time in the Update...
        public static readonly long[] In = new long[4096];    // ...in the transport's receive...
        public static readonly long[] Out = new long[4096];   // ...in its send...
        public static readonly long[] Apart = new long[4096]; // ...and from the frame before it to it
        public static long Started, Ticks;
        public static int Frames, Gaps, Part;
        public static bool Open, Counts, Splitting;

        public static void Reset()
        {
            Ticks = Started = 0;
            Frames = Gaps = 0;
            Open = false;
            Array.Clear(Made, 0, Made.Length);
        }

        // The time `share` of the first `count` of `times` were done in (0.5: the middle one), in the clock's units
        public static long Within(long[] times, int count, double share)
        {
            var n = Math.Min(count, times.Length);
            if (n == 0) return 0;
            var sorted = new long[n];
            Array.Copy(times, sorted, n);
            Array.Sort(sorted);
            return sorted[Math.Min(n - 1, (int)(n * share))];
        }
    }

    [DefaultExecutionOrder(-10001)]
    public class CostStart : MonoBehaviour
    {
        void Update()
        {
            Cost.Open = true;
            if (Cost.Splitting)
            {
#if UNITY_EDITOR
                Culprits.Counted.Begin(); // This frame is one of the counted, for whoever reads the Profiler's
                Culprits.Counted.End();
#endif
                Cost.Part = Cost.Start;
                Allocations.Begin();
            }
            var now = Stopwatch.GetTimestamp();
            if (Cost.Started != 0 && Cost.Gaps < Cost.Apart.Length) Cost.Apart[Cost.Gaps++] = now - Cost.Started;
            Cost.Started = now;
        }
    }

    [DefaultExecutionOrder(-9999)]
    public class CostEnd : MonoBehaviour
    {
        void Update()
        {
            var ended = Stopwatch.GetTimestamp();
            var made = Cost.Splitting ? Allocations.End() : 0;
            if (!Cost.Open) return;
            Cost.Open = false;
            Cost.Made[Cost.Part] += made;
            if (Cost.Splitting && !Culprits.Probed) Culprits.Probe();
            if (Cost.Frames < Cost.Each.Length) Cost.Each[Cost.Frames] = ended - Cost.Started;
            Cost.Ticks += ended - Cost.Started;
            Cost.Frames++;
        }
    }

    public abstract class CostFixture : MatchFixture
    {
        protected TimedNetwork timed;
        protected const int Rate = 60;

        protected IEnumerator PlayTimed(Role role)
        {
            Application.targetFrameRate = Rate;
            QualitySettings.vSyncCount = 0;
            yield return Play(() =>
            {
                Loopback(role.port != 0 ? role.port : FreePort());
                // A network handed to the runner is its game's to keep (the runner keeps the one it finds itself
                // through the scenes a match loads): the scene a client played alone in goes as the joined match's
                // comes, and took the transport with it ("The match's transport was disabled or destroyed")
                UnityEngine.Object.DontDestroyOnLoad(carrier.gameObject);
            }, null, 10, runner =>
            {
                timed = new TimedNetwork(carrier);
                runner.network = timed;
            });
            Assert.AreSame(timed, runner.network);
            // (Kept through the scenes a match loads, as the transport is: in the scene a client played alone in they
            // went with it as it joined, and the client's line was of no frame at all)
            foreach (var name in new[] { "Cost start", "Cost end" })
            {
                var one = Make(name);
                UnityEngine.Object.DontDestroyOnLoad(one);
                if (name == "Cost start") one.AddComponent<CostStart>();
                else one.AddComponent<CostEnd>();
            }
            Cost.Counts = Allocations.Find();
        }

        // `frames` frames of the match as it is now and what they cost, then the allocations of as many frames more.
        // Other work on the machine shows in how far apart the frames came: frames that weren't a sixtieth of a
        // second apart are measured again, three times at the most, and the line says how far apart they were.
        protected IEnumerator Measure(string what, int frames, bool carries = false)
        {
            double micro = 1e6 / Stopwatch.Frequency;
            float seconds = 0;
            var from = 0f;
            var measured = 1;
            long sent = 0, received = 0, sentBytes = 0, receivedBytes = 0;
            uint ticks = 0;
            for (var attempt = 0; attempt < 3; attempt++)
            {
                yield return null;
                Cost.Reset();
                timed.Before = timed.After = 0;
                sent = carrier.Sent;
                received = carrier.Received;
                sentBytes = carrier.SentBytes;
                receivedBytes = carrier.ReceivedBytes;
                from = Time.realtimeSinceStartup;
                ticks = runner.status.predictedTick;
                for (var i = 0; i < frames; i++) yield return null;
                measured = Math.Max(1, Cost.Frames);
                seconds = Time.realtimeSinceStartup - from;
                var due = 1000.0 / Rate;
                if (Cost.Within(Cost.Apart, Cost.Gaps, 0.5) * micro / 1000 < due * 1.1 && Cost.Within(Cost.Apart, Cost.Gaps, 0.99) * micro / 1000 < due * 1.5) break;
            }
            long went = carrier.Sent - sent, came = carrier.Received - received;
            // A frame of a match that had ended isn't one of a match: a client whose host stood still for longer than
            // the session waits is offline, with every frame cheap and nothing sent, and its line said so of a client
            // (seen once, the host's editor 79 seconds between two frames; FrameWatch.cs)
            Assert.Greater(runner.status.predictedTick, ticks, $"no tick ran in the {seconds:F1} seconds whose frames were measured ({what}): the match had ended or stood still, so they weren't a match's frames. The game said of leaving: {Line("gone ") ?? "nothing"}; this editor's frames came {FrameWatch.Longest:F1} s apart at the most");
            // ...nor is a line of no frames a measurement (what times a frame went with a scene, once), or one of a
            // match with players in it whose transport carried nothing (the players had gone, once)
            Assert.GreaterOrEqual(Cost.Frames, frames / 2, $"{Cost.Frames} of {frames} frames were timed ({what}): what times a frame (Cost start, Cost end) isn't there any more");
            if (carries) Assert.IsTrue(went > 0 && came > 0, $"the transport sent {went} datagrams and received {came} in the {measured} frames measured ({what}): nobody was in the match with this machine. The game said of leaving: {Line("gone ") ?? "nothing"}");
            Debug.Log($"[measured] {what}, Unity {Application.unityVersion}: PurrRunner.Update {Cost.Within(Cost.Each, Cost.Frames, 0.5) * micro:F1} microseconds a frame in the middle, {Cost.Ticks * micro / measured:F1} on average, " +
                      $"{Cost.Within(Cost.Each, Cost.Frames, 0.99) * micro:F1} for 99 frames in 100 and {Cost.Within(Cost.Each, Cost.Frames, 1) * micro:F1} at worst; of which the transport's receive {Cost.Within(Cost.In, Cost.Frames, 0.5) * micro:F1} in the middle, " +
                      $"{timed.Before * micro / measured:F1} on average and {Cost.Within(Cost.In, Cost.Frames, 0.99) * micro:F1} for 99 in 100, and its send {Cost.Within(Cost.Out, Cost.Frames, 0.5) * micro:F1}, {timed.After * micro / measured:F1} and {Cost.Within(Cost.Out, Cost.Frames, 0.99) * micro:F1}; " +
                      $"{went / (double)measured:F2} datagrams of {(carrier.SentBytes - sentBytes) / (double)Math.Max(1, went):F0} bytes sent and {came / (double)measured:F2} of {(carrier.ReceivedBytes - receivedBytes) / (double)Math.Max(1, came):F0} received a frame; " +
                      $"{measured} frames at {measured / Math.Max(0.001f, seconds):F0} and {(runner.status.predictedTick - ticks) / Math.Max(0.001f, seconds):F0} ticks a second, " +
                      $"a frame {Cost.Within(Cost.Apart, Cost.Gaps, 0.5) * micro / 1000:F1} ms after the last in the middle and {Cost.Within(Cost.Apart, Cost.Gaps, 0.99) * micro / 1000:F1} for 99 in 100");
            if (!Cost.Counts)
            {
                Debug.Log($"[measured] {what}: allocations not counted on Unity {Application.unityVersion} ({Allocations.Tried})");
                yield break;
            }

            // As many frames' managed allocations, by the part of the Update that made them, the editor's Profiler
            // keeping the call stack of each
            Cost.Reset();
            Culprits.Begin();
            from = Time.realtimeSinceStartup;
            Cost.Splitting = true;
            for (var i = 0; i < frames; i++)
            {
                yield return null;
                Culprits.Read();
            }
            Cost.Splitting = false;
            seconds = Time.realtimeSinceStartup - from;
            var made = (long[])Cost.Made.Clone();
            var counted = Cost.Frames;
            yield return null; // The last counted frame is the Profiler's once it ended
            yield return null;
            var closing = Stopwatch.StartNew();
            Culprits.Read();
            var read = closing.Elapsed.TotalSeconds;
            Culprits.End();
            var off = closing.Elapsed.TotalSeconds - read;
            if (read + off >= 1) Debug.Log($"[stall] {what}: reading the Profiler's last frames took {read:F1} s and switching it off {off:F1} s");
            // LiteNetLib's own, in the transport's halves: at most what the count saw there (and none taken off a
            // count that is in bytes)
            var pool = new long[made.Length];
            if (!Allocations.Unit.StartsWith("bytes"))
            {
                foreach (var part in new[] { Cost.Receive, Cost.Send }) pool[part] = Math.Min(made[part], Culprits.Pool[part]);
            }
            string Of(int part) => pool[part] == 0 ? $"{made[part]}" : $"{made[part]}, {pool[part]} of them LiteNetLib's packet pool giving a packet a longer array (PurrNet's own, LiteNetManager.PacketPool.cs)";
            Debug.Log($"[measured] {what}: {Allocations.Unit} over {counted} frames ({seconds:F1} s): {Of(Cost.Receive)} in the transport's receive; {Of(Cost.Send)} in its send; {made[Cost.Game]} in the game's frame; " +
                      $"{made[Cost.Rest]} in what the runner does after them; and {made[Cost.Start]} in what it does before, where its input reader asks Unity for the joysticks' names once a second and Unity makes a list each time (PurrInputReader.cs)");
            // Each different allocation the Profiler saw under the runner's Update, with the methods that made it
            foreach (var line in Culprits.Found) Debug.Log($"[allocated] {what}: {line}");
            var by =!Culprits.Works ? ". This editor's Profiler named no method of an allocation, so which made them isn't known; one that PurrNet's LiteNetLib makes itself, now and then, is its packet pool giving a packet a longer array"
                : ". Unity's Profiler saw these under the runner's Update: " + string.Join("; ", Culprits.Found);
            Assert.AreEqual(0, made[Cost.Receive] - pool[Cost.Receive], $"the transport's receive made {made[Cost.Receive]} {Allocations.Unit} over {counted} frames, {pool[Cost.Receive]} of them LiteNetLib's packet pool's: {what}{by}");
            Assert.AreEqual(0, made[Cost.Send] - pool[Cost.Send], $"the transport's send made {made[Cost.Send]} {Allocations.Unit} over {counted} frames, {pool[Cost.Send]} of them LiteNetLib's packet pool's: {what}{by}");
            Assert.AreEqual(0, made[Cost.Game], $"the game's frame made {made[Cost.Game]} {Allocations.Unit} over {counted} frames: {what}{by}");
            Assert.AreEqual(0, made[Cost.Rest], $"the runner made {made[Cost.Rest]} {Allocations.Unit} after the frame over {counted} frames, with nothing spawned or let go: {what}{by}");
            // One list a second, and nothing else: in bytes, where that is how this Unity counts, a list of no names
            var most = (long)Math.Ceiling(seconds) + 1;
            if (Allocations.Unit.StartsWith("bytes")) most *= 256;
            Assert.LessOrEqual(made[Cost.Start], most, $"the runner made {made[Cost.Start]} {Allocations.Unit} before the frame in {seconds:F1} seconds, which is more than its input reader's one list a second: {what}");
        }

        [TearDown]
        public void Uncount()
        {
            Allocations.Done();
            Culprits.End();
            Cost.Counts = Cost.Splitting = false;
            Application.targetFrameRate = -1;
        }
    }

    [Category("CostHost")]
    public class HostCostTests : CostFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator AHostsFrame()
        {
            var role = Role.Read("host");
            int.TryParse(Environment.GetEnvironmentVariable("PURR_MATCH_CLIENTS"), NumberStyles.None, CultureInfo.InvariantCulture, out var clients);
            clients = Math.Max(1, clients);
            yield return PlayTimed(role);
            yield return Seconds(1);
            yield return Measure("a frame of a host playing alone, the transport idle", 300);
            Assert.IsTrue(runner.Request(PurrRequest.Open));
            yield return Until(() => runner.status.open != 0 && runner.room.Length > 0, 30, "the match to open and say its room");
            yield return Seconds(1);
            yield return Measure("a frame of a host with its match open on PurrNet's UDP and nobody in it", 300);
            role.Write($"room {runner.room}");
            yield return Until(() => Said($"roster {clients + 1} joined 0 left"), Role.Patience * 2, $"{clients} client(s) to join");
            Assert.AreEqual(clients, Net.connections.Count);
            yield return Seconds(3); // Their worlds have come
            yield return Measure($"a frame of a host with {clients} client{(clients == 1 ? "" : "s")} on PurrNet's UDP", 600, true);
            Assert.AreEqual(clients, Net.connections.Count, "every client was in the match still when the host's frames with them had been measured");
            role.Write("measured");
            yield return Until(() => Said($"roster {clients + 1} joined {clients} left"), Role.Patience, "the clients to leave");
            role.Write("done");
        }
    }

    [Category("CostClient")]
    public class ClientCostTests : CostFixture
    {
        [UnityTest, Timeout(900000)]
        public IEnumerator AClientsFrame()
        {
            var role = Role.Read("client");
            yield return PlayTimed(role);
            string room = null;
            yield return Until(() => (room = role.Peer("room")) != null, Role.Patience, "the host's editor to open its match and say the room");
            Assert.IsTrue(runner.Request(PurrRequest.Join, room));
            yield return Until(() => runner.state == PurrSessionState.Connected && runner.status.server == 0 && runner.status.player != 0, 60, $"to be in the match at {room}");
            yield return Until(() => ShownLauncher() != null, 30, "the match to show the scene's Launcher");
            // Every client is in before any frame is measured: a player joining is a line in the Console
            int.TryParse(Environment.GetEnvironmentVariable("PURR_MATCH_CLIENTS"), NumberStyles.None, CultureInfo.InvariantCulture, out var clients);
            clients = Math.Max(1, clients);
            yield return Until(() => Said($"roster {clients + 1} joined 0 left"), Role.Patience * 2, $"all {clients} client(s) to be in the match");
            yield return Seconds(3);
            // One client says its own frame; with several, the first does and the others only play
            var first = runner.status.player == 2;
            if (first) yield return Measure("a frame of a client on PurrNet's UDP", 600, true);
            yield return Until(() => role.Peer("measured") != null, Role.Patience * 2, "the host to have measured its frames");
            Assert.AreEqual("0 resyncs and 0 world resends", WorldsAgain(), "the server sent this machine the world once, as it joined");
            Assert.IsTrue(runner.Request(PurrRequest.Leave));
            yield return Until(() => runner.state == PurrSessionState.Offline, 15, "to be offline once it left");
            role.Write("done");
        }
    }
}
