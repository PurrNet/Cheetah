using System;
using System.Collections;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using Unity.Profiling;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    // Where the match's time goes, as the Simulation Profiler window reads it:
    // nothing timed until the window asks, then each system once a tick by its name and place, named in the window
    // as the C# has it, with a link to its line
    public partial class MatchTests
    {
        [UnityTest]
        public IEnumerator TheMatchIsTimedWhileTheProfilerAsks()
        {
            PurrRunner.Profiling = false;
            try
            {
                yield return Seconds(0.3f);
                PurrProfileShown Read() => PurrProfileShown.Read(runner.ReadProfile(0)); // All since the match began
                Assert.IsNull(Read(), "nothing is timed until the window asks");

                // Unity's Profiler: the match's counters, its PurrNet Cheetah module's (read here as any recorder
                // reads a counter, which needs no Profiler window). Batch mode runs thousands of frames a second: each
                // recorder keeps a sample a frame for all of them
                const int frames = 16384;
                using var tickCounter = ProfilerRecorder.StartNew(ProfilerCategory.Scripts, "Purr Tick", frames);
                using var systemsCounter = ProfilerRecorder.StartNew(ProfilerCategory.Scripts, "Purr Systems", frames);
                using var ticksCounter = ProfilerRecorder.StartNew(ProfilerCategory.Scripts, "Purr Ticks", frames);
                PurrRunner.Profiling = true;
                yield return Seconds(1.5f);
                var on = Read();
                Assert.IsNotNull(on, "the match hands over what it measured");
                long tickNs = 0, systemsNs = 0, counted = 0;
                for (var i = 0; i < ticksCounter.Count; i++) counted += ticksCounter.GetSample(i).Value;
                for (var i = 0; i < tickCounter.Count; i++) tickNs = Math.Max(tickNs, tickCounter.GetSample(i).Value);
                for (var i = 0; i < systemsCounter.Count; i++) systemsNs = Math.Max(systemsNs, systemsCounter.GetSample(i).Value);
                Assert.Less(ticksCounter.Count, frames, "every frame's sample was kept");
                Assert.Greater(counted, 10, "Unity's Profiler counts the match's ticks while it's timed");
                // (The window's are read each quarter second, and the counters each frame)
                Assert.AreEqual(on.ticks, counted, 0.5 * runner.tickRate, "...the ticks the match timed");
                Assert.Greater(tickNs, 0, "...and what a tick took");
                Assert.Greater(systemsNs, 0, "...and its systems");
                Assert.LessOrEqual(on.ticksAgain, on.ticks, "the ticks run again after a correction are among the ticks");
                Assert.GreaterOrEqual(on.rollbackMs, on.againMs, "a rollback's time has its ticks' in it");
                Assert.Greater(on.ticks, 10u, "a second's ticks were timed");
                Assert.Greater(on.systemsMs, 0.0);
                var names = string.Join(", ", on.systems.Select(r => r.name));
                // Health's [Simulate] method Recover, by its name and its line in C#, as the Schedule window has them
                var recover = on.systems.FirstOrDefault(r => r.name == "Identities.Health.Recover");
                Assert.IsNotNull(recover, "Health.Recover is among the systems: " + names);
                Assert.AreEqual("1.00", recover.columns[4], "a system is timed once a tick");
                Assert.Greater(recover.ms, 0.0);
                StringAssert.EndsWith("Health.cs", recover.file, "its place is its C#");
                Assert.Greater(recover.line, 0);
                Assert.Greater(on.views.Count + on.systems.Count, 1);
                var slowest = on.systems.Take(5).Select(r => $"{r.name} {r.ms * 1000:0.0}");
                Debug.Log($"[measured] the match's systems, Unity {Application.unityVersion}, {on.ticks} ticks: a tick's systems {on.systemsMs / on.ticks * 1000:0.0} " +
                          $"microseconds, after them {on.afterMs / on.ticks * 1000:0.0}; the slowest (microseconds a tick): {string.Join(", ", slowest)}");

                // Off again: what was measured stays as it was
                PurrRunner.Profiling = false;
                yield return null;
                yield return null;
                var stopped = Read();
                yield return Seconds(0.5f);
                var later = Read();
                Assert.AreEqual(stopped.number, later.number, "nothing is timed once the window lets go");
                Assert.AreEqual(0, ticksCounter.LastValue, "...and Unity's Profiler counts no tick");
            }
            finally
            {
                PurrRunner.Profiling = false;
            }
        }
    }
}
