// The dedicated server of a game whose Hosting Mode is Dedicated Server, on this computer, for Play: where the runner's
// Start Server Flags name this editor, or its Inspector's Start Server button is pressed. It's the program Build
// Dedicated Server makes, of the game as Play has it, so what's played here is what the deployed server runs. Its matches
// start with the scenes open in the editor. Only this computer reaches it, and it ends as Play does.

using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;
using Debug = UnityEngine.Debug;

namespace PurrNet.Cheetah.Editor
{
    [InitializeOnLoad]
    sealed class PurrLocalServer : IPurrLocalServer
    {
        const string BuiltKey = "PurrNet.Cheetah.LocalServerBuilt"; // The build (PurrBuild.Serial) the server was made of
        const string Goes = "running";     // The server ends once this file of its folder is gone
        const string Opening = "opening";  // What its matches start with
        const int EndsWithin = 1000;       // Milliseconds it has to say goodbye to its players

        static readonly PurrLocalServer instance = new PurrLocalServer();

        static PurrLocalServer()
        {
            if (AssetDatabase.IsAssetImportWorkerProcess()) return;
            PurrRunner.LocalServer = instance;
            EditorApplication.playModeStateChanged -= PlayChanged;
            EditorApplication.playModeStateChanged += PlayChanged;
            AssemblyReloadEvents.beforeAssemblyReload += instance.Stop; // Scripts loaded in Play start the game over, and it with it
            EditorApplication.quitting += instance.Stop;
        }

        static void PlayChanged(PlayModeStateChange change)
        {
            if (change == PlayModeStateChange.EnteredEditMode || change == PlayModeStateChange.ExitingPlayMode) instance.Stop();
        }

        static string Folder => Path.Combine(PurrLibrary.OwnFolder, "Library", "Purr", "server");
        static string Program => Path.Combine(Folder, PurrServerBuild.DefaultExecutableName(Application.productName, Application.platform == RuntimePlatform.WindowsEditor));

        // The build Play makes before it starts, beside the game's: true where no open scene's runner starts a server.
        // One a scene loaded later has is built as it's started
        internal static bool ForPlay()
        {
            if (PurrLibrary.IsVirtualPlayer) return true;
            for (var i = 0; i < SceneManager.sceneCount; i++)
            {
                var scene = SceneManager.GetSceneAt(i);
                if (!scene.isLoaded) continue;
                foreach (var root in scene.GetRootGameObjects())
                {
                    foreach (var runner in root.GetComponentsInChildren<PurrRunner>())
                    {
                        if (!runner.enabled || !runner.StartsServer || PurrHostingGUI.OnNetwork(runner)) continue;
                        return PurrRunner.HostsHere(runner.port) || Build(out _);
                    }
                }
            }
            return true;
        }

        // The server of the game as it was last built: made again where that's another build. What's wrong is in the
        // Console, and `why` in a few words
        static bool Build(out string why)
        {
            why = null;
            var serial = PurrBuild.Serial;
            var made = SessionState.GetInt(BuiltKey, -1) == serial && File.Exists(Program);
            SessionState.SetInt(BuiltKey, serial); // One that fails isn't tried again until the game is another
            if (made || PurrServerBuild.BuildForPlay(Program)) return true;
            if (File.Exists(Program)) File.Delete(Program);
            why = "it couldn't be built. See the errors above in the Console.";
            return false;
        }

        Process process;
        bool said; // That it takes players
        readonly ConcurrentQueue<string> lines = new ConcurrentQueue<string>();
        readonly List<string> last = new List<string>(); // Its last few lines, for why it ended

        public bool running => process != null;
        public bool listens => process != null && said;
        public bool outdated => process != null && !PurrBuild.Building && PurrBuild.Serial != SessionState.GetInt(BuiltKey, 0);

        public string Run(PurrRunner runner, byte[] opening)
        {
            Stop();
            if (PurrLibrary.IsVirtualPlayer)
            {
                return "a virtual player can't build it. Set the PurrRunner's Start Server Flags to Editor, so the main editor runs the server, and join it from here.";
            }
            var authenticator = PurrMatchSettings.Authenticator(out var why);
            if (why != null || !Build(out why)) return why;
            var goes = Path.Combine(Folder, Goes);
            // Names in its own folder: a path with letters of another alphabet doesn't reach it on Windows
            var words = new StringBuilder("--one-match --udp-only --while " + Goes);
            words.Append(" --parent ").Append(Process.GetCurrentProcess().Id.ToString(CultureInfo.InvariantCulture));
            words.Append(" --port ").Append(runner.port.ToString(CultureInfo.InvariantCulture));
            words.Append(' ').Append(runner.ServerWords());
            if (PurrRunner.IsHere(runner.address)) words.Append(" --local");
            if (authenticator == null) words.Append(" --anonymous");
            try
            {
                File.WriteAllText(goes, "");
                if (opening.Length > 0)
                {
                    File.WriteAllBytes(Path.Combine(Folder, Opening), opening);
                    words.Append(" --opening ").Append(Opening);
                }
                var utf8 = new UTF8Encoding(false);
                var start = new ProcessStartInfo
                {
                    FileName = Program,
                    Arguments = words.ToString(),
                    WorkingDirectory = Folder,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                    StandardOutputEncoding = utf8,
                    StandardErrorEncoding = utf8,
                };
                start.EnvironmentVariables.Remove("PURR_HIDDEN"); // A test's, which a server takes for a run with an end
                var began = new Process { StartInfo = start };
                began.OutputDataReceived += Heard;
                began.ErrorDataReceived += Heard;
                PurrProcesses.Begin(began);
                process = began;
                began.BeginOutputReadLine();
                began.BeginErrorReadLine();
                return null;
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is System.ComponentModel.Win32Exception)
            {
                process = null;
                return e.Message;
            }
        }

        // On a thread of the process's own: one of an earlier server's says nothing of this one
        void Heard(object from, DataReceivedEventArgs line)
        {
            if (!string.IsNullOrEmpty(line.Data) && (process == null || ReferenceEquals(from, process))) lines.Enqueue(line.Data);
        }

        public string Ended()
        {
            if (process == null) return null;
            var ended = process.HasExited;
            if (ended) process.WaitForExit(); // ...and for the last of what it said
            while (lines.TryDequeue(out var line))
            {
                if (line.StartsWith("purr: dedicated server listening", StringComparison.Ordinal))
                {
                    said = true;
                    continue;
                }
                if (last.Count == 5) last.RemoveAt(0);
                last.Add(line);
                if (!ended) Debug.LogFormat(LogType.Log, LogOption.NoStacktrace, null, "Server: {0}", line);
            }
            if (!ended) return null;
            var code = process.ExitCode;
            var why = last.Count > 0 ? string.Join("\n", last) : $"it exited with code {code} and gave no reason";
            Forget();
            return why;
        }

        public void Stop()
        {
            if (process == null) return;
            try
            {
                File.Delete(Path.Combine(Folder, Goes));
                if (!process.WaitForExit(EndsWithin)) process.Kill();
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is InvalidOperationException || e is System.ComponentModel.Win32Exception)
            {
                // It ended meanwhile, or goes with the editor (--parent)
            }
            Forget();
        }

        void Forget()
        {
            process?.Dispose();
            process = null;
            said = false;
            last.Clear();
            while (lines.TryDequeue(out _)) { }
        }
    }
}
