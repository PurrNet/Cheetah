using System;
using System.Globalization;
#if UNITY_EDITOR
using System.Collections.Generic;
using UnityEditor;
using UnityEngine;
using Debug = UnityEngine.Debug;
#endif

namespace PurrNet.Cheetah.Editor
{
    // Builds a standalone headless native dedicated server for this Unity project with `purr build --server
    // --embedded-clients`: no Unity runtime is needed on the server, and `--embedded-clients` gives the server the
    // exact same simulation identity as Unity's embedded client builds.
    public static class PurrServerBuild
    {
        public const string MenuPath = "Tools/PurrNet Cheetah/Build Dedicated Server...";
        const int LimitSeconds = 1800;

        static readonly char[] invalidFileChars = System.IO.Path.GetInvalidFileNameChars();

        /// <summary>
        /// The default file name of a project's server: <c>ProductName-server</c>, with <c>.exe</c> on Windows.
        /// </summary>
        public static string DefaultExecutableName(string productName, bool windows)
        {
            var raw = string.IsNullOrWhiteSpace(productName) ? "game" : productName.Trim();
            var chars = new char[raw.Length];
            var n = 0;
            var prevDash = false;
            for (var i = 0; i < raw.Length; i++)
            {
                var c = raw[i];
                if (char.IsWhiteSpace(c) || Array.IndexOf(invalidFileChars, c) >= 0)
                {
                    if (n > 0 && !prevDash)
                    {
                        chars[n++] = '-';
                        prevDash = true;
                    }
                    continue;
                }
                chars[n++] = c;
                prevDash = c == '-';
            }
            while (n > 0 && (chars[n - 1] == '-' || chars[n - 1] == '.')) n--;
            var stem = n > 0 ? new string(chars, 0, n) : "game";
            return stem + "-server" + (windows ? ".exe" : "");
        }

        /// <summary>
        /// Trims a server output path and adds <c>.exe</c> on Windows. Returns null if it is empty or has quotes or
        /// newlines.
        /// </summary>
        public static string NormalizeOutputPath(string outputPath, bool windows)
        {
            if (string.IsNullOrWhiteSpace(outputPath)) return null;
            var trimmed = outputPath.Trim();
            if (trimmed.IndexOf('"') >= 0 || trimmed.IndexOf('\r') >= 0 || trimmed.IndexOf('\n') >= 0) return null;
            if (windows && !trimmed.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)) trimmed += ".exe";
            return trimmed;
        }

        /// <summary>
        /// The <c>purr build</c> arguments for a dedicated server. <c>tickRate</c> is what its matches run at, 0 for
        /// the simulation's default of 60, and <c>timeout</c> the seconds before it drops a silent player, 0 for the
        /// game's setting.
        /// </summary>
        public static string BuildArguments(string outputPath, bool release = true, bool linux = false, int tickRate = 0, int timeout = 0)
        {
            if (string.IsNullOrWhiteSpace(outputPath))
                throw new ArgumentException("Output path must not be empty.", nameof(outputPath));
            var trimmed = outputPath.Trim();
            if (trimmed.IndexOf('"') >= 0 || trimmed.IndexOf('\r') >= 0 || trimmed.IndexOf('\n') >= 0)
                throw new ArgumentException("Output path must not contain quotes or line breaks.", nameof(outputPath));
            return "build Assets --assets Assets --server --embedded-clients"
                + (release ? " --release" : " --dev") // Editor Play's game has what is [Dev], and so has its server's
                + (linux ? " --linux" : "")
                + (tickRate > 0 ? " --tick-rate " + tickRate.ToString(CultureInfo.InvariantCulture) : "")
                + (timeout > 0 ? " --timeout " + timeout.ToString(CultureInfo.InvariantCulture) : "")
                + $" -o \"{trimmed}\"";
        }

        /// <summary>
        /// Reads <c>-purr-server-out &lt;path&gt;</c>, <c>-purr-server-debug</c> and <c>-purr-server-linux</c> from Unity's command line.
        /// </summary>
        public static bool TryParseBatchArguments(string[] args, out string outputPath, out bool release, out bool linux, out string error)
        {
            outputPath = null;
            release = true;
            linux = false;
            error = null;
            if (args != null)
            {
                for (var i = 0; i < args.Length; i++)
                {
                    var arg = args[i];
                    if (string.Equals(arg, "-purr-server-out", StringComparison.OrdinalIgnoreCase))
                    {
                        if (i + 1 >= args.Length || string.IsNullOrWhiteSpace(args[i + 1]) || args[i + 1].StartsWith("-", StringComparison.Ordinal))
                        {
                            error = "Purr: -purr-server-out needs the output path (for example `-purr-server-out Builds/MyGame-server`).";
                            return false;
                        }
                        outputPath = args[++i].Trim();
                    }
                    else if (string.Equals(arg, "-purr-server-debug", StringComparison.OrdinalIgnoreCase))
                    {
                        release = false;
                    }
                    else if (string.Equals(arg, "-purr-server-linux", StringComparison.OrdinalIgnoreCase))
                    {
                        linux = true;
                    }
                }
            }
            if (string.IsNullOrWhiteSpace(outputPath))
            {
                error = "Purr: add `-purr-server-out <path>` to `-executeMethod PurrNet.Cheetah.Editor.PurrServerBuild.Batch`. Add `-purr-server-linux` for a Linux server, and `-purr-server-debug` for a server that editor Play can join.";
                return false;
            }
            return true;
        }

#if UNITY_EDITOR
        const int ConsoleErrorId = 0x70757273;   // "purs": dedicated server build errors
        const int ConsoleWarningId = 0x70757276; // "purv": dedicated server build warnings
        const string Error = "purr: error: ";

        [MenuItem(MenuPath, false, 55)]
        static void OpenWindow()
        {
            PurrServerBuildWindow.Open();
        }

        /// <summary>Builds a release dedicated server at <paramref name="outputPath"/>, for built players.</summary>
        public static bool Build(string outputPath, out string error)
        {
            return Build(outputPath, true, out error);
        }

        /// <summary>
        /// Builds a dedicated server at <paramref name="outputPath"/>. Use a release server for built players, and a
        /// debug one for players in the Editor.
        /// </summary>
        public static bool Build(string outputPath, bool release, out string error)
        {
            return Build(outputPath, release, false, out error);
        }

        /// <summary>
        /// Builds a dedicated server at <paramref name="outputPath"/>. Set <paramref name="linux"/> to build it for
        /// x64 Linux instead of this machine's system.
        /// </summary>
        public static bool Build(string outputPath, bool release, bool linux, out string error)
        {
            return Build(outputPath, release, linux, false, out error);
        }

        // The server of the game as the editor's Play has it, which Play runs on this machine (PurrLocalServer): of the
        // open scenes with what isn't saved in them, as Play's own build just read them. Its rate and timeout are the
        // runner's, said as it starts
        internal static bool BuildForPlay(string outputPath)
        {
            return Build(outputPath, false, false, true, out _);
        }

        static bool Build(string outputPath, bool release, bool linux, bool forPlay, out string error)
        {
            error = null;
            var windows = !linux && Application.platform == RuntimePlatform.WindowsEditor;
            var normalized = NormalizeOutputPath(outputPath, windows);
            if (normalized == null)
            {
                error = "Purr: set a valid output path for the dedicated server.";
                LogFailure(error);
                return false;
            }
            var project = PurrSettings.ProjectFolder;
            var fullOutput = System.IO.Path.IsPathRooted(normalized) ? System.IO.Path.GetFullPath(normalized) : System.IO.Path.GetFullPath(System.IO.Path.Combine(project, normalized));

            if (!PurrPlayerBuild.HasGame)
            {
                error = "Purr: this project has no simulated classes, so there is no dedicated server to build.";
                LogFailure(error);
                return false;
            }

            // Export MeshCollider, TerrainCollider, Animator and Tilemap shapes and clear unsaved editor scene copies
            // so the server matches saved assets, just as PurrPlayerBuild does.
            if (!forPlay)
            {
                PurrMeshes.Export();
                if (PurrUnsaved.WriteForPlayer()) PurrBuild.Changed();
            }

            PurrToolchain.Wait();
            var purr = PurrSettings.Find(out var where);
            if (purr == null)
            {
                error = "Purr: " + where;
                LogFailure(error);
                return false;
            }

            var parent = System.IO.Path.GetDirectoryName(fullOutput);
            if (!string.IsNullOrEmpty(parent)) System.IO.Directory.CreateDirectory(parent);

            int rate = 0, timeout = 0;
            bool others = false, otherTimeouts = false;
            if (!forPlay)
            {
                rate = PurrNet.Cheetah.Unity.PurrRunner.TickRateOfBuild(out others);
                timeout = PurrNet.Cheetah.Unity.PurrRunner.TimeoutOfBuild(out otherTimeouts);
            }
            if (others)
            {
                Debug.LogWarning($"Purr: the matches of the build's scenes have different Tick Rates (their NetworkManager's, or their PurrRunner's where it overrides that). The dedicated server runs at {rate}. Set the same rate on all of them, or start the server with --tick-rate <n>.");
            }
            if (otherTimeouts)
            {
                Debug.LogWarning($"Purr: the PurrRunners of the build's scenes don't all have the same Timeout. The dedicated server uses {timeout} seconds. Set the same one on all of them, or start the server with --timeout <n>.");
            }
            var arguments = BuildArguments(fullOutput, release, linux, rate, timeout);
            var heard = new PurrOutput();
            if (!PurrRun.Wait(purr, where, arguments, "the dedicated server build", LimitSeconds, heard)) return Refused(heard, out error);
            Say(heard);

            if (!System.IO.File.Exists(fullOutput))
            {
                error = $"Purr: the dedicated server build finished, but {fullOutput} is missing.";
                LogFailure(error);
                return false;
            }

            var said = new List<string>();
            heard = new PurrOutput();
            if (!Application.isBatchMode) EditorUtility.DisplayProgressBar("PurrNet Cheetah: the dedicated server build", "Adding the game's authenticator", 1f);
            try
            {
                if (!PurrAuthenticatorBuild.Publish(fullOutput, release, purr, linux, said, out var warning))
                {
                    foreach (var line in said) heard.Error(line.StartsWith(Error, StringComparison.Ordinal) ? line.Substring(Error.Length) : line);
                    return Refused(heard, out error);
                }
                if (warning != null)
                {
                    heard.Warning(warning);
                    Say(heard);
                }
            }
            catch (Exception e) when (e is System.IO.IOException || e is UnauthorizedAccessException)
            {
                error = $"Purr: can't copy the game's authenticator next to {fullOutput}: {e.Message}. Stop any server running from there and build again.";
                LogFailure(error);
                return false;
            }
            finally
            {
                if (!Application.isBatchMode) EditorUtility.ClearProgressBar();
            }

            if (!Application.isBatchMode && !forPlay)
            {
                PurrBuild.Notify($"Dedicated server built: {System.IO.Path.GetFileName(fullOutput)}");
            }
            return true;
        }

        /// <summary>
        /// Builds a dedicated server in batch mode: <c>-executeMethod PurrNet.Cheetah.Editor.PurrServerBuild.Batch
        /// -purr-server-out &lt;path&gt; [-purr-server-linux] [-purr-server-debug]</c>. Exits with code 1 if it fails.
        /// </summary>
        public static void Batch()
        {
            if (!TryParseBatchArguments(Environment.GetCommandLineArgs(), out var outputPath, out var release, out var linux, out var parseError))
            {
                LogFailure(parseError);
                if (Application.isBatchMode) EditorApplication.Exit(1);
                throw new InvalidOperationException(parseError);
            }
            if (!Build(outputPath, release, linux, out var buildError))
            {
                if (Application.isBatchMode) EditorApplication.Exit(1);
                throw new InvalidOperationException(buildError ?? "Dedicated server build failed.");
            }
        }

        static void LogFailure(string message)
        {
            PurrBuild.RemoveLocated(ConsoleErrorId);
            if (!PurrBuild.LogLocated(message, "", 0, 0, true, ConsoleErrorId))
                Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "{0}", message);
        }

        // What the build said, in the Console in place of what the last one did
        static void Say(PurrOutput heard)
        {
            PurrBuild.RemoveLocated(ConsoleErrorId);
            PurrBuild.RemoveLocated(ConsoleWarningId);
            foreach (var said in heard.messages) said.Log(said.Error ? ConsoleErrorId : ConsoleWarningId);
        }

        static bool Refused(PurrOutput heard, out string error)
        {
            Say(heard);
            error = heard.Text(false);
            return false;
        }

        sealed class PurrServerBuildWindow : EditorWindow
        {
            const string OutputKey = "PurrNet.Cheetah.ServerBuild.Output";
            const string ReleaseKey = "PurrNet.Cheetah.ServerBuild.Release";
            const string LinuxKey = "PurrNet.Cheetah.ServerBuild.Linux";
            static readonly string[] targetLabels = { "Built players (release)", "Editor Play and Development Builds (debug)" };

            static readonly string[] systemLabels = { "This machine's system", "Linux (x64)" };

            string outputPath;
            bool release;
            bool linux;
            string lastError;

            internal static void Open()
            {
                var window = GetWindow<PurrServerBuildWindow>();
                window.minSize = new Vector2(480f, 190f);
                window.maxSize = new Vector2(720f, 245f);
                window.Show();
            }

            // Whether the server's file is a Windows program's
            bool Windows => !linux && Application.platform == RuntimePlatform.WindowsEditor;

            void OnEnable()
            {
                titleContent = PurrWindowIcons.Title<PurrServerBuildWindow>("Dedicated Server", "Build a dedicated server for this machine or Linux");
                linux = SessionState.GetBool(LinuxKey, false);
                var defaultPath = System.IO.Path.Combine(
                    PurrSettings.ProjectFolder,
                    "Builds",
                    DefaultExecutableName(Application.productName, Windows));
                outputPath = SessionState.GetString(OutputKey, defaultPath);
                release = SessionState.GetBool(ReleaseKey, true);
                lastError = null;
            }

            void OnGUI()
            {
                EditorGUILayout.Space(6f);

                EditorGUILayout.BeginHorizontal();
                var nextPath = EditorGUILayout.TextField(new GUIContent("Output", "Where the server executable is written."), outputPath);
                if (nextPath != outputPath)
                {
                    outputPath = nextPath;
                    SessionState.SetString(OutputKey, outputPath);
                }
                if (GUILayout.Button("Browse...", GUILayout.Width(80f)))
                {
                    var dir = !string.IsNullOrEmpty(outputPath) ? System.IO.Path.GetDirectoryName(outputPath) : PurrSettings.ProjectFolder;
                    var name = !string.IsNullOrEmpty(outputPath)
                        ? System.IO.Path.GetFileName(outputPath)
                        : DefaultExecutableName(Application.productName, Windows);
                    var picked = EditorUtility.SaveFilePanel("Build Dedicated Server", dir ?? PurrSettings.ProjectFolder, name, Windows ? "exe" : "");
                    if (!string.IsNullOrEmpty(picked))
                    {
                        outputPath = picked;
                        SessionState.SetString(OutputKey, outputPath);
                    }
                }
                EditorGUILayout.EndHorizontal();

                if (Application.platform != RuntimePlatform.LinuxEditor)
                {
                    var system = EditorGUILayout.Popup(
                        new GUIContent("Runs on", "The system the server runs on."),
                        linux ? 1 : 0,
                        systemLabels);
                    if ((system == 1) != linux)
                    {
                        linux = system == 1;
                        SessionState.SetBool(LinuxKey, linux);
                        // A Windows program's name, and not a Linux one's, ends in .exe
                        var windows = Application.platform == RuntimePlatform.WindowsEditor;
                        if (windows && linux && outputPath.EndsWith(".exe", StringComparison.OrdinalIgnoreCase)) outputPath = outputPath.Substring(0, outputPath.Length - 4);
                        outputPath = NormalizeOutputPath(outputPath, Windows) ?? outputPath;
                        SessionState.SetString(OutputKey, outputPath);
                    }
                }
                var selected = EditorGUILayout.Popup(
                    new GUIContent("Joined by", "Only clients built the same way can join: built players or editor Play."),
                    release ? 0 : 1,
                    targetLabels);
                if ((selected == 0) != release)
                {
                    release = selected == 0;
                    SessionState.SetBool(ReleaseKey, release);
                }

                EditorGUILayout.HelpBox(
                    "Builds a headless server. It runs without Unity." +
                    (linux ? " It needs glibc 2.31 or newer (Ubuntu 20.04, Debian 11). After copying it to the server, run chmod +x on it." : ""),
                    MessageType.None);

                if (!string.IsNullOrEmpty(lastError))
                {
                    EditorGUILayout.HelpBox(lastError, MessageType.Error);
                }

                GUILayout.FlexibleSpace();
                EditorGUILayout.BeginHorizontal();
                GUILayout.FlexibleSpace();
                if (GUILayout.Button("Cancel", GUILayout.Width(90f))) Close();
                using (new EditorGUI.DisabledScope(string.IsNullOrWhiteSpace(outputPath)))
                {
                    if (GUILayout.Button("Build", GUILayout.Width(90f)))
                    {
                        lastError = null;
                        if (Build(outputPath, release, linux, out var error))
                        {
                            Close();
                            GUIUtility.ExitGUI();
                        }
                        else
                        {
                            lastError = error;
                        }
                    }
                }
                EditorGUILayout.EndHorizontal();
                EditorGUILayout.Space(6f);
            }
        }
#endif
    }
}
