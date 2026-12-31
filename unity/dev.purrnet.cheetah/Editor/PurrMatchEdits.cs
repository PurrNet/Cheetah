using System;
using System.Collections.Concurrent;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using System.Threading;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEngine;
using Debug = UnityEngine.Debug;

namespace PurrNet.Cheetah.Editor
{
    // Edits shared with everyone in a match. `purr edits` does the work, beside the editor
    // while its game plays: this carries the match's lines to it and its answers back (purr/embed.h), and shows what it
    // asks and tells.
    [InitializeOnLoad]
    internal static class PurrMatchEdits
    {
        static Tool tool;
        static bool ended;       // It did by itself, and isn't started again in this Play
        static PurrRunner runner; // Whose match the lines are of...
        static int match;         // ...by this name
        static bool accepts;      // The setting, as the tool has it
        static bool held;
        static string running, swaps, project; // What the match runs, what it's taking in, and the project's last build
        static string[] question;

        // The match takes the builds it is told to, and no longer the project's as they come
        internal static bool Active => held;
        // ...and its prefabs and scenes stay as they are, but where what everyone runs is the project's own build
        internal static bool KeepsMap => held && (PurrBuild.Building || PurrOptimizedPlay.Building || running != project);
        internal static bool Asking => question != null;
        // The window's title, the question, what a yes means, the three answers, and what each of them is
        internal static string Asked(int which) => question != null && which + 1 < question.Length ? Text(question[which + 1]) : "";

        static PurrMatchEdits()
        {
            PurrRunner.Stopped += gone => { if (gone == runner) Leave(); };
            // On a thread of its own the match nearly always runs a step as the editor updates, and says nothing then
            PurrRunner.StepEnded = of => { if (of == runner && tool != null) Carry(); };
            AssemblyReloadEvents.beforeAssemblyReload += () => End(true);
            EditorApplication.quitting += () => End(false);
            EditorApplication.playModeStateChanged += change =>
            {
                if (change != PlayModeStateChange.EnteredEditMode) return;
                End(false);
                ended = false;
            };
            EditorApplication.update += Tick;
        }

        static void Tick()
        {
            if (tool != null) Hear();
            var plays = EditorApplication.isPlaying ? PurrRunner.current : null;
            if (plays == null || !plays.running) return;
            if (tool == null && !Start()) return;
            if (accepts != PurrSettings.instance.takeHostEdits)
            {
                accepts = !accepts;
                tool.Tell("\talways\t" + (accepts ? 1 : 0));
            }
            if (runner != plays)
            {
                Leave();
                runner = plays;
                match++;
            }
            Carry();
        }

        // What the match says, to the tool
        static void Carry()
        {
            while (runner.EditsNext() is string line)
            {
                Follow(line);
                tool.Tell(match + "\t" + line);
            }
        }

        // What the match says it runs
        static void Follow(string line)
        {
            var said = line.Split(new[] { '\t' }, 3);
            switch (said[0])
            {
                case "hold":
                    held = true;
                    Runs(said[1]);
                    break;
                case "release":
                    held = false;
                    break;
                case "swap":
                    swaps = said[1];
                    break;
                case "took" when said[1] == "" && swaps != null:
                    Runs(swaps);
                    break;
                case "runs":
                    Runs(said[1]);
                    break;
            }
        }

        static void Runs(string simulation)
        {
            running = simulation;
            swaps = null;
            if (PurrLibrary.IsVirtualPlayer) project = Simulation(PurrLibrary.PlayFolder); // Its main editor's, which built it since
        }

        // What the tool says
        static void Hear()
        {
            while (tool.said.TryDequeue(out var line))
            {
                var at = line.IndexOf('\t');
                var said = line.Substring(at + 1);
                if (at > 0 && (runner == null || line.Substring(0, at) != match.ToString())) continue; // Of one that's over
                if (at > 0 && runner.EditsTake(said)) continue;
                var fields = said.Split('\t');
                switch (fields[0])
                {
                    case "ask":
                        question = fields;
                        PurrEditsPrompt.Open();
                        break;
                    case "dismiss":
                        question = null;
                        PurrEditsPrompt.Dismiss();
                        break;
                    case "note" when fields[1] != "":
                        PurrBuild.Notify(Text(fields[1]));
                        break;
                    case "warn":
                        PurrBuild.Notify("An edit of the match needs you. See the Console");
                        Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}", "Purr: " + Text(fields[1]));
                        break;
                }
            }
            if (!tool.Ended(out var why)) return;
            End(false);
            ended = true;
            Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "{0}", "Purr: the edits of this match's players aren't shared any more, as `purr edits` ended"
                + (why == "" ? "" : ": " + why) + ". Stop Play and press it again.");
        }

        static string Text(string field) => field.Replace('\v', '\n');

        internal static void Answer(string answer)
        {
            if (!Asking) return;
            question = null;
            if (answer == "always")
            {
                PurrSettings.instance.takeHostEdits = accepts = true;
                PurrSettings.instance.Save();
            }
            tool?.Tell("\tanswer\t" + answer);
        }

        // ---- The project's builds, while its game plays ----

        internal static void Built()
        {
            project = Simulation(PurrLibrary.PlayFolder);
            tool?.Tell(LastBuild);
            if (!held) PurrRunner.CheckBuild(); // The match takes it by itself
        }

        static string LastBuild => string.Join("\t", "", "built", PurrSettings.ProjectFolder, PurrLibrary.PlayFolder, "--assets", "Assets")
            + PurrOptimizedPlay.Flags.Replace(' ', '\t');

        // The simulation a build is of, "" where it doesn't say
        internal static string Simulation(string folder)
        {
            const string prefix = "#define PURR_SIMULATION_ID \"";
            try
            {
                foreach (var line in File.ReadLines(Path.Combine(folder, "gen", "game_identity.c")))
                    if (line.StartsWith(prefix, StringComparison.Ordinal)) return line.Substring(prefix.Length).TrimEnd('"');
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { } // None was built yet
            return "";
        }

        // ---- The tool ----

        static bool Start()
        {
            if (ended || PurrSettings.Find(out _) is not string purr) return false; // With no purr there's no build to share, which says so
            var info = new ProcessStartInfo
            {
                FileName = purr,
                Arguments = "edits Library/Purr/edits --unity --messages json",
                WorkingDirectory = PurrSettings.ProjectFolder,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardInput = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardOutputEncoding = Encoding.UTF8,
                StandardErrorEncoding = Encoding.UTF8,
            };
            info.EnvironmentVariables.Remove(PurrConsensusRegistration.PublisherVariable);
            tool = new Tool(info);
            accepts = PurrSettings.instance.takeHostEdits;
            tool.Tell("\talways\t" + (accepts ? 1 : 0));
            project = Simulation(PurrLibrary.PlayFolder);
            tool.Tell(LastBuild); // The last that was whole, whatever is saved or being built now
            return true;
        }

        // Its match is over, or another's begins
        static void Leave()
        {
            if (runner is null) return;
            runner = null;
            held = false;
            question = null;
            PurrEditsPrompt.Dismiss();
            tool?.Tell(match + "\tover");
        }

        static void End(bool waits)
        {
            Leave();
            tool?.End(waits);
            tool = null;
        }

        // `purr edits` under way: started, written to and read from off the main thread
        sealed class Tool
        {
            readonly BlockingCollection<string> lines = new BlockingCollection<string>();
            readonly PurrOutput heard = new PurrOutput();
            readonly Thread thread;
            int code;      // What the tool ended with
            string failed; // ...or why it couldn't be started, written to or read from
            internal readonly ConcurrentQueue<string> said = new ConcurrentQueue<string>();

            internal Tool(ProcessStartInfo info)
            {
                thread = new Thread(() => Run(info)) { IsBackground = true, Name = "purr edits" };
                thread.Start();
            }

            internal void Tell(string line)
            {
                try { lines.Add(line); }
                catch (InvalidOperationException) { } // It ended by itself, as Hear says
            }

            internal bool Ended(out string why)
            {
                why = "";
                if (thread.IsAlive) return false;
                if (failed != null) heard.Error(failed);
                else heard.Ended("it", code);
                why = string.Join("\n", heard.messages.Where(m => m.Error).Select(m => m.text)).TrimEnd('.');
                return true;
            }

            // `waits`: the scripts are about to be loaded again, which this thread would be ended by
            internal void End(bool waits)
            {
                Tell("\tover");
                lines.CompleteAdding();
                if (waits) thread.Join(2000);
            }

            void Run(ProcessStartInfo info)
            {
                try
                {
                    using var process = new Process { StartInfo = info };
                    process.OutputDataReceived += (_, e) =>
                    {
                        if (e.Data != null) said.Enqueue(e.Data);
                        else lines.CompleteAdding(); // It ended
                    };
                    process.ErrorDataReceived += (_, e) => { heard.Line(e.Data); };
                    PurrProcesses.Begin(process);
                    process.BeginOutputReadLine();
                    process.BeginErrorReadLine();
                    var input = process.StandardInput.BaseStream; // Its writer has the system's encoding and not UTF-8
                    foreach (var line in lines.GetConsumingEnumerable())
                    {
                        var bytes = Encoding.UTF8.GetBytes(line + "\n");
                        input.Write(bytes, 0, bytes.Length);
                        input.Flush();
                    }
                    input.Close();
                    process.WaitForExit();
                    code = process.ExitCode;
                }
                catch (Exception e) when (e is IOException || e is InvalidOperationException || e is System.ComponentModel.Win32Exception)
                {
                    failed = e.Message;
                }
            }
        }
    }
}
