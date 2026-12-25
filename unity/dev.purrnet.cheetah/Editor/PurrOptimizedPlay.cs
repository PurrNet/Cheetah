using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using Debug = UnityEngine.Debug;

namespace PurrNet.Cheetah.Editor
{
    // Play with the game compiled whole at -O3, as a player's build is. The editor's build cuts its C into parts for
    // quick edits, and clang inlines nothing from one part into another. The same program (DEBUG and [Dev] stay),
    // built beside Library/Purr in a folder of its own, so neither build replaces the other. The ordinary build is made first and still says what is wrong with the game;
    // this one is made after it, while the editor goes on, and Play starts once it is there.
    [InitializeOnLoad]
    static class PurrOptimizedPlay
    {
        internal enum Step
        {
            Off,
            Preparing, // Pressed: Play starts once the build is made
            Starting,  // Asked of Unity by this, and not by its own Play button
            Playing,
        }

        const string StepKey = "PurrNet.Cheetah.OptimizedPlay";
        const string BuiltKey = "PurrNet.Cheetah.OptimizedBuilt"; // The ordinary build (PurrBuild.Serial) this one was made after
        const string TaskName = "PurrNet Cheetah optimized";
        const string Into = "Library/PurrOptimized";
        const int LimitSeconds = 600;

        static Process process;
        static string log;
        static int buildingSerial, task = -1;
        static double started, nextReport;

        internal static Step Now
        {
            get => (Step)SessionState.GetInt(StepKey, 0);
            private set => SessionState.SetInt(StepKey, (int)value);
        }

        internal static bool Playing => Now == Step.Playing;
        internal static bool Building => process != null;

        /// <summary>How much of the build going on is compiled, 0 to 1.</summary>
        internal static float Progressed { get; private set; }

        /// <summary>What a build for the match that plays is compiled with, beside what every editor build is.</summary>
        internal static string Flags => Playing ? " -O3" : "";

        internal static string Folder => Path.Combine(PurrLibrary.ProjectFolder, "Library", "PurrOptimized");

        static PurrOptimizedPlay()
        {
            if (PurrSettings.OnlyReads) return;
            PurrLibrary.FindPlayFolder = () => Playing ? Folder : null;
            foreach (var item in Progress.EnumerateItems())
            {
                if (item.name == TaskName) Progress.Remove(item.id); // One a script reload left
            }
            AssemblyReloadEvents.beforeAssemblyReload += Stop; // Started again after it; what it compiled is kept
            EditorApplication.quitting += Stop;
            EditorApplication.update += Update;
        }

        /// <summary>Builds the game optimized and starts Play with it.</summary>
        internal static void Play()
        {
            if (Now != Step.Off || EditorApplication.isPlayingOrWillChangePlaymode || PurrSettings.OnlyReads) return;
            Progressed = 0;
            Now = Step.Preparing;
        }

        /// <summary>The button: starts optimized Play, gives up one still being built, or stops one that plays.</summary>
        internal static void Press()
        {
            if (Now == Step.Preparing) Cancel();
            else if (EditorApplication.isPlaying) EditorApplication.isPlaying = false;
            else Play();
        }

        static void Cancel()
        {
            Stop();
            Now = Step.Off;
        }

        static void Start()
        {
            Now = Step.Starting;
            EditorApplication.isPlaying = true;
        }

        static void Update()
        {
            if (process != null)
            {
                if (!process.HasExited && EditorApplication.timeSinceStartup - started < LimitSeconds)
                {
                    Report();
                    return;
                }
                var ok = End();
                if (EditorApplication.isPlaying)
                {
                    if (ok) Taken();
                    return;
                }
                if (!ok)
                {
                    Now = Step.Off;
                    return;
                }
            }
            if (Now == Step.Off || Now == Step.Playing || EditorApplication.isPlayingOrWillChangePlaymode) return;
            if (Now == Step.Starting) // Unity refused it (scripts that don't compile), and says why itself
            {
                Now = Step.Off;
                return;
            }
            if (EditorApplication.isCompiling || EditorApplication.isUpdating || PurrBuild.Building || PurrBuild.GeneratedWaits || PurrToolchain.Coming()) return;
            // With nothing to simulate, scripts that don't compile or a game with errors, it is Play as ever, which says so
            if (EditorUtility.scriptCompilationFailed || !PurrBuild.AutomaticBuild())
            {
                Start();
                return;
            }
            PurrBuild.Unsaved();
            if (PurrBuild.Stale() && PurrBuild.Start()) return;
            if (PurrBuild.HasErrors || Current) Start();
            else if (!Begin()) Now = Step.Off;
        }

        // Whether the optimized build is of the game the last ordinary one was
        static bool Current => SessionState.GetInt(BuiltKey, -1) == PurrBuild.Serial && File.Exists(Path.Combine(Folder, PurrLibrary.LibraryName));

        // ---- What PurrBuild tells it ----

        /// <summary>Unity enters Play: with this build only where the button asked for it.</summary>
        internal static void Entering()
        {
            if (Now == Step.Starting) Now = Step.Playing;
            else if (Now != Step.Off) Cancel();
        }

        /// <summary>Play's own build is made: this one too, waited for where a change came since. False refuses Play.</summary>
        internal static bool ForPlay()
        {
            if (!Playing) return true;
            if (!PurrBuild.AutomaticBuild())
            {
                Now = Step.Off;
                return true;
            }
            if (!Current && (process == null && !Begin() || !End()))
            {
                Now = Step.Off;
                return false;
            }
            PurrNative.Built(); // [Native] methods come from this build too
            return true;
        }

        /// <summary>Play was refused. `again`: only until Unity has compiled the game's C#.</summary>
        internal static void Refused(bool again)
        {
            Now = again && Playing ? Step.Preparing : Step.Off;
        }

        internal static void Ended()
        {
            if (Now != Step.Playing) return;
            Cancel();
            PurrNative.Built();
        }

        /// <summary>A build made while the game plays: optimized next, and the match takes that one. False where it plays the ordinary one.</summary>
        internal static bool Follow()
        {
            if (!Playing) return false;
            Stop();
            Begin();
            return true;
        }

        static void Taken()
        {
            PurrNative.Built();
            PurrMatchEdits.Built();
        }

        // ---- The build ----

        static bool Begin()
        {
            var purr = PurrSettings.Find(out var where);
            if (purr == null)
            {
                Failed(where);
                return false;
            }
            Directory.CreateDirectory(Folder);
            log = Path.Combine(Folder, $"build-{Guid.NewGuid():N}.log");
            var start = new ProcessStartInfo
            {
                FileName = purr,
                Arguments = $"unity Assets -o {Into} --assets Assets --messages json --dev -O3" + (PurrBuild.HoldsFiles ? " --batch" : ""),
                WorkingDirectory = PurrSettings.ProjectFolder,
                UseShellExecute = false,
                CreateNoWindow = true,
            };
            start.EnvironmentVariables.Remove(PurrConsensusRegistration.PublisherVariable);
            start.EnvironmentVariables["PURR_BUILD_LOG"] = log;
            try
            {
                process = PurrProcesses.Begin(start);
            }
            catch (Exception e)
            {
                process = null;
                Failed($"can't start {purr} ({where}): {e.Message}");
                return false;
            }
            buildingSerial = PurrBuild.Serial;
            started = EditorApplication.timeSinceStartup;
            nextReport = 0;
            Progressed = 0;
            task = Progress.Start(TaskName, "Optimizing the game", Progress.Options.Indefinite);
            return true;
        }

        // Waits for the build going on and says what went wrong with it
        static bool End()
        {
            var left = LimitSeconds - (EditorApplication.timeSinceStartup - started);
            var heard = new PurrOutput();
            int code;
            if (process.WaitForExit((int)(Math.Max(0, left) * 1000))) code = process.ExitCode;
            else
            {
                process.Kill();
                code = 1;
                heard.Error($"it was stopped after {LimitSeconds} seconds");
            }
            process.Dispose();
            process = null;
            code = PurrBuild.ReadBuildResult(log, code, heard);
            Done();
            heard.Ended("it", code);
            if (code == 0) SessionState.SetInt(BuiltKey, buildingSerial);
            else Failed(heard.Text(false));
            return code == 0;
        }

        // The game built already, unoptimized, so what fails here isn't the game's to fix before it can play
        static void Failed(string why)
        {
            var then = Application.isPlaying
                ? "The match keeps the last build. Stop, and press Unity's Play button to go on without optimization."
                : "Press Unity's Play button to play without optimization.";
            Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "{0}", $"purr: the optimized build failed. {then}\n{why}");
        }

        /// <summary>Ends a build going on: another follows, or nobody waits for it.</summary>
        internal static void Stop()
        {
            if (process == null) return;
            try
            {
                if (!process.HasExited) process.Kill();
                process.WaitForExit(2000); // It has its log open until then
            }
            catch (Exception)
            {
                // It ended meanwhile
            }
            process.Dispose();
            process = null;
            try
            {
                File.Delete(log);
                File.Delete(log + ".done");
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            Done();
        }

        static void Done()
        {
            if (task >= 0 && Progress.Exists(task)) Progress.Remove(task);
            task = -1;
        }

        static void Report()
        {
            if (EditorApplication.timeSinceStartup < nextReport) return;
            nextReport = EditorApplication.timeSinceStartup + 0.2;
            try
            {
                var at = PurrOutput.Latest(log);
                if (at != null && at.of > 0) Progressed = at.Fraction;
            }
            catch (IOException) { } // Not there yet, or being written
        }
    }
}
