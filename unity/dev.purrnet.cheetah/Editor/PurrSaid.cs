using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Text;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using Debug = UnityEngine.Debug;

namespace PurrNet.Cheetah.Editor
{
    // One line of what purr says with `--messages json`: how far a build is, or something that
    // needs fixing with the project's file and line it's about. JsonUtility's fields, named as purr names them.
    [Serializable]
    internal sealed class PurrSaid
    {
#pragma warning disable 0649 // Set by JsonUtility
        public string @event;
        public string severity, code, file, text, shown; // A message. `shown` is all of it, as a terminal has it
        public int line, column;
        public string step, detail; // Progress
        public int done, of;
        public PurrRead[] reads; // The end: what a change to makes what was made old
#pragma warning restore 0649

        internal bool Error => severity == "error";

        // The progress, for a bar or a task: "compiling C/C++ 3/12: game.c"
        internal string Step => step + (of > 0 ? $" {done}/{of}" : "") + (string.IsNullOrEmpty(detail) ? "" : ": " + detail);
        internal float Fraction => of > 0 ? Mathf.Clamp01(done / (float)of) : 0f;

        // The file by its path in the project, or null for none and for one outside it
        internal string ProjectFile
        {
            get
            {
                if (string.IsNullOrEmpty(file)) return null;
                var project = PurrSettings.ProjectFolder.Replace('\\', '/').TrimEnd('/') + "/";
                return file.StartsWith(project, StringComparison.OrdinalIgnoreCase) ? file.Substring(project.Length) : null;
            }
        }

        internal static PurrSaid Read(string line)
        {
            if (string.IsNullOrEmpty(line) || line[0] != '{') return null;
            try
            {
                return JsonUtility.FromJson<PurrSaid>(line);
            }
            catch (ArgumentException)
            {
                return null; // Cut short: purr was ended as it wrote it
            }
        }

        // Several kept as one text (SessionState), and read back
        internal static string Keep(IEnumerable<PurrSaid> all)
        {
            var text = new StringBuilder();
            foreach (var said in all) text.Append(JsonUtility.ToJson(said)).Append('\n');
            return text.ToString();
        }

        internal static List<PurrSaid> Kept(string text)
        {
            var all = new List<PurrSaid>();
            foreach (var line in text.Split('\n'))
            {
                var said = Read(line);
                if (said != null) all.Add(said);
            }
            return all;
        }

        // Puts it in the Console at its file and line, `more` after its words. One naming no file goes in as a
        // compiler message too, with none, so what takes its identifier's entries away takes it.
        internal void Log(int identifier, string more = "")
        {
            var message = (shown.StartsWith("purr: ", StringComparison.Ordinal) ? shown : "purr: " + shown) + more;
            var path = ProjectFile;
            if (PurrBuild.LogLocated(message, path ?? "", line, column, Error, identifier)) return;
            var asset = path != null ? AssetDatabase.LoadMainAssetAtPath(path) : null;
            Debug.LogFormat(Error ? LogType.Error : LogType.Warning, LogOption.NoStacktrace, asset, "{0}", message);
        }
    }

    // A file purr read, or a folder and how the names of those it reads there end. JsonUtility's fields, as above
    [Serializable]
    internal sealed class PurrRead
    {
#pragma warning disable 0649
        public string file, kinds;
#pragma warning restore 0649

        [NonSerialized] string[] ends;

        // Whether it's a folder's. JsonUtility has "" for none, and every name ends with that
        internal bool Folder => !string.IsNullOrEmpty(kinds) || file.EndsWith("/", StringComparison.Ordinal);

        // Whether it's a folder of Unity's assets: the project's, or one of its packages'
        internal bool Assets => !string.IsNullOrEmpty(kinds) && kinds.Contains(".unity");

        // Whether the file at `path`, whole and with '/', is one of these
        internal bool Has(string path)
        {
            if (!Folder) return string.Equals(path, file, StringComparison.OrdinalIgnoreCase);
            if (path.Length <= file.Length || !path.StartsWith(file, StringComparison.OrdinalIgnoreCase)
                || path[file.EndsWith("/", StringComparison.Ordinal) ? file.Length - 1 : file.Length] != '/') return false;
            foreach (var end in ends ??= (kinds ?? "").Split(' '))
                if (path.EndsWith(end, StringComparison.OrdinalIgnoreCase)) return true;
            return false;
        }

        // Whether the folder at `path`, whole and with '/' to its end, has this in it or may have had files of it
        internal bool In(string path) => file.StartsWith(path, StringComparison.OrdinalIgnoreCase)
            || (Folder && path.StartsWith(file.TrimEnd('/') + "/", StringComparison.OrdinalIgnoreCase));
    }

    // What a run of purr said. Any thread hands it a line; only the main thread asks what the lines say, and they're read
    // then: a process's reader has lines to hand on after the editor has quit, when Unity's JsonUtility is gone and a call
    // of it ends the editor in a crash.
    internal sealed class PurrOutput
    {
        readonly ConcurrentQueue<string> unread = new ConcurrentQueue<string>();
        readonly List<PurrSaid> fixes = new List<PurrSaid>();
        // Lines that aren't purr's messages: the last words of a crash, or of a purr too old to have them
        readonly StringBuilder other = new StringBuilder();
        PurrSaid progress;
        PurrRead[] reads;

        // What needs fixing, errors and warnings. The rest of what purr says isn't for the Console.
        internal List<PurrSaid> messages
        {
            get
            {
                Read();
                return fixes;
            }
        }

        // The latest
        internal PurrSaid Progress
        {
            get
            {
                Read();
                return progress;
            }
        }

        // Null for a run that didn't end by itself
        internal PurrRead[] Reads
        {
            get
            {
                Read();
                return reads;
            }
        }

        internal bool Failed => messages.Exists(m => m.Error);
        internal int Unread => unread.Count;

        internal void Line(string line)
        {
            if (!string.IsNullOrWhiteSpace(line)) unread.Enqueue(line);
        }

        void Read()
        {
            while (unread.TryDequeue(out var line))
            {
                var said = PurrSaid.Read(line);
                if (said == null) other.Append('\n').Append(line);
                else if (said.@event == "progress") progress = said;
                else if (said.@event == "end") reads = said.reads;
                else if (said.@event == "message" && said.severity != "info") fixes.Add(said);
            }
        }

        // An error of the editor's own, about running purr
        internal void Error(string text) =>
            messages.Add(new PurrSaid { @event = "message", severity = "error", text = text, shown = "purr: error: " + text });

        internal void Warning(string text) =>
            messages.Add(new PurrSaid { @event = "message", severity = "warning", text = text, shown = "purr: warning: " + text });

        // `what` ended with `code`. One that failed has an error to show for it, whatever ended it.
        internal void Ended(string what, int code)
        {
            if (code == 0 || Failed) return;
            Error($"{what} failed with exit code {(code < 0 ? $"0x{code:X8}" : code.ToString())}" + (other.Length > 0 ? ":" + other : " and gave no reason"));
        }

        // All of it as text: the errors alone, or the warnings too
        internal string Text(bool warnings)
        {
            var text = new List<string>();
            foreach (var said in messages)
            {
                if (warnings || said.Error) text.Add(said.shown);
            }
            return string.Join("\n", text);
        }

        // The last progress in a log purr is writing, or null: what it's at now
        internal static PurrSaid Latest(string log)
        {
            using var stream = new FileStream(log, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            stream.Position = Math.Max(0, stream.Length - 4096);
            using var reader = new StreamReader(stream);
            var lines = reader.ReadToEnd().Split('\n');
            for (var i = lines.Length - 2; i >= 0; i--)
            {
                var said = PurrSaid.Read(lines[i]);
                if (said != null && said.@event == "progress") return said;
            }
            return null;
        }
    }

    // A run of purr the editor waits for, with a progress bar where someone is there to see it
    static class PurrRun
    {
        // Runs purr in the project's folder, so the paths in what it says are the project's (Assets/...). `what` is what
        // it builds, for a message and the bar. False where it failed: `heard` has the error, one of its own where purr
        // couldn't be started, ran past `limit` seconds or gave none.
        internal static bool Wait(string purr, string where, string arguments, string what, int limit, PurrOutput heard,
            Action<ProcessStartInfo> prepare = null)
        {
            var utf8 = new UTF8Encoding(false);
            var start = new ProcessStartInfo
            {
                FileName = purr,
                Arguments = arguments + " --messages json",
                WorkingDirectory = PurrSettings.ProjectFolder,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardInput = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardOutputEncoding = utf8,
                StandardErrorEncoding = utf8,
            };
            prepare?.Invoke(start);
            using var process = new Process { StartInfo = start };
            process.OutputDataReceived += (_, e) => heard.Line(e.Data);
            process.ErrorDataReceived += (_, e) => heard.Line(e.Data);
            try
            {
                PurrProcesses.Begin(process);
            }
            catch (Exception e)
            {
                heard.Error($"can't start {purr} ({where}) for {what}: {e.Message}");
                return false;
            }
            process.StandardInput.Close();
            process.BeginOutputReadLine();
            process.BeginErrorReadLine();
            var watch = Stopwatch.StartNew();
            try
            {
                while (!process.WaitForExit(100))
                {
                    if (watch.Elapsed.TotalSeconds > limit)
                    {
                        try
                        {
                            process.Kill();
                        }
                        catch (Exception)
                        {
                            // It ended meanwhile
                        }
                        heard.Error($"{what} was stopped after {limit} seconds. Run `purr {arguments}` in the project folder to see where it hangs");
                        return false;
                    }
                    if (Application.isBatchMode) continue;
                    var progress = heard.Progress;
                    EditorUtility.DisplayProgressBar("PurrNet Cheetah: " + what, progress?.Step ?? "Starting", progress?.Fraction ?? 0f);
                }
                process.WaitForExit(); // ...and for the last of what it said
            }
            finally
            {
                if (!Application.isBatchMode) EditorUtility.ClearProgressBar();
            }
            heard.Ended(what, process.ExitCode);
            return process.ExitCode == 0;
        }
    }
}
