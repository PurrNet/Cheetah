using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using Unity.Profiling;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // Where the match's time goes, for the editor's Profiler window (Tools > PurrNet Cheetah > Profiler):
    // the embed times each system of a tick and each view of a frame while it is
    // asked to (purr_embed_profile), and gives what the window shows of the last seconds, worked out and in words
    // (purr_embed_profile_window, which lays the bytes out). Unity's own Profiler reads the totals (Count).

    /// <summary>A row of the Profiler window: a system or a view, over the span shown.</summary>
    internal sealed class PurrProfileRow
    {
        public string name, file;    // As the C# has them; no file in a build without names
        public int line, column;
        public double ms, share;     // In a tick (a view's: a frame), and of the time of all the table's (0 to 1)
        public readonly string[] columns = new string[5]; // Milliseconds, percent, milliseconds a run, the last run's, runs
    }

    /// <summary>What the Profiler window shows of a span of the match.</summary>
    internal sealed class PurrProfileShown
    {
        public uint number;          // Another whenever the rest is
        public bool paused;          // No tick runs
        public uint ticks, ticksAgain, rollbacks, frames;
        public double seconds, systemsMs, afterMs, againMs, rollbackMs;
        public string summary, cost, highest; // The window's sentences: the second is what rollbacks cost, empty where no tick ran
        public double[] bars;        // A tick's time in each quarter second kept, the newest last
        public readonly List<PurrProfileRow> systems = new List<PurrProfileRow>(), views = new List<PurrProfileRow>();

        // Null for none, or bytes of another layout than this package's
        internal static PurrProfileShown Read(byte[] bytes)
        {
            if (bytes == null || bytes.Length < 4) return null;
            using var from = new BinaryReader(new MemoryStream(bytes), Encoding.UTF8);
            if (from.ReadUInt32() != 1) return null;
            string Text() => Encoding.UTF8.GetString(from.ReadBytes(from.ReadUInt16()));
            var read = new PurrProfileShown
            {
                number = from.ReadUInt32(), paused = from.ReadUInt32() == 1, ticks = from.ReadUInt32(), ticksAgain = from.ReadUInt32(),
                rollbacks = from.ReadUInt32(), frames = from.ReadUInt32(),
                seconds = from.ReadDouble(), systemsMs = from.ReadDouble(), afterMs = from.ReadDouble(), againMs = from.ReadDouble(),
                rollbackMs = from.ReadDouble(), summary = Text(), cost = Text(), highest = Text(),
                bars = new double[from.ReadUInt32()],
            };
            for (var i = 0; i < read.bars.Length; i++) read.bars[i] = from.ReadDouble();
            foreach (var rows in new[] { read.systems, read.views })
            {
                for (var left = from.ReadUInt32(); left > 0; left--)
                {
                    var row = new PurrProfileRow { ms = from.ReadDouble(), share = from.ReadDouble(), line = (int)from.ReadUInt32(), column = (int)from.ReadUInt32(), name = Text(), file = Text() };
                    for (var i = 0; i < row.columns.Length; i++) row.columns[i] = Text();
                    rows.Add(row);
                }
            }
            return read;
        }
    }

    public sealed unsafe partial class PurrRunner
    {
        /// <summary>Whether to time each system and view for the Profiler window. Timing has a small cost.</summary>
        internal static bool Profiling;

        bool profilingApplied; // What this runner's embed was told, before its frame

        // The window asks, or Unity's own Profiler records (its PurrNet Cheetah module's counters, Count)
        void ApplyProfiling()
        {
            var want = Profiling || UnityEngine.Profiling.Profiler.enabled;
            if (profilingApplied == want) return;
            profilingApplied = want;
            library.Profile(embed, (byte)(want ? 1 : 0));
        }

        /// <summary>
        /// What the Profiler window shows of the last <paramref name="seconds"/> timed, or since <see cref="ClearProfile"/>
        /// for 0, as <see cref="PurrProfileShown.Read"/> reads it. Null if there is nothing yet.
        /// </summary>
        internal byte[] ReadProfile(float seconds)
        {
            if (embed == IntPtr.Zero) return null;
            uint size;
            var p = library.ProfileWindow(embed, seconds, &size);
            return p == null ? null : new ReadOnlySpan<byte>(p, (int)size).ToArray();
        }

        internal void ClearProfile()
        {
            if (embed != IntPtr.Zero) library.ProfileClear(embed);
        }

        // Unity's Profiler: the match's counters, which the editor's PurrNet Cheetah module charts
        // (Editor/PurrProfilerModule.cs). Set each frame the match is timed, from what it measured since the last one.
        // Tick and Systems are a tick's, the frame's ticks on the whole, and stay until another tick; Run again is
        // the time this frame's corrections took whole (a client's rollbacks), restoring the world included
        internal const string TickCounter = "Purr Tick", SystemsCounter = "Purr Systems", AgainCounter = "Purr Run again",
            TicksCounter = "Purr Ticks", TicksAgainCounter = "Purr Ticks run again";
        static readonly Counter tickCounter = new Counter(TickCounter, ProfilerMarkerDataUnit.TimeNanoseconds, false);
        static readonly Counter systemsCounter = new Counter(SystemsCounter, ProfilerMarkerDataUnit.TimeNanoseconds, false);
        static readonly Counter againCounter = new Counter(AgainCounter, ProfilerMarkerDataUnit.TimeNanoseconds, true);
        static readonly Counter ticksCounter = new Counter(TicksCounter, ProfilerMarkerDataUnit.Count, true);
        static readonly Counter ticksAgainCounter = new Counter(TicksAgainCounter, ProfilerMarkerDataUnit.Count, true);

        // A counter of Unity's Profiler, a 64-bit value it reads at the end of each frame (zeroed then where `reset`),
        // through the engine's own API: ProfilerCounterValue<T> is a package's (com.unity.profiling.core), not Unity's
        sealed class Counter
        {
            readonly long* slot;

            public Counter(string name, ProfilerMarkerDataUnit unit, bool reset)
            {
                slot = (long*)global::Unity.Profiling.LowLevel.Unsafe.ProfilerUnsafeUtility.CreateCounterValue(out _, name,
                    ProfilerCategory.Scripts, global::Unity.Profiling.LowLevel.MarkerFlags.Counter,
                    (byte)global::Unity.Profiling.LowLevel.ProfilerMarkerDataType.Int64, (byte)unit, sizeof(long),
                    ProfilerCounterOptions.FlushOnEndOfFrame | (reset ? ProfilerCounterOptions.ResetToZeroOnFlush : 0));
            }

            public long Value
            {
                set { if (slot != null) *slot = value; }
            }
        }

        // The totals as the last frame read them: a frame's are what was added since
        bool counted;
        PurrEmbedProfileTotals countedTotals;

        // After the frame: what it measured, into the counters
        void Count()
        {
            if (!profilingApplied || embed == IntPtr.Zero)
            {
                if (counted)
                {
                    tickCounter.Value = 0;
                    systemsCounter.Value = 0;
                }
                counted = false;
                return;
            }
            PurrEmbedProfileTotals now;
            library.ProfileOf(embed, &now);
            if (counted && now.ticks >= countedTotals.ticks)
            {
                var ran = now.ticks - countedTotals.ticks;
                if (ran > 0)
                {
                    tickCounter.Value = (long)((now.systemsMs - countedTotals.systemsMs + now.afterMs - countedTotals.afterMs) / ran * 1e6);
                    systemsCounter.Value = (long)((now.systemsMs - countedTotals.systemsMs) / ran * 1e6);
                }
                ticksCounter.Value = (int)ran;
                ticksAgainCounter.Value = (int)(now.ticksAgain - countedTotals.ticksAgain);
                againCounter.Value = (long)((now.rollbackMs - countedTotals.rollbackMs) * 1e6);
            }
            counted = true;
            countedTotals = now;
        }
    }
}
