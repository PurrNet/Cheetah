using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;

namespace PurrNet.Cheetah.Editor
{
    // One of Unity's compiles as it runs on the side. Its DLL and the analyzer's lowered files go to a folder of this
    // run's own: Roslyn's server finishes a compile whose client was stopped, and must not write into what the game is
    // built from.
    sealed class PurrSideCompile : IDisposable
    {
        internal const string LiveFolder = "Library/Purr/live"; // Nothing loads what is in it
        const int Failed = 1;

        readonly ConcurrentQueue<string> heard = new ConcurrentQueue<string>();
        readonly Stopwatch watch = Stopwatch.StartNew();
        readonly TimeSpan limit;
        Process process;

        // Where its lowered files go
        internal string Folder { get; }

        internal double Seconds => watch.Elapsed.TotalSeconds;

        // It ended, or its time is up
        internal bool Over => process.HasExited || watch.Elapsed > limit;

        internal PurrSideCompile(PurrEditorCompile compile, string assembly, int limitSeconds)
        {
            limit = TimeSpan.FromSeconds(limitSeconds);
            RemoveEarlier();
            var folder = $"{LiveFolder}/{Path.GetRandomFileName()}";
            Folder = Path.Combine(PurrSettings.ProjectFolder, folder);
            Directory.CreateDirectory(Folder);
            process = new Process { StartInfo = compile.Aside(assembly, folder) };
            AssemblyReloadEvents.beforeAssemblyReload += Dispose;
            EditorApplication.quitting += Dispose;
            try
            {
                process.OutputDataReceived += Hear;
                process.ErrorDataReceived += Hear;
                PurrProcesses.Begin(process);
                process.BeginOutputReadLine();
                process.BeginErrorReadLine();
            }
            catch (Exception)
            {
                Dispose();
                throw;
            }
        }

        void Hear(object _, DataReceivedEventArgs line)
        {
            if (line.Data != null) heard.Enqueue(line.Data);
        }

        // Its exit code once it is over, and what it said
        internal int Finish(List<string> said)
        {
            var code = Failed;
            if (process.HasExited)
            {
                process.WaitForExit(); // ...and for the last of what it said
                code = process.ExitCode;
            }
            else said.Add($"error: Unity's compiler was stopped after {limit.TotalSeconds} seconds");
            Dispose();
            while (heard.TryDequeue(out var line)) said.Add(line);
            return code;
        }

        public void Dispose()
        {
            if (process == null) return;
            AssemblyReloadEvents.beforeAssemblyReload -= Dispose;
            EditorApplication.quitting -= Dispose;
            try
            {
                if (!process.HasExited) process.Kill();
            }
            catch (Exception)
            {
                // It never started, or ended meanwhile
            }
            process.Dispose();
            process = null;
        }

        static void RemoveEarlier()
        {
            var live = Path.Combine(PurrSettings.ProjectFolder, LiveFolder);
            if (!Directory.Exists(live)) return;
            foreach (var earlier in Directory.GetDirectories(live))
            {
                try
                {
                    Directory.Delete(earlier, true);
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
                {
                    // A stopped compile's server still writes there: the next run removes it
                }
            }
        }
    }
}
