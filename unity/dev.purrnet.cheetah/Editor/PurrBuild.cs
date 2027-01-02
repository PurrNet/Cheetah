using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using UnityEditor;
using UnityEngine;
using Debug = UnityEngine.Debug;
using PurrNet.Cheetah.Kept;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // One thing purr said of a build that needs fixing: where a double click on its Console entry goes (the project's
    // path of a file, or null for none, and its line and column there, 0 for the whole file), and what it's about.
    public struct PurrMessage
    {
        public string text;
        public bool error; // A warning otherwise
        public string file;
        public int line, column;
    }

    // Builds the game with `purr unity`: the project's simulated classes as Unity's compile lowered them
    // (Library/Purr/csharp, PurrCSharp), its prefabs and scenes, and its .purr files, into Library/Purr, which Play
    // loads. A build is one run of purr: started after the scripts compile and after a prefab, a
    // scene or a .purr file changes, while the editor goes on, and waited for before Play, which is refused while the
    // game has errors. What purr says needs fixing (PurrSaid) goes to the Console at the file and line it's about: for
    // Purr lowered from C#, the C# line that wrote it.
    //
    // While the game plays it is built the same way, and the match that plays takes the build in as it goes: the
    // embed loads the newer library between two frames and keeps the match where it can.
    // A build that fails leaves the match playing the last one, with its errors in the
    // Console; the C# purr writes of the game's types waits for Play's end, where Unity compiles it. A script that
    // changes while the game plays is lowered by PurrLive first, which says whether its change can go in.
    [InitializeOnLoad]
    public static class PurrBuild
    {
        // Kept through a script reload, in SessionState: what the last build was of, how it went, and what's owed
        const string BuiltKey = "PurrNet.Cheetah.Built";       // The stamp of what the last build was of
        const string ChangedKey = "PurrNet.Cheetah.Changed";   // A file of the game changed since a build started
        const string ErrorsKey = "PurrNet.Cheetah.Errors";     // The last build's errors, each as purr said it (PurrSaid.Keep)
        const string RefreshKey = "PurrNet.Cheetah.Refresh";   // purr wrote C# of the game Unity hasn't imported
        const string PlayKey = "PurrNet.Cheetah.Play";         // Play waits for that C# to compile
        const string StateKey = "PurrNet.Cheetah.BuildState";  // How the last build went, in a line
        const string HeldKey = "PurrNet.Cheetah.ScriptsHeld";  // Unity's script reload is held, by this, until Play ends
        const string SaidKey = "PurrNet.Cheetah.Said";         // What a clear of the Console takes of the last build's: its warnings, as purr said them
        const string ClearedKey = "PurrNet.Cheetah.SaidCleared"; // Unity cleared the Console of them as a compile began
        const string RunningPidKey = "PurrNet.Cheetah.RunningPid";
        const string RunningLogKey = "PurrNet.Cheetah.RunningLog";
        const string RunningStampKey = "PurrNet.Cheetah.RunningStamp";
        const string RunningGeneratedKey = "PurrNet.Cheetah.RunningGenerated";
        const string RunningWantedKey = "PurrNet.Cheetah.RunningWanted";
        const string RunningStartedKey = "PurrNet.Cheetah.RunningStarted";
        const string SerialKey = "PurrNet.Cheetah.BuildSerial"; // How many builds have succeeded
        const string AssetsDirtyKey = "PurrNet.Cheetah.AssetsDirty";
        const string TaskName = "PurrNet Cheetah";

        // A build that takes longer is ended and said to have failed: purr's first build of a project compiles the
        // engine's C, which is the long one
        const int LimitSeconds = 600;

        static Process process;
        static bool adopted; // `process` was started before the scripts loaded again, and found by its id
        static string runningLog;    // Log file of the build going on (non-null while a build is active, even across reloads)
        static string building;      // The stamp of what the build going on is of
        static string generatedBefore;
        static string wantedBefore;
        static bool due;             // Something may have changed: looked at when the editor is at rest
        static double dueAt;
        static int task = -1;
        static double nextReport;
        static long reportedBytes;
        static readonly List<PurrMessage> messages = new List<PurrMessage>();
        static bool leavingPlay;     // Play is ending: what changed is built once it has
        static bool compileFailed;   // Unity's current compile had at least one C# error
        static bool repaired;        // The last build refused files that lacked components, which have them now: another is owed

        static PurrBuild()
        {
            // An asset import worker is a Unity process of its own, which loads this too: the editor builds, not it
            if (AssetDatabase.IsAssetImportWorkerProcess()) return;
            if (PurrLibrary.IsVirtualPlayer)
            {
                EditorApplication.update += FollowMain;
                EditorApplication.playModeStateChanged += WaitForMain;
                return;
            }
            foreach (var item in Progress.EnumerateItems())
            {
                if (item.name == TaskName) Progress.Remove(item.id); // One a script reload left
            }
            // Let a build that is going on survive the domain reload instead of blocking Unity's reload:
            // the new domain adopts it via SessionState.
            AssemblyReloadEvents.beforeAssemblyReload += Detach;
            EditorApplication.quitting += Kill;
            WatchLibraries();
            EditorApplication.update += Update;
            EditorApplication.playModeStateChanged += BeforePlay;
            // A compile that loads nothing afterwards (the scripts' reload is put off while the game plays, by
            // Unity's own setting) still wrote the game's C# as the simulation runs it
            UnityEditor.Compilation.CompilationPipeline.compilationStarted += _ =>
            {
                PurrCSharp.Compiling = true;
                compileFailed = false;
                CompileBegan();
            };
            UnityEditor.Compilation.CompilationPipeline.assemblyCompilationFinished += (_, compilerMessages) =>
            {
                if (compileFailed || compilerMessages == null) return;
                foreach (var m in compilerMessages)
                {
                    if (m.type == UnityEditor.Compilation.CompilerMessageType.Error)
                    {
                        compileFailed = true;
                        break;
                    }
                }
            };
            UnityEditor.Compilation.CompilationPipeline.compilationFinished += _ =>
            {
                PurrCSharp.Compiling = false;
                // What Unity took from its cache was lowered some other time: put where the build and a match look
                var whole = compileFailed || PurrCSharp.TakeKept().Length == 0;
                Changed(false);
                // Outside Play, start purr now so it compiles in parallel with Unity's 1.5-3 s domain reload
                // instead of waiting until after the scripts finish loading. Where a scene has to be opened for what it
                // exports (PurrMeshes), both wait for the load: a tile's script says its collider as its scene opens,
                // and what's loaded here is still the last compile's.
                if (!EditorApplication.isPlayingOrWillChangePlaymode && !BuildPipeline.isBuildingPlayer
                    && !compileFailed && !EditorUtility.scriptCompilationFailed
                    && PurrSettings.instance.buildWhileEditing && !Building
                    && whole && PurrCSharp.HasProjectCode
                    && !PurrToolchain.Coming() && Stale()
                    && !(SessionState.GetBool(AssetsDirtyKey, true) && PurrMeshes.SceneChanged()))
                {
                    Start(exportAssets: false);
                }
                // (after Unity's own messages of the compile; where the scripts load first, their load says it, below)
                if (SessionState.GetBool(ClearedKey, false)) EditorApplication.delayCall += SayAgain;
            };
            if (SessionState.GetBool(ClearedKey, false)) EditorApplication.delayCall += SayAgain;
            Adopt();
            // The scripts were compiled, or the editor opened: either may have changed what the game is
            due = true;
            OweRepair(); // What the scripts just loaded require may be what it was refused for
            // A hold that outlived its Play (the editor's scripts were loaded again some way this doesn't know of)
            if (!EditorApplication.isPlayingOrWillChangePlaymode) LetScriptsLoad();
            // ...and C# lowered for a match by an editor that ended while it played
            PurrLive.Recover();
        }

        // While a match plays, Unity's load of changed scripts waits for Play's end (PurrSettings.holdScriptsWhilePlaying):
        // loading them while playing ends the match, as the runner's objects are disabled and its game let go of. Unity
        // compiles nothing either while they are held (seen on Unity 6), so PurrLive lowers the simulation's side of a
        // change, which is built and taken in; what plain C# is goes with the reload, when Play ends. Unity's own count
        // of holds is kept even: one hold, one release.
        static void HoldScripts()
        {
            if (SessionState.GetBool(HeldKey, false) || !PurrSettings.instance.holdScriptsWhilePlaying || PurrRunner.current == null) return;
            SessionState.SetBool(HeldKey, true);
            EditorApplication.LockReloadAssemblies();
        }

        static void LetScriptsLoad()
        {
            if (!SessionState.GetBool(HeldKey, false)) return;
            SessionState.SetBool(HeldKey, false);
            EditorApplication.UnlockReloadAssemblies();
        }

        /// <summary>Whether changed scripts wait until Play ends to load, because a match is running.</summary>
        public static bool ScriptsHeld => SessionState.GetBool(HeldKey, false);

        // What Unity does with a script that changes while the game plays, as its user set it (Preferences > General >
        // Script Changes While Playing): 0 compiles and loads them while playing, 1 when Play ends, 2 ends Play first.
        // Read, never written: the preference is the editor's user's.
        internal static int ScriptsWhilePlaying => EditorPrefs.GetInt("ScriptCompilationDuringPlay", 0);
        const int AfterPlay = 1, EndsPlay = 2;

        // Whether a script that changes now is Unity's only once Play ends: as its user set it, or as it is held (HoldScripts)
        internal static bool ScriptsCompileAfterPlay => ScriptsWhilePlaying == AfterPlay || ScriptsHeld && ScriptsWhilePlaying != EndsPlay;

        // Whether a build in Play has Unity's own compile to wait for. Unity 7 begins one it was told to leave for
        // Play's end at once, and says it finished only then. What it lowers goes beside the match's (PurrLiveHold).
        static bool PlayWaitsForUnity => PurrCSharp.Compiling && !ScriptsCompileAfterPlay;

        /// <summary>Whether the generated C# changed during Play and waits until Play ends to compile.</summary>
        public static bool GeneratedWaits => SessionState.GetBool(RefreshKey, false);

        /// <summary>Whether the last build failed. Play is blocked until its errors are fixed.</summary>
        public static bool HasErrors => SessionState.GetString(ErrorsKey, "").Length > 0;

        /// <summary>Whether a build is running.</summary>
        public static bool Building => runningLog != null;

        /// <summary>How many builds have finished since the scripts loaded.</summary>
        public static int Builds { get; private set; }

        /// <summary>A number of its own for each build that succeeded, kept through script reloads.</summary>
        internal static int Serial => SessionState.GetInt(SerialKey, 0);

        // Whether a build holds the project to the files of the Inspector's listeners it has (--batch)
        internal static bool HoldsFiles => Application.isBatchMode && !AsEditor;

        // A test's batch run that builds as the editor does: the files of the Inspector's listeners are written again
        // where they are out of date, not held to (no --batch)
        internal static bool AsEditor
        {
            get => SessionState.GetBool(AsEditorKey, false);
            set => SessionState.SetBool(AsEditorKey, value);
        }

        const string AsEditorKey = "PurrNet.Cheetah.BuildAsEditor"; // Kept as a test's scripts load again

        /// <summary>The errors and warnings of the last build since the scripts loaded.</summary>
        public static IReadOnlyList<PurrMessage> Messages => messages;

        public static string Describe()
        {
            if (PurrLibrary.IsVirtualPlayer) return "the main editor's";
            if (Building) return "building the game";
            return PurrUpdate.Unloaded is string version ? Waits(version) : SessionState.GetString(StateKey, "not built yet");
        }

        static string Waits(string version) => $"PurrNet Cheetah {version} loads once every script compiles. Fix the script errors in the Console";

        /// <summary>Queues a new build because the game's files changed.</summary>
        public static void Changed()
        {
            Changed(true);
        }

        // `files`: a file of the project's changed, which only Unity says (PurrChanges); otherwise what the build is
        // of may have, and the stamp says whether it did
        internal static void Changed(bool files)
        {
            if (files) SessionState.SetBool(ChangedKey, true);
            due = true;
            dueAt = EditorApplication.timeSinceStartup;
        }

        // Called right after PurrLive finishes lowering a script in Play: PurrLive already waited for edits to settle,
        // so start the purr build immediately without waiting through a second debounce.
        internal static void ChangedNow()
        {
            due = true;
            dueAt = 0;
            if (!Building && EditorApplication.isPlaying && !leavingPlay && PurrSettings.instance.buildWhilePlaying
                && !EditorApplication.isUpdating && !PlayWaitsForUnity && !PurrToolchain.Coming() && !PurrLive.Compiling)
            {
                due = false;
                if (AutomaticBuild() && NeedsBuild() && PurrLive.Fits()) Start(exportAssets: false);
            }
        }

        internal static void MarkAssetsDirty()
        {
            SessionState.SetBool(AssetsDirtyKey, true);
        }

        /// <summary>
        /// Builds the game and waits for it. Returns false if it has errors, which are in the Console.
        /// </summary>
        public static bool Now()
        {
            if (PurrLibrary.IsVirtualPlayer)
            {
                WaitForMain();
                return File.Exists(Path.Combine(PurrLibrary.BuildFolder, PurrLibrary.LibraryName));
            }
            PurrToolchain.Wait(); // The package's own purr, where it is still being fetched (PurrToolchain)
            Finish(true);
            PurrUnsaved.Write(); // The scenes as the editor shows them (PurrUnsaved)
            if (Start()) Finish(deferIfOwed: true);
            BuildOwed();
            TakeGenerated();
            return !HasErrors;
        }

        /// <summary>
        /// Builds the game in batch mode (-executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch). Exits with code 1
        /// if it has errors.
        /// </summary>
        public static void Batch()
        {
            if (!Now()) EditorApplication.Exit(1);
        }

        // ---- A virtual player of Multiplayer Play Mode's, which plays the main editor's build and makes none ----

        // The process that builds the project now, for the virtual players to wait for: its number, while it runs
        static string RunningFile => Path.Combine(PurrLibrary.BuildFolder, "building");

        static void Running(int pid)
        {
            try
            {
                if (pid != 0) File.WriteAllText(RunningFile, pid.ToString());
                else File.Delete(RunningFile);
            }
            catch (IOException) { } // A virtual player reads it: it then finds the process ended
            catch (UnauthorizedAccessException) { }
        }

        static void WaitForMain(PlayModeStateChange change)
        {
            if (change != PlayModeStateChange.ExitingEditMode) return;
            WaitForMain();
            PurrNative.Built(); // The main editor may have built since the last Play here
            mainTaken = 0;
        }

        // Play starts here as it does in the main editor, which may be building for it. One it starts later is taken in
        // by the match as any build made while it plays.
        static void WaitForMain()
        {
            try
            {
                if (!File.Exists(RunningFile) || !int.TryParse(File.ReadAllText(RunningFile), out var pid)) return;
                using var builds = Process.GetProcessById(pid);
                // A number an editor that was ended left there may be another program's since
                if (builds.ProcessName.StartsWith("purr", StringComparison.OrdinalIgnoreCase)) builds.WaitForExit(LimitSeconds * 1000);
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
            catch (ArgumentException) { } // It ended
            catch (InvalidOperationException) { }
            catch (System.ComponentModel.Win32Exception) { }
        }

        static int mainTaken;

        static void FollowMain()
        {
            if (!EditorApplication.isPlaying) return;
            if (!PurrMatchEdits.KeepsMap) FollowMap();
            FollowRunner();
            var runner = PurrRunner.current;
            if (ReferenceEquals(runner, null) || runner.buildsTaken == mainTaken) return;
            mainTaken = runner.buildsTaken;
            PurrNative.Built();
        }

        static double mapLookedAt;
        static long mapWritten;

        // While the game plays, whether a build wrote its prefabs and scenes again (the editor's own, or purr run
        // by hand): the runner reads them again then. Looked at here, a few times a second between frames, and not
        // from the runner's frame, which asks about no file.
        static void FollowMap()
        {
            if (EditorApplication.timeSinceStartup - mapLookedAt < 0.25) return;
            mapLookedAt = EditorApplication.timeSinceStartup;
            var written = File.GetLastWriteTimeUtc(Path.Combine(PurrLibrary.PlayFolder, "unity.json")).Ticks;
            if (written == mapWritten) return;
            mapWritten = written;
            PurrRunner.MapSerial++;
        }

        // Unity may wait for focus before importing an external save. Let the usual build debounce
        // run while the programmer stays in the IDE. Only the editor thread may touch Unity's API.
        static readonly Dictionary<string, PurrFolderWatch> libraries = new Dictionary<string, PurrFolderWatch>();
        static readonly List<string> missingLibraries = new List<string>();
        static double retryLibrariesAt;
        static int libraryChanged;
        static readonly string assetsRoot = Application.dataPath.TrimEnd('/') + "/";
        static volatile string savedSource;
        // What the last build read (PurrRead), for an editor started since; and of that purr's packages' folders and what's
        // outside Assets, as Unity tells of the rest itself, its own packages' prefabs too
        const string ReadsFile = "Library/Purr/reads.json";
        static volatile PurrRead[] packageReads = Array.Empty<PurrRead>();

        static void KeepReads(PurrRead[] reads)
        {
            if (reads == null) return;
            var text = JsonUtility.ToJson(new PurrSaid { reads = reads });
            var path = Path.Combine(PurrSettings.ProjectFolder, ReadsFile);
            try
            {
                if (!File.Exists(path) || File.ReadAllText(path) != text) File.WriteAllText(path, text);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
            {
                Debug.LogWarning($"Purr: can't write {ReadsFile} ({e.Message}), so a change in a package outside Assets isn't seen after the editor restarts. Check that the project's Library folder can be written to.");
            }
            Follow(reads);
        }

        static void Follow(PurrRead[] reads)
        {
            var project = PurrSettings.ProjectFolder.Replace('\\', '/').TrimEnd('/') + "/";
            var assets = assetsRoot.TrimEnd('/');
            bool In(PurrRead read, string folder) => read.file.StartsWith(folder, StringComparison.OrdinalIgnoreCase);
            packageReads = Array.FindAll(reads, read => !string.IsNullOrEmpty(read.file) && !read.Assets
                && !string.Equals(read.file.TrimEnd('/'), assets, StringComparison.OrdinalIgnoreCase)
                && !In(read, project + "Library/") && (read.Folder || !In(read, assetsRoot) && !In(read, project + "ProjectSettings/")));
        }

        static void WatchLibraries()
        {
            try
            {
                var kept = Path.Combine(PurrSettings.ProjectFolder, ReadsFile);
                if (File.Exists(kept)) Follow(JsonUtility.FromJson<PurrSaid>(File.ReadAllText(kept)).reads ?? Array.Empty<PurrRead>());
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException)
            {
                // Cut short by an editor that ended as it wrote it: the next build says them again
            }
            RefreshWatches();
            AssemblyReloadEvents.beforeAssemblyReload += StopWatching;
            EditorApplication.quitting += StopWatching;
        }

        // purr resolves the graph, including transitive dependencies outside Assets. Update the
        // watches even on a failed check so saving the fix wakes the editor up again.
        static void RefreshWatches()
        {
            var assets = assetsRoot;
            var roots = new HashSet<string> { assets };
            foreach (var read in packageReads)
            {
                var root = (read.Folder ? read.file : read.file.Substring(0, read.file.LastIndexOf('/') + 1)).TrimEnd('/') + "/";
                var watched = false;
                foreach (var other in roots) watched |= root.StartsWith(other, StringComparison.OrdinalIgnoreCase);
                if (!watched) roots.Add(root);
            }

            missingLibraries.Clear();
            foreach (var dir in roots)
                if (dir != assets && !Directory.Exists(dir)) missingLibraries.Add(dir);
            roots.ExceptWith(missingLibraries);
            var stale = new List<string>();
            foreach (var item in libraries)
                if (!roots.Contains(item.Key)) stale.Add(item.Key);
            foreach (var dir in stale)
            {
                libraries[dir].Dispose();
                libraries.Remove(dir);
            }
            foreach (var dir in roots)
            {
                if (libraries.ContainsKey(dir)) continue;
                try
                {
                    libraries.Add(dir, new PurrFolderWatch(dir, LibraryChanged, WatchFailed));
                }
                catch (Exception e) when (e is IOException || e is NotSupportedException || e is UnauthorizedAccessException || e is ArgumentException)
                {
                    if (dir != assets)
                        Debug.LogWarning($"Purr: can't watch {dir} for package changes ({e.Message}). Use Build now after editing it.");
                }
            }
        }

        static void StopWatching()
        {
            foreach (var watcher in libraries.Values) watcher.Dispose();
            libraries.Clear();
        }

        // A cold build creates Assets/.purr. Watchers can report the directory
        // itself as a write, and a delete or rename has no attributes to inspect.
        internal static bool BuildCache(string path)
        {
            path = path.Replace('\\', '/');
            return path.Equals(".purr", StringComparison.OrdinalIgnoreCase)
                || path.StartsWith(".purr/", StringComparison.OrdinalIgnoreCase)
                || path.EndsWith("/.purr", StringComparison.OrdinalIgnoreCase)
                || path.IndexOf("/.purr/", StringComparison.OrdinalIgnoreCase) >= 0;
        }

        internal static bool LibrarySource(string path) => path != null &&
            (path.EndsWith(".purr", StringComparison.OrdinalIgnoreCase) ||
             string.Equals(Path.GetFileName(path), "purr.packages", StringComparison.OrdinalIgnoreCase)) && !BuildCache(path);

        // Whether purr reads the file: `name` is its path in the folder that's watched. Also a package's C and assets,
        // wherever the package is. Of a folder that's gone (it ends with '/'), whether it may have read one of its files
        static bool Reads(string name, string path)
        {
            if (name == null || BuildCache(name)) return false;
            path = path.Replace('\\', '/');
            return LibrarySource(name) || Array.Exists(packageReads, read => path.EndsWith("/", StringComparison.Ordinal) ? read.In(path) : read.Has(path));
        }

        static void LibraryChanged(string name, string path, bool gone)
        {
            // A new .purr file saved from the IDE may not be in Unity's asset index yet.
            if (!gone && LibrarySource(name) && path.Replace('\\', '/').StartsWith(assetsRoot, StringComparison.OrdinalIgnoreCase))
                savedSource = path;
            if (Reads(name, path)) System.Threading.Interlocked.CompareExchange(ref libraryChanged, 1, 0);
        }

        // A buffer overflow drops an unknown set of edits. Invalidate once and reattach the watchers.
        static void WatchFailed()
        {
            System.Threading.Interlocked.Exchange(ref libraryChanged, 2);
        }

        internal static void FinishBackground() =>
            Finish(deferIfOwed: !EditorApplication.isPlaying && PurrSettings.instance.buildWhileEditing);

        static void Update()
        {
            foreach (var watch in libraries.Values) watch.Look();
            var changed = System.Threading.Interlocked.Exchange(ref libraryChanged, 0);
            if (changed == 2)
            {
                StopWatching();
                RefreshWatches();
            }
            // A manifest may arrive before the referenced checkout. Only poll these absent roots.
            if (missingLibraries.Count > 0 && EditorApplication.timeSinceStartup >= retryLibrariesAt)
            {
                retryLibrariesAt = EditorApplication.timeSinceStartup + 1;
                if (missingLibraries.Exists(Directory.Exists))
                {
                    RefreshWatches();
                    changed = 1;
                }
            }
            if (changed != 0)
            {
                // A save with the IDE focused can come before Unity sees the new source.
                savedGame = null;
                Changed();
            }
            if (EditorApplication.isPlaying)
            {
                if (!PurrMatchEdits.KeepsMap) FollowMap(); // With others in the match, it keeps the layout and scenes it has
                if (!leavingPlay)
                {
                    HoldScripts();
                    FollowRunner();
                }
            }
            if (Building)
            {
                // While editing, publish the follow-up build's diagnostics if we just exported new assets.
                // In Play the running match can take each build, and the next build may be held.
                if (BuildDone() || ElapsedSeconds() > LimitSeconds)
                    FinishBackground();
                else
                {
                    if (!EditorApplication.isUpdating) LetWrite();
                    ReportBuild();
                }
                return;
            }
            if (PurrUpdate.Updating) return; // The package's folder is about to go
            // While the game plays, Unity says it compiles (isCompiling) from a script's change until the scripts are
            // loaded, which is Play's end where they wait for it: asked there is whether its compile goes on now
            if (EditorApplication.isUpdating || (EditorApplication.isPlaying ? PlayWaitsForUnity : EditorApplication.isCompiling)) return;
            // The package is another version whose C# is the same: Unity compiles nothing for it, and would load nothing
            if (PurrUpdate.Unloaded != null && !EditorUtility.scriptCompilationFailed && !EditorApplication.isPlayingOrWillChangePlaymode)
            {
                EditorUtility.RequestScriptReload();
                return;
            }
            // The package's own purr isn't here yet: it is fetched, begun here where the scripts have only just
            // loaded, and what is owed is built when it is here, which it says (Changed). Nothing is an error meanwhile.
            if (PurrToolchain.Coming()) return;
            if (EditorApplication.isPlaying)
            {
                // The game plays: what changed is built as it would be outside Play, and the match takes the build
                // in. Nothing else is done here until Play ends: the C# purr wrote is Unity's to compile then.
                if (leavingPlay || !PurrSettings.instance.buildWhilePlaying) return;
                // A script that changed is lowered first (PurrLive), where Unity leaves its compile for Play's end
                if (PurrLive.Update()) return;
                if (!due || EditorApplication.timeSinceStartup - dueAt < 0.05) return;
                due = false;
                // ...and nothing is built of C# that changed more than the loaded scripts can go on with
                if (AutomaticBuild() && NeedsBuild() && PurrLive.Fits()) Start();
                return;
            }
            if (EditorApplication.isPlayingOrWillChangePlaymode) return;
            PurrScenarios.Prepare();
            if (PurrScenarios.Stopping) return;
            if (SessionState.GetBool(RefreshKey, false))
            {
                TakeGenerated();
                return;
            }
            if (SessionState.GetBool(PlayKey, false))
            {
                // The C# of the game is compiled: Play, which waited for it
                SessionState.EraseBool(PlayKey);
                if (!PurrScenarios.Again()) EditorApplication.isPlaying = true;
                return;
            }
            if (!due || EditorApplication.timeSinceStartup - dueAt < 0.1) return;
            due = false;
            if (!PurrSettings.instance.buildWhileEditing || !AutomaticBuild()) return;
            Unsaved();
            if (NeedsBuild()) Start();
        }

        // The copies of the scenes the editor shows with changes it hasn't saved, written for the build to read
        // (PurrUnsaved): a build is owed where they changed
        internal static void Unsaved()
        {
            if (PurrUnsaved.Write())
            {
                SessionState.SetBool(ChangedKey, true);
                SessionState.SetBool(AssetsDirtyKey, true);
            }
        }

        // Unity imports the C# purr wrote of the game (Packages/dev.purrnet.cheetah.generated), and compiles it
        static void TakeGenerated()
        {
            if (!SessionState.GetBool(RefreshKey, false)) return;
            SessionState.EraseBool(RefreshKey);
            // The package is new to the project the first time; and where the scripts' last compile failed, Unity's
            // compile of the folder purr wrote again ends only once the packages are resolved, while the scripts' load
            // is held (GeneratedTests), so the package's editor knows the folder compiles again
            if (EditorUtility.scriptCompilationFailed
                || UnityEditor.PackageManager.PackageInfo.FindForAssetPath("Packages/dev.purrnet.cheetah.generated/package.json") == null)
                UnityEditor.PackageManager.Client.Resolve();
            AssetDatabase.Refresh();
        }

        // Play runs the game as the project is now: a build going on is waited for, one that's owed is made, and Play
        // is refused while the game has errors, as for a script's. C# purr wrote of the game is compiled first, and
        // Play starts after.
        static void BeforePlay(PlayModeStateChange change)
        {
            if (change == PlayModeStateChange.ExitingPlayMode)
            {
                leavingPlay = true;
                PurrLive.End();
                LetScriptsLoad();
            }
            if (change == PlayModeStateChange.EnteredEditMode)
            {
                leavingPlay = false;
                LetScriptsLoad();
                followed = null;
                PurrOptimizedPlay.Ended();
                OweRepair();
                due = true; // What changed while it played and wasn't built
                dueAt = EditorApplication.timeSinceStartup;
            }
            if (change != PlayModeStateChange.ExitingEditMode) return;
            PurrOptimizedPlay.Entering();
            ForPlay();
            if (HasErrors)
            {
                PurrOptimizedPlay.Refused(false);
                EditorApplication.isPlaying = false;
                Refuse();
                return;
            }
            PurrPlayerBuild.SayProfileScenes();
            // A batch run has Play as it asks: its game was built, and its C# compiled, by the run before it
            if (!SessionState.GetBool(RefreshKey, false) || (Application.isBatchMode && !AsEditor))
            {
                if (!PurrLocalServer.ForPlay()) // The dedicated server the runner starts, of the same game
                {
                    PurrOptimizedPlay.Refused(false);
                    EditorApplication.isPlaying = false;
                    PurrScenarios.Stop(false);
                    foreach (SceneView view in SceneView.sceneViews) view.ShowNotification(new GUIContent("The dedicated server couldn't be built. See the Console."));
                    if (Application.isBatchMode && !AsEditor) EditorApplication.Exit(1);
                    return;
                }
                if (PurrOptimizedPlay.ForPlay()) return;
                EditorApplication.isPlaying = false;
                PurrScenarios.Stop(false);
                if (Application.isBatchMode) EditorApplication.Exit(1);
                return;
            }
            EditorApplication.isPlaying = false;
            if (PurrOptimizedPlay.Playing) PurrOptimizedPlay.Refused(true); // It starts Play again itself
            else StartAgain();
        }

        // Play, or the scenario that pressed it, once Unity has compiled the C# purr wrote of the game (Update)
        static void StartAgain()
        {
            PurrScenarios.Stop(true);
            SessionState.SetBool(PlayKey, true);
        }

        // Play was pressed on a game with errors: they are said again, and a scenario that pressed it is stopped
        static void Refuse()
        {
            PurrScenarios.Stop(false);
            Say(PurrSaid.Kept(SessionState.GetString(ErrorsKey, "")), true);
            foreach (SceneView view in SceneView.sceneViews) view.ShowNotification(new GUIContent("Fix the game's errors before Play. See the Console."));
            // Nobody can fix them in a batch run (tests), which would wait for Play forever: it fails
            if (Application.isBatchMode && !AsEditor) EditorApplication.Exit(1);
        }

        // A Play Mode Scenario has started, which presses Play once its instances run: what Play makes is made now
        // (PurrScenarios)
        internal static void ForScenario()
        {
            ForPlay();
            if (HasErrors) Refuse();
            else if (SessionState.GetBool(RefreshKey, false)) StartAgain();
        }

        // The build Play makes before it starts, of the project as the editor shows it: its scenes' changes that
        // aren't saved too (PurrUnsaved), and a prefab's in Prefab Mode said. A build going on of what has changed
        // since is waited for, and one that's owed made.
        internal static void ForPlay()
        {
            if (!Building && !AutomaticBuild()) return;
            // The package's own purr is waited for where it is still being fetched, so that Play plays or says why
            // not: where it can't be fetched, the build below says so and Play is refused
            PurrToolchain.Wait();
            Unsaved();
            PurrUnsaved.SayPrefabMode();
            Finish(Outdated, deferIfOwed: true);
            if (Stale() && Start()) Finish(deferIfOwed: true);
            BuildOwed();
        }

        // Unity colliders are scenery in a match, but installing the package in an existing project
        // doesn't make it a match. Most games take just the lowered C# check. A scene-only project
        // can also start a game, even if its first scene is a menu. Ask Unity's dependency index,
        // without loading those assets or reading their YAML. Build now and Batch remain explicit.
        static bool? savedGame;
        static readonly HashSet<string> changedAssets = new HashSet<string>();

        internal static void AssetsChanged(string[] imported, string[] moved)
        {
            // (a package's prefab can make a game of any of the project's that have it)
            if (savedGame != false || Array.Exists(imported, Packaged) || Array.Exists(moved, Packaged))
            {
                savedGame = null;
                return;
            }
            // While there's no game, only a new or changed asset can introduce one.
            foreach (var path in imported) changedAssets.Add(path);
            foreach (var path in moved) changedAssets.Add(path);
        }

        // Whether an asset is in one of the project's packages, other than this one and the one a build writes
        internal static bool Packaged(string path) => path.StartsWith("Packages/", StringComparison.Ordinal)
            && !path.StartsWith("Packages/dev.purrnet.cheetah/", StringComparison.Ordinal)
            && !path.StartsWith("Packages/dev.purrnet.cheetah.generated/", StringComparison.Ordinal);

        static bool UsesCheetah(IEnumerable<string> paths)
        {
            var assets = new List<string>();
            foreach (var path in paths)
            {
                if (!path.StartsWith("Assets/", StringComparison.Ordinal)) continue;
                if (LibrarySource(path) || path.EndsWith(".tprefab", StringComparison.OrdinalIgnoreCase)
                    || path.EndsWith(".purrgraph", StringComparison.OrdinalIgnoreCase)) return true;
                if (path.EndsWith(".prefab", StringComparison.OrdinalIgnoreCase)
                    || path.EndsWith(".unity", StringComparison.OrdinalIgnoreCase)) assets.Add(path);
            }
            // ...and the packages' prefabs they have, and those that these have
            var packaged = new HashSet<string>();
            while (assets.Count > 0)
            {
                var named = AssetDatabase.GetDependencies(assets.ToArray(), false);
                assets.Clear();
                foreach (var path in named)
                {
                    if (path.StartsWith("Packages/dev.purrnet.cheetah/Runtime/", StringComparison.Ordinal)
                        || path.StartsWith("Packages/dev.purrnet.cheetah.generated/", StringComparison.Ordinal)) return true;
                    if (Packaged(path) && path.EndsWith(".prefab", StringComparison.OrdinalIgnoreCase) && packaged.Add(path)) assets.Add(path);
                }
            }
            return false;
        }

        internal static bool HasSavedGame()
        {
            if (!savedGame.HasValue) savedGame = UsesCheetah(AssetDatabase.GetAllAssetPaths());
            else if (!savedGame.Value && changedAssets.Count > 0) savedGame = UsesCheetah(changedAssets);
            changedAssets.Clear();
            return savedGame.Value;
        }

        internal static bool AutomaticBuild()
        {
            PurrCSharp.Settle();
            if (PurrCSharp.HasProjectCode || PurrGenerated.Fails || PurrRunner.current != null || File.Exists(savedSource))
            {
                savedGame = null;
                changedAssets.Clear();
                return true;
            }
            if (HasSavedGame() || PurrUnsaved.HasSimulation()) return true;
            // The last simulated source may have been deleted to fix a broken build.
            if (HasErrors || SessionState.GetString(SaidKey, "").Length != 0)
            {
                SessionState.EraseString(ErrorsKey);
                SessionState.EraseString(StateKey);
                Say(new List<PurrSaid>(), false);
            }
            return false;
        }

        // The builds a build asked for: with the meshes and animators it named that weren't exported (PurrMeshes), and
        // of the files it refused that have the components they lacked now (Repair, which ends: each adds some)
        static void BuildOwed()
        {
            for (int pass = 0; (repaired || (pass < 3 && PurrMeshes.Owed)) && Start(); pass++) Finish(deferIfOwed: pass < 2);
        }

        static bool RefusedForLack(PurrSaid said) => said.Error && PurrRequirements.Answers(said.text);

        // Whether a build that said `messages` refused prefabs or scenes for components their simulated classes require,
        // and they have them now (PurrRequirements.Add): the game is built again, and this build's errors aren't said.
        // A batch run holds the project to the files it has, and the files are left alone while the game plays.
        static bool Repair(List<PurrSaid> messages)
        {
            if ((Application.isBatchMode && !AsEditor) || EditorApplication.isPlaying || !messages.Exists(RefusedForLack)) return false;
            if (EditorApplication.isUpdating)
            {
                Changed(true); // Asked again once Unity is at rest: no file is saved while it imports
                return false;
            }
            // (a compile going on or owed stops nothing: what its scripts require is looked at as they load, OweRepair)
            if (PurrRequirements.Add() == 0) return false;
            Unsaved();
            MarkAssetsDirty();
            Changed(true);
            return true;
        }

        // The last build refused files for what they lack, where none could be given it: another is owed, which can
        static void OweRepair()
        {
            if ((Application.isBatchMode && !AsEditor) || EditorApplication.isPlayingOrWillChangePlaymode) return;
            if (PurrSaid.Kept(SessionState.GetString(ErrorsKey, "")).Exists(RefusedForLack)) SessionState.SetBool(ChangedKey, true);
        }

        // The project's settings purr reads (compiler/cli/unity_physics.inc, unity_physics2d.inc, unity_input.inc,
        // unity_match.inc and unity_assets.c), which Unity imports nothing for as they change
        static readonly string[] settingsRead = { "DynamicsManager", "Physics2DSettings", "TagManager", "InputManager", "EditorBuildSettings", "PurrCheetahMatch" };

        // What a build is of, in a few bytes: purr itself, the project's settings, and what the compile wrote of the
        // game's C# (by what it says, so a compile that writes the same again is no change). The project's own files
        // (prefabs, scenes, .purr) are Unity's to say the changes of (PurrChanges).
        static string Stamp()
        {
            var text = new StringBuilder();
            var purr = PurrSettings.Find(out _);
            if (purr == null) text.Append("no purr\n");
            else
            {
                var info = new FileInfo(purr);
                text.Append(purr).Append('|').Append(info.Length).Append('|').Append(info.LastWriteTimeUtc.Ticks).Append('\n');
            }
            foreach (var name in settingsRead)
            {
                var file = Path.Combine(PurrSettings.ProjectFolder, "ProjectSettings", name + ".asset");
                if (!File.Exists(file)) continue;
                try
                {
                    text.Append(name).Append('|').Append(Hash128.Compute(File.ReadAllBytes(file)).ToString()).Append('\n');
                }
                catch (IOException)
                {
                    text.Append(name).Append("|being written\n");
                }
            }
            var folder = Path.Combine(PurrSettings.ProjectFolder, PurrCSharp.Folder);
            if (Directory.Exists(folder))
            {
                var files = Directory.GetFiles(folder);
                Array.Sort(files, StringComparer.Ordinal);
                foreach (var file in files)
                {
                    // Where its lines came from, and which compile it is of: neither builds anything
                    if (file.EndsWith(".map", StringComparison.Ordinal) || file.EndsWith(Lowering.KeyEnd, StringComparison.Ordinal)) continue;
                    try
                    {
                        text.Append(Path.GetFileName(file)).Append('|').Append(Hash128.Compute(File.ReadAllBytes(file)).ToString()).Append('\n');
                    }
                    catch (IOException)
                    {
                        text.Append(Path.GetFileName(file)).Append("|being written\n");
                    }
                }
            }
            return Hash128.Compute(text.ToString()).ToString();
        }

        internal static bool Stale()
        {
            PurrCSharp.Settle();
            return NeedsBuild();
        }

        static bool NeedsBuild()
        {
            // The first build creates its own host. It cannot be an input to Stamp or
            // finishing that build would invalidate it. Still rebuild a lost output,
            // and keep a failed build's diagnostics until its inputs change.
            // The package was updated and its scripts aren't loaded: their load owes the build, with the new version's purr
            if (PurrUpdate.Unloaded != null) return false;
            return SessionState.GetBool(ChangedKey, false) || SessionState.GetString(BuiltKey, "") != Stamp()
                || (!HasErrors && !File.Exists(Path.Combine(PurrLibrary.BuildFolder, PurrLibrary.LibraryName)))
                // ...and for a tile or its sprite, which no file purr reads has: only its scenes' exports say they changed
                || (!EditorApplication.isPlaying && SessionState.GetBool(AssetsDirtyKey, false) && PurrMeshes.SceneChanged());
        }

        // The C# purr writes of the game, by its files' sizes and times: another after a build is Unity's to import.
        // So is a file of the Inspector's listeners it wrote beside a folder's simulated scripts (PurrListeners.g.cs),
        // which it lists in Library/Purr/listeners.txt: Unity compiles it into their assembly, and the next build
        // calls the listeners in the match.
        static string GeneratedStamp()
        {
            var text = new StringBuilder();
            var listed = Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr", "listeners.txt");
            if (File.Exists(listed))
            {
                var info = new FileInfo(listed);
                text.Append(listed).Append('|').Append(info.Length).Append('|').Append(info.LastWriteTimeUtc.Ticks).Append('\n');
            }
            var folder = Path.Combine(PurrSettings.ProjectFolder, "Packages", "dev.purrnet.cheetah.generated");
            if (!Directory.Exists(folder)) return text.ToString();
            var files = Directory.GetFiles(folder, "*", SearchOption.AllDirectories);
            Array.Sort(files, StringComparer.Ordinal);
            foreach (var file in files)
            {
                // Only files Unity compiles or resolves as a package need a refresh/compile
                if (!file.EndsWith(".cs", StringComparison.OrdinalIgnoreCase)
                    && !file.EndsWith(".asmdef", StringComparison.OrdinalIgnoreCase)
                    && !string.Equals(Path.GetFileName(file), "package.json", StringComparison.OrdinalIgnoreCase))
                    continue;
                var info = new FileInfo(file);
                text.Append(file).Append('|').Append(info.Length).Append('|').Append(info.LastWriteTimeUtc.Ticks).Append('\n');
            }
            return text.ToString();
        }

        static long startedTicks;

        static double ElapsedSeconds() => (DateTime.UtcNow.Ticks - startedTicks) / (double)TimeSpan.TicksPerSecond;

        // The file a build asks with before it writes the game's C# (Packages/dev.purrnet.cheetah.generated), and goes
        // on once it is gone. A script that appears while Unity refreshes its assets and loads the scripts within that,
        // as builds begin with its compile's end, is imported but left out of its assembly's until the editor starts
        // again. No refresh goes on where the editor's update runs, though a compile whose load is held may (isCompiling).
        static string AsksToWrite(string log) => log + ".asks";

        static void LetWrite()
        {
            try { File.Delete(AsksToWrite(runningLog)); }
            catch (IOException) { } // purr is just writing it: the next look removes it
            catch (UnauthorizedAccessException) { }
        }

        static bool BuildDone() => runningLog != null && (File.Exists(runningLog + ".done") || process == null || process.HasExited);

        // A task without reports looks stuck in Background Tasks. Report real output
        // from purr, even across a script reload. A silent process stays silent.
        static void ReportBuild()
        {
            var now = EditorApplication.timeSinceStartup;
            if (now < nextReport || task < 0) return;
            nextReport = now + 0.5;
            if (!Progress.Exists(task)) return;
            try
            {
                var log = new FileInfo(runningLog);
                if (!log.Exists || log.Length == reportedBytes) return;
                var at = PurrOutput.Latest(runningLog);
                if (at != null) Progress.Report(task, at.Fraction, at.Step);
                reportedBytes = log.Length;
            }
            catch (IOException) { } // Finish still reads the complete log.
            catch (UnauthorizedAccessException) { }
        }

        static string WantedStamp()
        {
            var path = Path.Combine(PurrLibrary.BuildFolder, "meshes", "wanted.txt");
            if (!File.Exists(path)) return "";
            var info = new FileInfo(path);
            return info.Length + "|" + info.LastWriteTimeUtc.Ticks;
        }

        static void ClearRunningState()
        {
            Running(0);
            SessionState.EraseInt(RunningPidKey);
            SessionState.EraseString(RunningLogKey);
            SessionState.EraseString(RunningStampKey);
            SessionState.EraseString(RunningGeneratedKey);
            SessionState.EraseString(RunningWantedKey);
            SessionState.EraseString(RunningStartedKey);
        }

        // Before a domain reload: let purr keep running in the OS and hand its log/PID to the next domain via SessionState.
        static void Detach()
        {
            if (process != null)
            {
                process.Dispose();
                process = null;
            }
        }

        // After a domain reload: adopt a purr build that was started before the reload (including one that already finished).
        static void Adopt()
        {
            var log = SessionState.GetString(RunningLogKey, "");
            if (string.IsNullOrEmpty(log)) return;
            runningLog = log;
            building = SessionState.GetString(RunningStampKey, "");
            generatedBefore = SessionState.GetString(RunningGeneratedKey, "");
            wantedBefore = SessionState.GetString(RunningWantedKey, "");
            long.TryParse(SessionState.GetString(RunningStartedKey, "0"), out startedTicks);
            if (startedTicks == 0) startedTicks = DateTime.UtcNow.Ticks;
            var pid = SessionState.GetInt(RunningPidKey, 0);
            if (pid > 0 && !File.Exists(runningLog + ".done"))
            {
                try
                {
                    var found = Process.GetProcessById(pid);
                    if (!found.HasExited)
                    {
                        process = found;
                        adopted = true;
                    }
                    else found.Dispose();
                }
                catch (Exception)
                {
                    // Already exited between the reload and here: Finish() will read its log and .done file.
                }
            }
            if (process != null && (task < 0 || !Progress.Exists(task)))
            {
                task = Progress.Start(TaskName, EditorApplication.isPlaying ? "Building the game for the running match" : "Building the game",
                                      Progress.Options.Indefinite);
            }
        }

        // Starts a build of the project as it is. False where none started, which the Console says why.
        internal static bool Start(bool exportAssets = true)
        {
            if (PurrLibrary.IsVirtualPlayer) return false;
            if (Building) return true;
            PurrOptimizedPlay.Stop(); // Of what was, and purr builds a project one build at a time
            due = false;
            PurrCSharp.Settle();
            var stamp = Stamp();
            SessionState.EraseBool(ChangedKey); // A change from here on is the next build's
            if (PurrUpdate.Unloaded is string version)
            {
                NotStarted(stamp, Waits(version) + ".");
                return false;
            }
            var purr = PurrSettings.Find(out var where);
            if (purr == null)
            {
                NotStarted(stamp, where);
                return false;
            }
            // The meshes of the game's MeshColliders the last build named, exported where they aren't or are older than
            // their models, for the simulation to read (PurrMeshes). Skip on script-only builds when no non-script
            // asset changed since the last export pass.
            PurrMeshes.Owed = false;
            if (exportAssets || SessionState.GetBool(AssetsDirtyKey, true))
            {
                PurrMeshes.Export();
                // (no scene is opened in Play: one that has to be is still to export once it ends)
                SessionState.SetBool(AssetsDirtyKey, EditorApplication.isPlaying && PurrMeshes.SceneChanged());
            }
            var buildFolder = PurrLibrary.BuildFolder;
            Directory.CreateDirectory(buildFolder);
            var logPath = Path.Combine(buildFolder, $"build-{Guid.NewGuid():N}.log");
            var start = new ProcessStartInfo
            {
                FileName = purr,
                // From the project's folder, so what purr says names the project's files as Unity does (Assets/...).
                // A batch run (a build server's, a test's) holds the project to the files of the Inspector's listeners
                // it has, where the editor writes them again (--batch).
                // The editor always plays a development build, which has what is [Dev] (--dev).
                Arguments = "unity Assets -o Library/Purr --assets Assets --messages json --dev" + (HoldsFiles ? " --batch" : ""),
                WorkingDirectory = PurrSettings.ProjectFolder,
                UseShellExecute = false,
                CreateNoWindow = true,
            };
            start.EnvironmentVariables.Remove(PurrConsensusRegistration.PublisherVariable);
            start.EnvironmentVariables["PURR_BUILD_LOG"] = logPath;
            start.EnvironmentVariables["PURR_ASKS_TO_WRITE"] = AsksToWrite(logPath);
            // Even a fast build must see its new export requests compared with the list before it started.
            wantedBefore = WantedStamp();
            try
            {
                process = PurrProcesses.Begin(start);
                adopted = false;
            }
            catch (Exception e)
            {
                NotStarted(stamp, $"can't start {purr} ({where}): {e.Message}");
                return false;
            }
            runningLog = logPath;
            reportedBytes = 0;
            nextReport = 0;
            building = stamp;
            generatedBefore = GeneratedStamp();
            startedTicks = DateTime.UtcNow.Ticks;
            Running(process.Id);
            SessionState.SetInt(RunningPidKey, process.Id);
            SessionState.SetString(RunningLogKey, runningLog);
            SessionState.SetString(RunningStampKey, building);
            SessionState.SetString(RunningGeneratedKey, generatedBefore);
            SessionState.SetString(RunningWantedKey, wantedBefore);
            SessionState.SetString(RunningStartedKey, startedTicks.ToString());
            if (task < 0 || !Progress.Exists(task))
            {
                task = Progress.Start(TaskName, EditorApplication.isPlaying ? "Building the game for the running match" : "Building the game",
                                      Progress.Options.Indefinite);
            }
            return true;
        }

        // Whether the build going on is of a project that changed since it started: what it says is of what was
        static bool Outdated => Building && (SessionState.GetBool(ChangedKey, false) || building != Stamp());

        // Waits for the build going on to end, and says how it went. False where none was going on. `unsaid`: another
        // follows at once, of the project as it is now, and says how the game is: this one's messages would be in the
        // Console twice, so it's waited for alone (purr builds a project one build at a time) and still owed.
        static bool Finish(bool unsaid = false, bool deferIfOwed = false)
        {
            if (!Building) return false;
            var logPath = runningLog;
            var heard = new PurrOutput();
            int? exitCode = null;
            if (process != null)
            {
                try
                {
                    // (Unity does nothing else while this waits: purr may write)
                    var until = ElapsedSeconds() + Math.Max(1, LimitSeconds - ElapsedSeconds());
                    bool ended;
                    do LetWrite();
                    while (!(ended = process.WaitForExit(20)) && ElapsedSeconds() < until);
                    if (ended)
                    {
                        process.WaitForExit();
                        // One found again after a reload (Adopt) wasn't started by this object, and .NET (Unity 7000)
                        // refuses its exit code: what purr wrote beside the log says how it went (ReadBuildResult)
                        if (!adopted) exitCode = process.ExitCode;
                    }
                    else
                    {
                        process.Kill();
                        exitCode = 1;
                        heard.Error($"the build was stopped after {LimitSeconds} seconds. Run `purr unity Assets -o Library/Purr --assets Assets` in the project folder to see where it hangs");
                    }
                }
                catch (Exception e)
                {
                    exitCode = 1;
                    heard.Error("the build ended unexpectedly: " + e.Message);
                }
                process.Dispose();
                process = null;
            }
            // (one that went on through a script reload ended before anybody looked: when it wrote that it had)
            var done = File.Exists(logPath + ".done") ? File.GetLastWriteTimeUtc(logPath + ".done") : DateTime.UtcNow;
            var code = ReadBuildResult(logPath, exitCode, heard);
            PurrTimes.Built(startedTicks, done.Ticks, code);
            LetWrite(); // One that was stopped as it asked
            runningLog = null;
            ClearRunningState();
            if (task >= 0 && Progress.Exists(task))
            {
                Progress.Finish(task);
                Progress.Remove(task);
            }
            task = -1;
            KeepReads(heard.Reads);
            RefreshWatches();
            var generated = GeneratedStamp() != generatedBefore;
            if (generated) SessionState.SetBool(RefreshKey, true);
            // A mesh of a MeshCollider or an AnimatorController the build named and found no export of is exported now,
            // and the game built once more with it: at once where a build is waited for (Now, Play), and otherwise as a
            // change is (PurrMeshes). Only re-check when wanted.txt actually changed during this build.
            if (!unsaid && WantedStamp() != wantedBefore)
            {
                PurrMeshes.AfterBuild();
                if (PurrMeshes.Owed) Changed(true);
            }
            if (!unsaid && code == 0) PurrNative.Built();
            repaired = !unsaid && code != 0 && Repair(heard.messages);
            if (!unsaid && !repaired && !(deferIfOwed && PurrMeshes.Owed)) Ended(building, heard, code);
            if (!unsaid && EditorApplication.isPlaying && !leavingPlay)
            {
                if (code == 0 && !PurrOptimizedPlay.Follow()) PurrMatchEdits.Built();
                // With others in the match, one that wrote the types' C# again isn't taken in, which its tool says
                EndedInPlay(generated && !PurrMatchEdits.Active);
            }
            return true;
        }

        internal static int ReadBuildResult(string logPath, int? exitCode, PurrOutput heard)
        {
            var donePath = logPath + ".done";
            bool completed = false;
            if (File.Exists(donePath))
            {
                try
                {
                    if (int.TryParse(File.ReadAllText(donePath).Trim(), out var parsed))
                    {
                        exitCode = parsed;
                        completed = true;
                    }
                }
                catch (IOException) { }
            }
            // purr writes .done atomically on a normal exit, including a rejected game.
            // Keep the original process status and log if it died before that point.
            if (!completed && exitCode != 0 && !heard.Failed)
            {
                var status = !exitCode.HasValue ? "without an exit code"
                    : exitCode.Value < 0 ? $"with exit code 0x{exitCode.Value:X8}" : $"with exit code {exitCode.Value}";
                var log = File.Exists(logPath) ? $" See the build log at {logPath}." : " See Unity's Editor.log.";
                heard.Error($"the build process ended unexpectedly {status}.{log}");
                return exitCode ?? 1;
            }
            if (File.Exists(logPath))
            {
                try
                {
                    using (var stream = new FileStream(logPath, FileMode.Open, FileAccess.Read, FileShare.ReadWrite))
                    using (var reader = new StreamReader(stream))
                    {
                        string line;
                        while ((line = reader.ReadLine()) != null) heard.Line(line);
                    }
                }
                catch (IOException) { }
            }
            try { if (File.Exists(logPath)) File.Delete(logPath); } catch (IOException) { }
            try { if (File.Exists(donePath)) File.Delete(donePath); } catch (IOException) { }
            return exitCode ?? 1;
        }

        // What a build that ended while the game plays means for the match that plays, in a line: only where that
        // isn't "the match took it in", which the game's own host says as it does (PurrRunner, "purr: reloaded").
        static void EndedInPlay(bool generated)
        {
            if (HasErrors)
            {
                Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                    "purr: the game didn't build, so the match keeps the last build. Fix the errors above and save.");
                Notify("The game has errors. The match keeps the last build. See the Console.");
                return;
            }
            if (!generated) return;
            const string preference = "Preferences > General > Script Changes While Playing";
            var then = ScriptsCompileAfterPlay ? "That happens when Play ends."
                : ScriptsWhilePlaying == EndsPlay ? $"Unity will stop playing first. To keep playing, set {preference} to Recompile After Finished Playing."
                : "That ends the match. To keep playing, turn on Hold script reloads while playing in Project Settings > PurrNet Cheetah.";
            Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                $"purr: the game's types changed. The match runs the new build, but new and changed fields don't show in Unity until its scripts reload. {then}");
        }

        // The match that plays took a build in, or started over with one: a word over the views, the Console having
        // the host's own line (PurrRunner.Said)
        static PurrRunner followed;
        static int followedTaken, followedOver;

        static void FollowRunner()
        {
            var runner = PurrRunner.current;
            if (!ReferenceEquals(runner, followed))
            {
                followed = runner;
                followedTaken = followedOver = 0;
            }
            if (ReferenceEquals(runner, null) || (runner.buildsTaken == followedTaken && runner.buildsStartedOver == followedOver)) return;
            var over = runner.buildsStartedOver != followedOver;
            followedTaken = runner.buildsTaken;
            followedOver = runner.buildsStartedOver;
            Notify(over ? "The game restarted with its new build. See the Console." : "The match is running the new build");
        }

        // A word over the views a developer looks at while the game plays. Unseen: no test opens a window.
        internal static void Notify(string text)
        {
            if (Application.isBatchMode) return;
            foreach (var window in Resources.FindObjectsOfTypeAll<EditorWindow>())
            {
                if (window is SceneView || window.GetType().Name == "GameView") window.ShowNotification(new GUIContent(text));
            }
        }

        static void Kill()
        {
            if (process != null)
            {
                try
                {
                    if (!process.HasExited) process.Kill();
                }
                catch (Exception)
                {
                    // It ended meanwhile
                }
                process.Dispose();
                process = null;
            }
            if (runningLog != null)
            {
                try { if (File.Exists(runningLog)) File.Delete(runningLog); } catch (IOException) { }
                try { if (File.Exists(runningLog + ".done")) File.Delete(runningLog + ".done"); } catch (IOException) { }
                runningLog = null;
            }
            ClearRunningState();
        }

        // A build of `stamp` that purr made nothing of, for `why`
        static void NotStarted(string stamp, string why)
        {
            var heard = new PurrOutput();
            heard.Error(why);
            Ended(stamp, heard, 1);
        }

        // A build of `stamp` ended with `code`, having said what was `heard`
        static void Ended(string stamp, PurrOutput heard, int code)
        {
            Builds++;
            if (code == 0) SessionState.SetInt(SerialKey, Serial + 1);
            SessionState.SetString(BuiltKey, stamp);
            heard.Ended("the build", code);
#if PURR_UNITY_ANIMATION
            PurrAnimators.RemoveCascadeWarnings(heard.messages);
#endif
            var errors = heard.messages.FindAll(said => said.Error);
            SessionState.SetString(ErrorsKey, PurrSaid.Keep(errors));
            SessionState.SetString(StateKey, errors.Count > 0
                ? $"failed at {DateTime.Now:HH:mm:ss} with {errors.Count} error{(errors.Count == 1 ? "" : "s")}. See the Console"
                : $"built at {DateTime.Now:HH:mm:ss}");
            Say(heard.messages, false);
            // What the game's schedule holds of its C#'s thread hints, said at their lines: a build that built has
            // the schedule to hold them to (PurrHints)
            PurrHints.Built(errors.Count == 0);
            // ...and what its `.purr` files do with the [Local] fields of its C# classes, which the scripts were
            // compiled by before this build said it (PurrLocalUses)
            if (errors.Count == 0) PurrLocalUses.Built();
        }

        // The Console is the user's: only what needs fixing goes there (owner: "No logs should come unless they are
        // useful"). The last build's entries go as this one's come, so each is there once. `again`: the same ones,
        // said again as Play is refused. `lost`: those of them a clear of the Console took, put back where Unity's
        // compile cleared it (SayAgain): the Console's entries alone, nothing new among what the build said (Messages).
        static void Say(List<PurrSaid> said, bool again, bool lost = false)
        {
            // An error's entry stays through a clear of the Console, as a C# error's does, and a warning's goes: the
            // warnings have an identifier of their own, by which they alone are taken away and put back
            if (!lost) RemoveLocated();
            RemoveLocated(WarningsIdentifier);
            SessionState.EraseBool(ClearedKey); // What the Console has of the build is what is said here
            if (!lost)
            {
                messages.Clear();
                // What a clear takes: the warnings, and the errors too where they went in as ordinary logs
                SessionState.SetString(SaidKey, PurrSaid.Keep(said.FindAll(entry => !LocatedConsole || !entry.Error)));
            }
            foreach (var entry in said)
            {
                var more = !entry.Error || !PurrRequirements.Answers(entry.text) ? ""
                    : EditorApplication.isPlaying ? "\n(" + PurrRequirements.InPlay + ")"
                    : Application.isBatchMode && !AsEditor ? "\n(" + PurrRequirements.InBatch + ")" : "";
                if (!lost) messages.Add(new PurrMessage { text = entry.shown + more, error = entry.Error, file = entry.ProjectFile, line = entry.line, column = entry.column });
                entry.Log(entry.Error ? ConsoleIdentifier : WarningsIdentifier, more);
            }
            if (again) Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "{0}", "purr: the game has errors. Fix the errors above before Play.");
        }

        // Unity's own compiler messages (internal, through reflection): an entry with a file and line of its own, as
        // a C# error's has, which is what a double click opens. Ours go by our identifiers, so a build takes the last
        // one's away. Where this Unity hasn't them, purr's go in as ordinary logs. (That the entries are made this way
        // is tested, and that the Console's own clear leaves an error's entry and takes a warning's; what a click does
        // with them was never seen, as no test opens a window.)
        internal const int ConsoleIdentifier = 0x70757272;  // "purr": a build's errors
        internal const int WarningsIdentifier = 0x70757277; // "purw": a build's warnings
        const System.Reflection.BindingFlags Internal =
            System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic;
        static readonly System.Reflection.MethodInfo compilerMessage = typeof(Debug).GetMethod("LogCompilerMessage", Internal);
        static readonly System.Reflection.MethodInfo removeByIdentifier = typeof(Debug).GetMethod("RemoveLogEntriesByIdentifier", Internal);

        /// <summary>Whether this Unity version can show purr's messages as compiler messages.</summary>
        public static bool LocatedConsole => compilerMessage != null && removeByIdentifier != null && compilerMessage.GetParameters().Length == 8;

        // `identifier`: what the entry is taken away by. A build's own messages share one; a hint has its own
        // (PurrHints), as it stays while it holds, whatever the builds between say; a reload while the game plays
        // has one for its messages too (PurrLive).
        internal static bool LogLocated(string message, string file, int line, int column, bool isError, int identifier = ConsoleIdentifier)
        {
            if (!LocatedConsole) return false;
            // (message, file, line, column, forEditor, isError, identifier, the object's id: none)
            var last = compilerMessage.GetParameters()[7].ParameterType;
            var none = last.IsValueType ? Activator.CreateInstance(last) : null;
            try
            {
                compilerMessage.Invoke(null, new[] { message, file, line, column, true, isError, identifier, none });
                return true;
            }
            catch (Exception)
            {
                return false;
            }
        }

        internal static void RemoveLocated(int identifier = ConsoleIdentifier)
        {
            if (!LocatedConsole) return;
            try
            {
                removeByIdentifier.Invoke(null, new object[] { identifier });
            }
            catch (Exception)
            {
                // This Unity's differs: they stay
            }
        }

        static System.Reflection.PropertyInfo consoleFlags;
        static int clearOnRecompile = -1;

        // Whether the Console clears itself as a compile of Unity's begins (its Clear menu's Clear on Recompile, each
        // user's own setting): its own flags, as its window reads them (UnityEditor.LogEntries.consoleFlags and
        // ConsoleWindow.ConsoleFlags, internal). Read, never written. Where this Unity has not these it is taken not
        // to, and an entry is said once as ever.
        internal static bool ClearsOnRecompile
        {
            get
            {
                try
                {
                    if (clearOnRecompile < 0)
                    {
                        var editor = typeof(EditorWindow).Assembly;
                        var flags = editor.GetType("UnityEditor.ConsoleWindow+ConsoleFlags");
                        consoleFlags = editor.GetType("UnityEditor.LogEntries")?.GetProperty("consoleFlags", Internal);
                        clearOnRecompile = flags != null && Enum.IsDefined(flags, "ClearOnRecompile") ? Convert.ToInt32(Enum.Parse(flags, "ClearOnRecompile")) : 0;
                    }
                    return consoleFlags != null && (Convert.ToInt32(consoleFlags.GetValue(null)) & clearOnRecompile) != 0;
                }
                catch (Exception)
                {
                    clearOnRecompile = 0;
                    return false;
                }
            }
        }

        // Unity clears such a Console as each compile of its own begins, and the warnings the last build said go with
        // all else there, though they hold: one of a `.purr` file or a prefab would be gone until the next build, and
        // a compile that writes the same Purr again starts none. (Its errors stay: a clear leaves a compiler error's
        // entry.) The compile's start says so here, after the clear (EditorCompilation.CompileScriptsWithSettings
        // makes both), and they are said again once the compile has ended or the scripts have loaded (SayAgain).
        // Where the Console keeps its entries through a compile nothing is marked, and what the developer cleared
        // stays cleared until the next build. (A player's build compiles too, and Unity clears nothing for it.) The
        // thread hints, which are warnings there, go the same way (PurrHints.CompileBegan).
        internal static void CompileBegan()
        {
            if (SessionState.GetString(SaidKey, "").Length == 0 || BuildPipeline.isBuildingPlayer || !ClearsOnRecompile) return;
            SessionState.SetBool(ClearedKey, true);
        }

        // ...each once, at its file and line. A build that ended meanwhile said its
        // own, which is what the Console has (Say).
        internal static void SayAgain()
        {
            if (!SessionState.GetBool(ClearedKey, false)) return;
            Say(PurrSaid.Kept(SessionState.GetString(SaidKey, "")), false, true);
        }

        [InitializeOnLoadMethod]
        static void HookSource() => PurrRunner.FindSource = SourceOf;

        // The maps a game's Debug.Log lines were placed by (SourceOf), each read again once a frame at most, and then
        // only where the build wrote it anew: a frame of many lines reads none
        static readonly Dictionary<string, (PurrLineMap map, DateTime written, int frame)> logMaps =
            new Dictionary<string, (PurrLineMap, DateTime, int)>();

        // Where a game's Debug.Log line was said, as the Console links it (PurrRunner.FindSource): at the C# line that
        // wrote the lowered Purr's (Library/Purr/csharp/<assembly>.purr), or at the Purr's own file and line, by the
        // project's path. False for a file outside the project, or a line of what the lowering writes itself.
        internal static bool SourceOf(string purr, int purrLine, out string file, out int line)
        {
            file = null;
            line = 0;
            var path = purr.Replace('\\', '/');
            if (path.StartsWith("<", StringComparison.Ordinal)) return false; // A text purr made, `<purr-embed-events>`
            var project = PurrSettings.ProjectFolder.Replace('\\', '/').TrimEnd('/') + "/";
            var full = Path.IsPathRooted(path) ? path : project + path;
            if (path.Contains("Library/Purr/csharp/") && path.EndsWith(".purr", StringComparison.Ordinal))
            {
                if (!logMaps.TryGetValue(full, out var known) || known.frame != Time.frameCount)
                {
                    var written = File.Exists(full + ".map") ? File.GetLastWriteTimeUtc(full + ".map") : default;
                    var map = known.map != null && known.written == written ? known.map : PurrLineMap.Read(full + ".map");
                    logMaps[full] = known = (map, written, Time.frameCount);
                }
                if (known.map == null || !known.map.Find(purrLine, out var source, out line, out _)) return false;
                source = source.Replace('\\', '/');
                full = Path.IsPathRooted(source) ? source : project + source;
            }
            else line = purrLine;
            if (!full.StartsWith(project, StringComparison.OrdinalIgnoreCase)) return false;
            file = full.Substring(project.Length);
            return true;
        }
    }

    // What Unity imports, moves and deletes that's the game's: .purr files, purr.packages, prefabs and scenes, physics
    // materials, a package's C, headers and libraries (a folder of Assets with a purr.packages), and the models,
    // terrains and AnimatorControllers the last build had exported. Everything else in Assets is nothing to purr.
    sealed class PurrChanges : AssetPostprocessor
    {
        static readonly string[] gameFiles = { ".purr", ".packages", ".tprefab", ".purrgraph", ".prefab", ".unity",
                                               ".physicmaterial", ".physicsmaterial", ".physicsmaterial2d" }; // And the game's ScriptableObject assets (Row)
        static readonly string[] packagedFiles = { ".prefab", ".physicmaterial", ".physicsmaterial", ".physicsmaterial2d" }; // ...and of a Unity package's
        static readonly string[] packageFiles =
            { ".c", ".cpp", ".cc", ".cxx", ".h", ".hpp", ".hh", ".hxx", ".inl", ".a", ".lib", ".so", ".dll", ".dylib" };

        static void OnPostprocessAllAssets(string[] imported, string[] deleted, string[] moved, string[] movedFrom)
        {
            if (AssembliesChanged(imported) || AssembliesChanged(deleted) || AssembliesChanged(moved) || AssembliesChanged(movedFrom))
                PurrCSharp.Invalidate();
            if (NonScriptAssetChanged(imported) || NonScriptAssetChanged(deleted) || NonScriptAssetChanged(moved) || NonScriptAssetChanged(movedFrom))
                PurrBuild.MarkAssetsDirty();
            if (Matters(imported, true) || Matters(deleted, false) || Matters(moved, false) || Matters(movedFrom, false))
            {
                PurrBuild.AssetsChanged(imported, moved);
                PurrBuild.Changed();
            }
            if (EditorApplication.isPlaying) PurrLive.Scripts(imported, deleted, moved, movedFrom);
        }

        static bool AssembliesChanged(string[] paths)
        {
            foreach (var path in paths)
            {
                if (path.EndsWith(".asmdef", StringComparison.OrdinalIgnoreCase)
                    || path.EndsWith(".asmref", StringComparison.OrdinalIgnoreCase)
                    || path.EndsWith("/csc.rsp", StringComparison.OrdinalIgnoreCase)
                    || string.Equals(path, "Assets/csc.rsp", StringComparison.OrdinalIgnoreCase))
                    return true;
            }
            return false;
        }

        static bool NonScriptAssetChanged(string[] paths)
        {
            foreach (var path in paths)
            {
                if (!path.StartsWith("Assets/", StringComparison.Ordinal) && !PurrBuild.Packaged(path)) continue;
                var ext = Path.GetExtension(path);
                if (!ext.Equals(".cs", StringComparison.OrdinalIgnoreCase) && !ext.Equals(".purr", StringComparison.OrdinalIgnoreCase))
                    return true;
            }
            return false;
        }

        // `imported`: the paths are of files there now, whose type can be asked
        internal static bool Matters(string[] paths, bool imported)
        {
            string wanted = null; // Read once, for the first path nothing else says
            foreach (var path in paths)
            {
                var packaged = PurrBuild.Packaged(path);
                if ((!packaged && !path.StartsWith("Assets/", StringComparison.Ordinal)) || PurrBuild.BuildCache(path)) continue;
                var extension = Path.GetExtension(path).ToLowerInvariant();
                if (Array.IndexOf(packaged ? packagedFiles : gameFiles, extension) >= 0) return true;
                if (!packaged && Array.IndexOf(packageFiles, extension) >= 0 && InPackage(path)) return true;
                // A ScriptableObject asset of the game's is a row of its data type.
                // One saved is of a class Unity can name; one deleted or moved may have
                // been one, and the build's own stamp says whether it was.
                if (!packaged && extension == ".asset" && (!imported || Row(path))) return true;
                // One the last build took a mesh, a terrain or an Animator of names it in its list for the editor to
                // export, by GUID (PurrMeshes). A clip is its controller's, which alone is listed
                if (extension == ".cs") continue;
                wanted ??= Wanted();
                if (wanted.Length == 0) continue;
                if (extension == ".anim" ? wanted.Contains(" animator ") : Listed(wanted, AssetDatabase.AssetPathToGUID(path))) return true;
            }
            return false;
        }

        static bool Listed(string wanted, string guid) => !string.IsNullOrEmpty(guid) && wanted.Contains(guid);

        static string Wanted()
        {
            var path = Path.Combine(PurrLibrary.BuildFolder, "meshes", "wanted.txt");
            try
            {
                return File.Exists(path) ? File.ReadAllText(path) : "";
            }
            catch (IOException)
            {
                return ""; // purr is writing it: the build going on lists what it takes, and exports are looked at after
            }
        }

        // Whether the asset at `path` is a ScriptableObject of the game's own: none of Unity's settings, lighting or
        // terrain data, which are .asset files too
        static bool Row(string path)
        {
            var type = AssetDatabase.GetMainAssetTypeAtPath(path);
            if (type == null || !typeof(ScriptableObject).IsAssignableFrom(type)) return false;
            var from = type.Assembly.GetName().Name;
            return !from.StartsWith("Unity", StringComparison.Ordinal) && !from.StartsWith("PurrNet.Cheetah", StringComparison.Ordinal);
        }

        static bool InPackage(string path)
        {
            for (var folder = Path.GetDirectoryName(path)?.Replace('\\', '/'); !string.IsNullOrEmpty(folder) && folder != "Assets";
                 folder = Path.GetDirectoryName(folder)?.Replace('\\', '/'))
            {
                if (File.Exists(Path.Combine(PurrSettings.ProjectFolder, folder, "purr.packages"))) return true;
            }
            return false;
        }
    }
}
