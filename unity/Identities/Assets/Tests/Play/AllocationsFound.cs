// Where a counted window's managed allocations were made, by Unity's Profiler with allocation callstacks. FrameEnd
// marks a counted frame that allocated with a sample of its own (Made), and End lists, for each frame so marked, each
// GC.Alloc sample on the main thread from FrameStart's Update to FrameEnd's (what Frame counts) or under the runner's
// Update, the markers it was inside and the methods on its stack. End is called a few frames after the window
// (Settle), as the Profiler hands a frame over some frames after it ran. Off unless PURR_ALLOCATIONS_PROFILED is 1
// in the editor's environment, as the Profiler slows the frames a test times

using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Text;
using UnityEngine.Profiling;
#if UNITY_EDITOR
using UnityEditor.Profiling;
using UnityEditorInternal;
#endif

namespace Identities.Tests
{
    static class AllocationsFound
    {
        public static readonly bool On = Environment.GetEnvironmentVariable("PURR_ALLOCATIONS_PROFILED") == "1";
        const string Mark = "AllocationsFound.Made";
        static int first, marked;
        static bool counting;

        public static void Begin()
        {
#if UNITY_EDITOR
            if (!On) return;
            ProfilerDriver.ClearAllFrames();
            Profiler.enableAllocationCallstacks = true;
            ProfilerDriver.profileEditor = false;
            ProfilerDriver.enabled = true;
            first = ProfilerDriver.lastFrameIndex + 1;
            marked = 0;
            counting = true;
#endif
        }

        // FrameEnd's, after it counted: a frame of the window that allocated is marked in the Profiler's frame
        public static void Made(long made)
        {
            if (!counting || made == 0) return;
            marked++;
            Profiler.BeginSample(Mark);
            Profiler.EndSample();
        }

        // The window ended: the frames the Profiler hasn't handed over yet are waited for, with no frame marked
        public static IEnumerator Settle()
        {
            counting = false;
            if (!On) yield break;
            for (var i = 0; i < 6; i++) yield return null;
        }

        // What the Profiler saw of the marked frames, for a measure's line: "" where it's off
        public static string End()
        {
#if UNITY_EDITOR
            if (!On) return "";
            counting = false;
            ProfilerDriver.enabled = false;
            Profiler.enableAllocationCallstacks = false;
            var said = new StringBuilder();
            var stack = new List<ulong>();
            var open = new List<(int sample, int last)>();
            int frames = 0, found = 0, windows = 0, inWindows = 0;
            for (var frame = Math.Max(first, ProfilerDriver.firstFrameIndex); frame <= ProfilerDriver.lastFrameIndex; frame++)
            {
                using var view = ProfilerDriver.GetRawFrameDataView(frame, 0);
                if (view == null || !view.valid) continue;
                frames++;
                var alloc = view.GetMarkerId("GC.Alloc");
                var mark = view.GetMarkerId(Mark);
                var isMarked = false;
                if (mark != FrameDataView.invalidMarkerId)
                {
                    for (var i = 0; i < view.sampleCount && !isMarked; i++) isMarked = view.GetSampleMarkerId(i) == mark;
                }
                if (isMarked) found++;
                open.Clear();
                // The main thread from FrameStart's Update to FrameEnd's (a sample named
                // "Identities.Tests.dll!Identities.Tests::FrameStart.Update() [Invoke]"), which is the runner's
                // Update and whatever else Unity runs between them
                var counted = false;
                for (var i = 0; i < view.sampleCount; i++)
                {
                    while (open.Count > 0 && open[open.Count - 1].last < i) open.RemoveAt(open.Count - 1);
                    var name = view.GetSampleName(i);
                    if (name.IndexOf("::FrameStart.Update", StringComparison.Ordinal) >= 0)
                    {
                        counted = true;
                        windows++;
                    }
                    if (name.IndexOf("::FrameEnd.Update", StringComparison.Ordinal) >= 0) counted = false;
                    if (alloc != FrameDataView.invalidMarkerId && view.GetSampleMarkerId(i) == alloc)
                    {
                        var path = new StringBuilder();
                        foreach (var o in open) path.Append(path.Length == 0 ? "" : " > ").Append(view.GetSampleName(o.sample));
                        if (counted || path.ToString().IndexOf("PurrRunner", StringComparison.Ordinal) >= 0)
                        {
                            inWindows++;
                            if (isMarked)
                            {
                                said.Append($"\n  frame {frame - first}: {path}");
                                view.GetSampleCallstack(i, stack);
                                foreach (var address in stack)
                                {
                                    var method = view.ResolveMethodInfo(address);
                                    said.Append(string.IsNullOrEmpty(method.methodName)
                                        ? $"\n    0x{address:x}"
                                        : $"\n    {method.methodName} ({Path.GetFileName(method.sourceFileName)}:{method.sourceFileLine})");
                                }
                            }
                        }
                    }
                    var inside = view.GetSampleChildrenCountRecursive(i);
                    if (inside > 0) open.Add((i, i + inside));
                }
            }
            return $"; the Profiler saw {frames} frames, {windows} from FrameStart's Update to FrameEnd's with {inWindows} GC.Alloc samples in them, " +
                   $"and {found} of the {marked} frames FrameEnd marked as allocating{said}";
#else
            return "";
#endif
        }
    }
}
