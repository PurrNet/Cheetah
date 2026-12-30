using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEngine;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // Where the `purr` command is on this machine (Project Settings > PurrNet Cheetah), kept in
    // UserSettings/PurrCheetah.asset: a machine's own, which doesn't go in source control. The command is the one
    // named by the environment (PURR_COMMAND, which a test run or a build server sets), or the one named here, or
    // the one the package was released with and fetches itself (PurrToolchain), or, where the package names none
    // (a checkout of the repository), the `purr` on PATH.
    [FilePath("UserSettings/PurrCheetah.asset", FilePathAttribute.Location.ProjectFolder)]
    public sealed class PurrSettings : ScriptableSingleton<PurrSettings>
    {
        // The environment variable that names the command, before the setting: a run that sets it means that purr
        public const string CommandVariable = "PURR_COMMAND";
        public const string FallbackCommandVariable = "PURR";

        static string EnvCommand(out string varName)
        {
            var named = Environment.GetEnvironmentVariable(CommandVariable);
            if (!string.IsNullOrEmpty(named))
            {
                varName = CommandVariable;
                return named;
            }
            named = Environment.GetEnvironmentVariable(FallbackCommandVariable);
            if (!string.IsNullOrEmpty(named))
            {
                varName = FallbackCommandVariable;
                return named;
            }
            varName = CommandVariable;
            return null;
        }

        [Tooltip("Path of the purr command that builds the game. Leave empty to use the package's own.")]
        public string command = "";

        [Tooltip("Build the game when its scripts, prefabs and scenes change.")]
        public bool buildWhileEditing = true;

        [Tooltip("Also build the game while it plays. The running match takes the new build.")]
        public bool buildWhilePlaying = true;

        [Tooltip("Load changed scripts only after Play ends. Loading them during Play ends the match.")]
        public bool holdScriptsWhilePlaying = true;

        [Tooltip("Apply code changes in simulated methods during Play. Other changes wait until Play ends.")]
        public bool lowerWhilePlaying = true;

        [Tooltip("Build and run the host's edits without asking, when another editor hosts the match.")]
        public bool takeHostEdits;

        [Tooltip("The next Play resumes the match where the last one stopped, when possible.")]
        public bool resumePlay;

        [Tooltip("Mark simulated components in their Inspector headers.")]
        public bool hintInInspector = true;

        [Tooltip("Mark objects that become entities in the Hierarchy. Amber means something on the object isn't supported.")]
        public bool hintInHierarchy = true;

        [Tooltip("Run every tick twice in Play and report fields that differ, to find code that would desync players.")]
        public bool desyncCheck;

        // The toolbar's Play Optimized, and the match's status, were shown in this project once (PurrToolbar): hidden
        // since, they stay so
        [SerializeField] internal bool playButtonShown;
        [SerializeField] internal bool statusShown;

        [InitializeOnLoadMethod]
        static void HookDesync()
        {
            PurrNet.Cheetah.Unity.PurrRunner.FindDesyncCheck = () => instance.desyncCheck;
        }

        public void Save()
        {
            Save(true);
        }

        /// <summary>The project's folder. In a virtual player of Multiplayer Play Mode, the main editor's.</summary>
        public static string ProjectFolder => PurrLibrary.ProjectFolder;

        // An editor process that never compiles, builds or changes the project, whose Library another has: Unity's
        // import workers, and the virtual players of Multiplayer Play Mode (PurrLibrary.IsVirtualPlayer)
        internal static bool OnlyReads => AssetDatabase.IsAssetImportWorkerProcess() || PurrLibrary.IsVirtualPlayer;

        static string ExecutableName => Application.platform == RuntimePlatform.WindowsEditor ? "purr.exe" : "purr";

        /// <summary>Whether the project settings or an environment variable choose a purr command.</summary>
        public static bool NamesOne => !string.IsNullOrEmpty(EnvCommand(out _)) || !string.IsNullOrEmpty(instance.command);

        [InitializeOnLoadMethod]
        static void Hook() => PurrConsensusRegistration.FindPurr = () => (Find(out var where), where);

        // The purr command to run, or null with `where` saying what to do about it. `where` says which of the four
        // named it otherwise.
        public static string Find(out string where)
        {
            var named = EnvCommand(out var envVar);
            if (!string.IsNullOrEmpty(named))
            {
                where = $"the environment variable {envVar}";
                if (File.Exists(named)) return Fits(Path.GetFullPath(named), $"The environment variable {envVar}", ref where);
                where = PurrFetchWords.Absent($"The environment variable {envVar}", named);
                return null;
            }
            named = instance.command;
            if (!string.IsNullOrEmpty(named))
            {
                where = "Project Settings > PurrNet Cheetah";
                // A path from the project's folder is the project's own purr (a tools folder beside Assets)
                var path = Path.IsPathRooted(named) ? named : Path.Combine(ProjectFolder, named);
                if (File.Exists(path)) return Fits(Path.GetFullPath(path), where, ref where);
                where = PurrFetchWords.Absent(where, named);
                return null;
            }
            where = PurrInAssets.Problem;
            if (where != null) return null;
            // The purr this package was released with, fetched by the package: before any purr that happens to be on
            // PATH, which is some other version's. A package that names none (a checkout) says nothing here.
            var own = PurrToolchain.Find(out var said);
            if (own != null || said != null)
            {
                where = said;
                return own;
            }
            foreach (var folder in (Environment.GetEnvironmentVariable("PATH") ?? "").Split(Path.PathSeparator))
            {
                if (folder.Length == 0) continue;
                string path;
                try
                {
                    path = Path.Combine(folder.Trim('"'), ExecutableName);
                }
                catch (ArgumentException)
                {
                    continue; // A folder name no path has
                }
                if (!File.Exists(path)) continue;
                where = "PATH";
                return path;
            }
            where = $"The purr command wasn't found. Set its path in Project Settings > PurrNet Cheetah or in the environment variable {CommandVariable}, or add purr to PATH.";
            return null;
        }

        // A released package is built with the purr of its own version, which it fetches: a purr the project names in
        // its place is held to that version, since the package's C# and the purr's are two halves of one release. The
        // purr says itself whether it's one (`purr --for`), as every engine asks it. A checkout's package names no purr,
        // and is built with the checkout's. `purr` where it fits, or null with `where` saying both versions and what to do.
        static string Fits(string purr, string named, ref string where)
        {
            var wanted = PurrToolchain.Version;
            var other = wanted == null ? "" : Other(purr, named, wanted);
            if (other.Length == 0) return purr;
            where = other;
            return null;
        }

        static readonly Dictionary<string, string> others = new Dictionary<string, string>();

        // Why a purr isn't `wanted`'s, or "". Asked once of a file as it is, by its size and time.
        static string Other(string purr, string named, string wanted)
        {
            string stamp;
            try
            {
                var info = new FileInfo(purr);
                stamp = $"{wanted}|{named}|{purr}|{info.Length}|{info.LastWriteTimeUtc.Ticks}";
            }
            catch (IOException)
            {
                return "";
            }
            if (others.TryGetValue(stamp, out var known)) return known;
            const string key = "PurrNet.Cheetah.PurrFor.";
            // Through a script reload. "fits" is one that was asked and is; nothing kept reads as ""
            var kept = SessionState.GetString(key + stamp, "");
            if (kept.Length > 0) return others[stamp] = kept == "fits" ? "" : kept;
            var said = "";
            try
            {
                var start = new ProcessStartInfo
                {
                    FileName = purr,
                    Arguments = $"--for {wanted}",
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                };
                start.EnvironmentVariables.Remove(PurrConsensusRegistration.PublisherVariable);
                using (var process = PurrProcesses.Begin(start))
                {
                    process.ErrorDataReceived += (_, e) => { };
                    process.BeginErrorReadLine();
                    var first = process.StandardOutput.ReadLine() ?? "";
                    if (!process.WaitForExit(10000)) process.Kill();
                    else if (process.ExitCode != 0)
                    {
                        // "purr 0.3.0"; one from before --for says nothing there
                        var words = first.Split(' ');
                        var has = words.Length >= 2 && words[0] == "purr" ? $" (purr {words[1]})" : "";
                        said = PurrFetchWords.Other(named, purr, has, wanted);
                    }
                }
            }
            catch (Exception)
            {
                // No program, or one that can't start: the build says so when it runs it
            }
            SessionState.SetString(key + stamp, said.Length == 0 ? "fits" : said);
            return others[stamp] = said;
        }
    }

    sealed class PurrSettingsProvider : SettingsProvider
    {
        PurrSettingsProvider() : base("Project/PurrNet Cheetah", SettingsScope.Project)
        {
        }

        [SettingsProvider]
        static SettingsProvider Create()
        {
            return new PurrSettingsProvider { keywords = new[] { "Purr", "PurrNet", "simulation", "purr command", "netcode", "Consensus", "hosting", "region", "desync", "console key", "telemetry", "privacy",
                "match", "max players", "timeout", "late joiners", "late join limit", "host migration", "propagate ownership", "max rewind", "prediction", "prediction range", "authenticator" } };
        }

        public override void OnGUI(string searchContext)
        {
            var width = EditorGUIUtility.labelWidth;
            EditorGUIUtility.labelWidth = 220;
            try // (a press that changes what's shown leaves by an exception: ExitGUI)
            {
                using (new EditorGUILayout.HorizontalScope())
                {
                    GUILayout.Space(8);
                    using (new EditorGUILayout.VerticalScope())
                    {
                        if (PurrInAssets.Problem is string misplaced)
                        {
                            EditorGUILayout.HelpBox(misplaced, MessageType.Error);
                            using (new EditorGUI.DisabledScope(PurrInAssets.Folder == "Assets"))
                                if (GUILayout.Button("Move to Packages", GUILayout.ExpandWidth(false)) && PurrInAssets.Move()) GUIUtility.ExitGUI();
                        }
                        Online();
                        Title("Match");
                        PurrMatchPage.Draw();
                        Building();
                        Playing();
                        Debugging();
                        Privacy();
                    }
                    GUILayout.Space(4);
                }
            }
            finally
            {
                EditorGUIUtility.labelWidth = width;
            }
        }

        static void Title(string title)
        {
            EditorGUILayout.Space(10);
            EditorGUILayout.LabelField(title, EditorStyles.boldLabel);
        }

        // The project's own, in ProjectSettings and in player builds
        static void Online()
        {
            Title("Online");
            var project = PurrProjectSettings.instance;
            var mode = project.Hosting;
            var picked = PurrHostingGUI.Mode(new GUIContent("Hosting mode", "Who runs the match, for matches without a PurrNet NetworkManager or transport. The PurrRunner's Inspector shows and changes the same setting."), mode);
            if (picked != mode)
            {
                project.Hosting = picked;
                project.Save();
                GUIUtility.ExitGUI(); // What's shown below goes by it, and this event has no layout for that
            }
            EditorGUILayout.LabelField(PurrHostingGUI.Says(mode), EditorStyles.wordWrappedMiniLabel);
            if (mode == PurrHostingMode.Consensus)
            {
                EditorGUI.BeginChangeCheck();
                var region = PurrHostingGUI.Region(new GUIContent("Region", "PurrLay's region for new Consensus rooms. Fastest takes the one that answers first. Joining always uses the room's own region."), project.region);
                if (EditorGUI.EndChangeCheck())
                {
                    project.region = region;
                    project.Save();
                }
            }
            if (PurrHostingGUI.UsesRelay(mode)) PurrHostingGUI.Needs("", mode == PurrHostingMode.Consensus);
            PurrHostingGUI.Account();
        }

        static void Building()
        {
            var settings = PurrSettings.instance;
            Title("Building");
            EditorGUI.BeginChangeCheck();
            settings.buildWhileEditing = EditorGUILayout.Toggle(new GUIContent("Build while editing", "Build the game when its scripts, prefabs and scenes change. When off, it builds before Play or with Build now."), settings.buildWhileEditing);
            settings.buildWhilePlaying = EditorGUILayout.Toggle(new GUIContent("Build while playing", "Also build the game while it plays. The running match takes the new build and keeps its state. When off, changes build when Play ends."), settings.buildWhilePlaying);
            settings.command = EditorGUILayout.DelayedTextField(new GUIContent("purr command", "Path of the purr command that builds the game. Leave empty to use the package's own. Saved for this machine only, in UserSettings."), settings.command);
            if (EditorGUI.EndChangeCheck()) Changed(settings);
            var purr = PurrSettings.Find(out var where);
            if (purr != null) EditorGUILayout.LabelField(new GUIContent("Built with", purr), new GUIContent($"{purr} ({where})", purr), EditorStyles.wordWrappedMiniLabel);
            else if (PurrInAssets.Problem == null) EditorGUILayout.HelpBox(where, MessageType.Warning);
            using (new EditorGUILayout.HorizontalScope())
            {
                EditorGUILayout.LabelField("Build", PurrBuild.Describe());
                using (new EditorGUI.DisabledScope(PurrLibrary.IsVirtualPlayer))
                    if (GUILayout.Button("Build now", GUILayout.ExpandWidth(false))) PurrBuild.Now();
                if (GUILayout.Button(new GUIContent("Copy build times", "Copies how long the last compiles, script reloads and Cheetah builds took, to paste in a report. No file names or paths are in it."), GUILayout.ExpandWidth(false)))
                    EditorGUIUtility.systemCopyBuffer = PurrTimes.Text();
            }
        }

        static void Playing()
        {
            var settings = PurrSettings.instance;
            Title("While playing");
            EditorGUI.BeginChangeCheck();
            settings.holdScriptsWhilePlaying = EditorGUILayout.Toggle(new GUIContent("Hold script reloads", "Load changed scripts only after Play ends, because loading them during Play ends the match. When off, Unity follows Preferences > General > Script Changes While Playing."), settings.holdScriptsWhilePlaying);
            settings.lowerWhilePlaying = EditorGUILayout.Toggle(new GUIContent("Apply simulated C#", "Apply code changes in simulated methods to the running match. Changes to fields, types or commands wait until Play ends. When off, all C# changes wait for Unity's compile."), settings.lowerWhilePlaying);
            settings.takeHostEdits = EditorGUILayout.Toggle(new GUIContent("Take the host's edits", "Compile and run the host's code changes in your editor without asking. Turn it on only if you trust everyone you join. When off, you are asked once per match. Saved for this machine only, in UserSettings."), settings.takeHostEdits);
            settings.resumePlay = EditorGUILayout.Toggle(new GUIContent("Resume the match in the next Play", "The next Play resumes the match where the last one stopped. Works for matches only this machine plays, with the same scenes, prefabs and scene contents."), settings.resumePlay);
            if (EditorGUI.EndChangeCheck())
            {
                Changed(settings);
                GUIUtility.ExitGUI(); // (the button below comes and goes with the last)
            }
            if (!settings.resumePlay || !PurrResume.HasSaved || EditorApplication.isPlayingOrWillChangePlaymode) return;
            using (new EditorGUILayout.HorizontalScope())
            {
                EditorGUILayout.PrefixLabel(" ");
                if (GUILayout.Button(new GUIContent("Discard saved match", "The next Play starts from the beginning"), GUILayout.ExpandWidth(false))) PurrResume.Forget();
            }
        }

        static void Debugging()
        {
            var settings = PurrSettings.instance;
            Title("Debugging");
            EditorGUI.BeginChangeCheck();
            settings.desyncCheck = EditorGUILayout.Toggle(new GUIContent("Desync check", "Finds code that would desync players. Runs every tick twice in Play and reports fields that differ in the Console. The usual cause is code that reads a static or the clock. This slows Play, so turn it off when you're done."), settings.desyncCheck);
            if (EditorGUI.EndChangeCheck())
            {
                settings.Save();
                PurrNet.Cheetah.Unity.PurrRunner.current?.SetDesyncCheck(settings.desyncCheck);
            }
            ConsoleKey();
            EditorGUI.BeginChangeCheck(); // What the simulation takes of an object, which builds nothing (PurrObjectHintsGUI)
            settings.hintInInspector = EditorGUILayout.Toggle(new GUIContent("Hint in the Inspector", "A blue S marks simulated components. A gray S marks components left out."), settings.hintInInspector);
            settings.hintInHierarchy = EditorGUILayout.Toggle(new GUIContent("Mark in the Hierarchy", "Mark objects that become entities in the Hierarchy. Amber means something on the object isn't supported. The tooltip says what."), settings.hintInHierarchy);
            if (EditorGUI.EndChangeCheck())
            {
                settings.Save();
                PurrObjectHintsGUI.Changed();
            }
        }

        static GUIContent[] consoleKeys;

        // The project's own, as Online's: in development builds too
        static void ConsoleKey()
        {
#if !UNITY_7000_0_OR_NEWER || PURR_UI_CONTROLS // Without the module there's no console (PurrRunner.Console.cs)
            consoleKeys ??= PurrInputReader.KeyCodes.Select(key => new GUIContent(ObjectNames.NicifyVariableName(key.ToString()))).Prepend(new GUIContent("None")).ToArray();
            var project = PurrProjectSettings.instance;
            var now = Array.IndexOf(PurrInputReader.KeyCodes, project.consoleKey) + 1;
            EditorGUI.BeginChangeCheck();
            var picked = EditorGUILayout.Popup(new GUIContent("Console key", "The key that opens the dev console in Play and in development builds, by its place on a US keyboard. For everyone who works on the project."), now, consoleKeys);
            if (!EditorGUI.EndChangeCheck()) return;
            project.consoleKey = picked == 0 ? KeyCode.None : PurrInputReader.KeyCodes[picked - 1];
            project.Save();
#endif
        }

        // The project's own, as Online's
        static void Privacy()
        {
            Title("Privacy");
            var project = PurrProjectSettings.instance;
            var on = EditorGUILayout.Toggle(new GUIContent("Send telemetry", "Anonymous usage data from this editor and from builds of your game: versions, the kind of connection and how many players a match has. No names, code or files. For everyone who works on the project."), project.telemetry);
            if (on == project.telemetry) return;
            project.telemetry = on;
            project.Save();
        }

        static void Changed(PurrSettings settings)
        {
            settings.Save();
            PurrBuild.Changed();
        }
    }
}
