using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEngine;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // Where a name of the schedule is written: its file by its path in the project (Assets/... for the game's own,
    // Library/Purr/... for what the build wrote of the prefabs and scenes), and its line and column there, 0 for none
    public struct PurrPlace
    {
        public string file;
        public int line, column;

        public bool Known => !string.IsNullOrEmpty(file);

        public override string ToString()
        {
            return line > 0 ? $"{file}:{line}" : file ?? "";
        }
    }

    // A piece of one line of the schedule: its text, and for a name written somewhere, where a click on it goes.
    // `tip`: what the piece says when pointed at, where that is more than its place (a hint's own words).
    public struct PurrSpan
    {
        public string text;
        public PurrPlace place;
        public string tip;
    }

    // The schedule purr writes beside each build of the editor's (Library/Purr/schedule.json), and says when asked
    // (`purr schedule --json`): every system with what it says of its threads, and the hints of what a line costs its
    // method, held to it. Its lines, nearly all of the file, are only for who shows them (PurrScheduleLines): each build
    // reads the rest. Files are by their paths in the project.
    [Serializable]
    class PurrScheduleFile
    {
#pragma warning disable 0649 // Read by JsonUtility
        // A system, a handler or a view: its C# name and place, its name in Purr, and "on one thread: ..." or "across
        // threads: ..." where the schedule says either
        [Serializable]
        public sealed class Named
        {
            public string name, purr, file, kind, threads;
            public int line, column;
        }

        // A hint: `asked` where only the schedule decides it, and the compile of the C# said nothing. `methods`: those the
        // schedule keeps on one thread for it. `schedule`: of a mistake, what the schedule says of the first.
        [Serializable]
        public sealed class Hint
        {
            public string id, file, message, schedule;
            public bool asked;
            public int line, column;
            public string[] methods, purr;
        }

        // A use of a reference nothing tested, as the line of the IDEs' file that says it (PurrIde)
        [Serializable]
        public sealed class Use
        {
            public string ide;
        }

        public int format;
        public Named[] systems;
        public Hint[] hints, mistakes;
        public Use[] untested;
#pragma warning restore 0649

        const int Format = 1;

        public static string Written => Path.Combine(PurrLibrary.BuildFolder, "schedule.json");

        // The last build's, or null where it left none: it failed, or is writing it
        public static PurrScheduleFile Read() => Read<PurrScheduleFile>();

        protected static T Read<T>() where T : PurrScheduleFile
        {
            try
            {
                return File.Exists(Written) ? Parse<T>(File.ReadAllText(Written)) : null;
            }
            catch (Exception)
            {
                return null;
            }
        }

        // Null for a text that is no schedule of this package's purr
        public static PurrScheduleFile Parse(string json) => Parse<PurrScheduleFile>(json);

        protected static T Parse<T>(string json) where T : PurrScheduleFile
        {
            T made;
            try
            {
                made = JsonUtility.FromJson<T>(json);
            }
            catch (Exception)
            {
                return null;
            }
            if (made == null || made.format != Format) return null;
            foreach (var system in made.systems) system.file = PurrSchedule.InProject(system.file);
            foreach (var hint in made.hints) hint.file = PurrSchedule.InProject(hint.file);
            foreach (var hint in made.mistakes) hint.file = PurrSchedule.InProject(hint.file);
            return made;
        }
    }

    // The whole of it, its lines in pieces, in C#'s names, each name and place with where it is written
    // (compiler/src/schedule_text.h)
    [Serializable]
    sealed class PurrScheduleLines : PurrScheduleFile
    {
#pragma warning disable 0649 // Read by JsonUtility
        [Serializable]
        public sealed class Line
        {
            public Span[] spans;
        }

        [Serializable]
        public sealed class Span
        {
            public string text, file, tip;
            public int line, column;
        }

        public Line[] lines;
#pragma warning restore 0649

        public static new PurrScheduleLines Read() => Read<PurrScheduleLines>();
        public static new PurrScheduleLines Parse(string json) => Parse<PurrScheduleLines>(json);

        public PurrSpan[][] Spans()
        {
            return lines.Select(line => line.spans.Select(span => new PurrSpan
            {
                text = span.text, tip = string.IsNullOrEmpty(span.tip) ? null : span.tip,
                place = string.IsNullOrEmpty(span.file) ? default : new PurrPlace { file = PurrSchedule.InProject(span.file), line = span.line, column = span.column },
            }).ToArray()).ToArray();
        }
    }

    // The game's schedule as purr says it: the systems a tick runs, each one's stage, what it reads and writes, which it
    // waits for and why, which it runs alongside, and each event's handlers, all in C#'s names (PurrScheduleLines). It is
    // read from the file the last build left, and nothing is started. Where there is none (the game didn't build) purr is
    // asked while the editor goes on (Start, then Poll), which is how a window shows it, or waited for (Now): it checks the
    // game, says what is wrong and writes nothing. Under it the window lists what the schedule has nothing of, the lines of
    // the game's classes that only show (ShownLines).
    public static class PurrSchedule
    {
        // From the project's folder, as the build runs purr: what it says names the project's files as Unity does
        const string Arguments = "schedule Assets --assets Assets --dev --json";

        // purr checks the game here and builds nothing: one that takes longer hangs, and is ended
        const int LimitSeconds = 120;

        static Process process;
        static ConcurrentQueue<string> said, complained; // What the run going on has printed, and its errors
        static double startedAt;
        static string shown = ""; // What the lines are of (Stamp)
        static PurrSpan[][] lines = Array.Empty<PurrSpan[]>();

        /// <summary>Whether purr is being asked for the schedule now.</summary>
        public static bool Running => process != null;

        /// <summary>Whether purr failed to give a schedule. The lines then hold its error.</summary>
        public static bool Failed { get; private set; }

        /// <summary>When the schedule was loaded, or that there is none.</summary>
        public static string State { get; private set; } = "not asked for yet";

        /// <summary>The schedule's text, with C# names.</summary>
        public static string Text { get; private set; } = "";

        /// <summary>The schedule's lines, split into plain text and names that link to code.</summary>
        public static IReadOnlyList<PurrSpan[]> Lines => lines;

        /// <summary>
        /// The view lines of simulated classes, which are not part of any tick. Empty if there are none.
        /// </summary>
        public static IReadOnlyList<PurrSpan[]> ShownLines => shownLines;

        /// <summary>Everything the window shows: the schedule, then the view lines.</summary>
        public static IReadOnlyList<PurrSpan[]> All => all;

        /// <summary>The text that the window's Copy button copies.</summary>
        public static string AllText => shownLines.Length == 0 ? Text
            : Text + "\n\n" + string.Join("\n", shownLines.Select(line => string.Concat(line.Select(span => span.text))));

        static PurrSpan[][] shownLines = Array.Empty<PurrSpan[]>(), all = Array.Empty<PurrSpan[]>();

        /// <summary>Whether the game was built after the schedule was loaded, and nothing is running now.</summary>
        public static bool Outdated => process == null && !PurrBuild.Building && shown != Stamp();

        // What a schedule is of: the build it follows, by the editor's count of them and by when the outline was
        // written (a build made by hand, with purr in a terminal, writes it too)
        static string Stamp()
        {
            var outline = Path.Combine(PurrLibrary.BuildFolder, "outline.json");
            return PurrBuild.Builds + "|" + (File.Exists(outline) ? File.GetLastWriteTimeUtc(outline).Ticks : 0);
        }

        /// <summary>Whether the schedule was read from the last build.</summary>
        public static bool FromBuild { get; private set; }

        // The schedule as the last build left it. A build that failed leaves none.
        static bool Read()
        {
            var written = PurrScheduleLines.Read();
            if (written == null) return false;
            Took(written);
            FromBuild = true;
            State += ", from the last build";
            return true;
        }

        /// <summary>
        /// Loads the last build's schedule, or asks purr for it in the background (see <see cref="Poll"/>). Returns
        /// false if it can't, with the reason in the lines.
        /// </summary>
        public static bool Start()
        {
            if (process != null) return true;
            shown = Stamp();
            if (Read()) return true;
            FromBuild = false;
            var purr = PurrSettings.Find(out var where);
            if (purr == null)
            {
                Took(1, new List<string>(), new List<string> { where });
                return false;
            }
            var start = new ProcessStartInfo
            {
                FileName = purr,
                Arguments = Arguments,
                WorkingDirectory = PurrSettings.ProjectFolder,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardInput = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
            };
            // This run's own, so a line an ended run still had to say is none of this one's
            var text = said = new ConcurrentQueue<string>();
            var errors = complained = new ConcurrentQueue<string>();
            try
            {
                var started = new Process { StartInfo = start };
                started.OutputDataReceived += (_, e) => { if (e.Data != null) text.Enqueue(e.Data); };
                started.ErrorDataReceived += (_, e) => { if (e.Data != null) errors.Enqueue(e.Data); };
                PurrProcesses.Begin(started);
                started.StandardInput.Close();
                started.BeginOutputReadLine();
                started.BeginErrorReadLine();
                process = started;
            }
            catch (Exception e)
            {
                Took(1, new List<string>(), new List<string> { $"can't start {purr} ({where}): {e.Message}" });
                return false;
            }
            startedAt = EditorApplication.timeSinceStartup;
            return true;
        }

        /// <summary>Returns true once the schedule asked for with <see cref="Start"/> has arrived.</summary>
        public static bool Poll()
        {
            if (process == null) return false;
            if (!process.HasExited && EditorApplication.timeSinceStartup - startedAt < LimitSeconds) return false;
            End(!process.HasExited);
            return true;
        }

        /// <summary>Loads the schedule and waits for it. Returns false if there is none.</summary>
        public static bool Now()
        {
            if (!Start()) return false;
            if (process == null) return !Failed; // The build's own text, read already
            var left = LimitSeconds - (EditorApplication.timeSinceStartup - startedAt);
            bool ended;
            try
            {
                ended = process.WaitForExit((int)(Math.Max(1, left) * 1000));
            }
            catch (Exception)
            {
                ended = false;
            }
            End(!ended);
            return !Failed;
        }

        // The run going on has ended, or (`late`) is ended here
        static void End(bool late)
        {
            var code = 1;
            var errors = new List<string>();
            try
            {
                if (late)
                {
                    process.Kill();
                    errors.Add($"purr was stopped after {LimitSeconds} seconds. Run `purr {Arguments}` in the project folder to see where it hangs");
                }
                else
                {
                    process.WaitForExit(); // ...for the last of what it said
                    code = process.ExitCode;
                }
            }
            catch (Exception e)
            {
                code = 1;
                errors.Add("purr ended unexpectedly: " + e.Message);
            }
            process.Dispose();
            process = null;
            var text = new List<string>();
            while (said.TryDequeue(out var line)) text.Add(line);
            while (complained.TryDequeue(out var line)) errors.Add(line);
            Took(code, text, errors);
        }

        // purr ended with `code`, having printed `text` and said `errors`
        static void Took(int code, List<string> text, List<string> errors)
        {
            var made = code == 0 ? PurrScheduleLines.Parse(string.Join("\n", text)) : null;
            if (made != null)
            {
                Took(made);
                return;
            }
            if (code == 0) errors.Add($"purr's schedule isn't one this package can read. Use the purr this package downloads: clear the path in Project Settings > PurrNet Cheetah");
            // What it said instead: a game's errors are in the Console too, at their lines
            else errors.AddRange(text);
            Failed = true;
            lines = errors.Select(line => new[] { new PurrSpan { text = line } }).ToArray();
            shownLines = Array.Empty<PurrSpan[]>();
            all = lines;
            Text = string.Join("\n", errors);
            State = "no schedule, see the errors";
        }

        static void Took(PurrScheduleLines made)
        {
            Failed = false;
            lines = made.Spans();
            Text = string.Join("\n", lines.Select(line => string.Concat(line.Select(span => span.text))));
            // ...and under them the lines of the game's classes that only show, which no tick runs
            shownLines = Shown();
            all = shownLines.Length == 0 ? lines : lines.Concat(new[] { Array.Empty<PurrSpan>() }).Concat(shownLines).ToArray();
            State = $"as of {DateTime.Now:HH:mm:ss}";
        }

#pragma warning disable 0649 // Read from files, by JsonUtility
        [Serializable]
        sealed class Facts
        {
            public Identity[] identities;
        }

        // A simulated class: its name in C#, and where it is written
        [Serializable]
        sealed class Identity
        {
            public string @class, file;
            public ShownLine[] shown;
        }

        // A run of lines of a simulated class that only shows: the method it is written in, its
        // first line and how many they are, whether it is shown once or kept true, and what it is handed, reads from the
        // object, or follows
        [Serializable]
        sealed class ShownLine
        {
            public string timing, method, file;
            public int line, lines;
            public Handed[] values;
            public string[] reads, follows;
        }

        [Serializable]
        sealed class Handed
        {
            public string name;
        }
#pragma warning restore 0649

        // The shown lines, as the window lists them under the schedule: what the two timings mean, then each method that has
        // some, by its class, and each run of lines in the order written, as a link to its line. They are the lowering's
        // facts of each assembly (Library/Purr/csharp/<assembly>.identities.json): purr has nothing of them.
        static PurrSpan[][] Shown()
        {
            var shown = new List<(string method, string file, ShownLine line)>();
            var folder = Path.Combine(PurrSettings.ProjectFolder, PurrCSharp.Folder);
            foreach (var written in Directory.Exists(folder) ? Directory.GetFiles(folder, "*.identities.json") : Array.Empty<string>())
            {
                Facts facts;
                try
                {
                    facts = JsonUtility.FromJson<Facts>(File.ReadAllText(written));
                }
                catch (Exception)
                {
                    continue; // Being written: the build after it is shown
                }
                foreach (var identity in facts?.identities ?? Array.Empty<Identity>())
                {
                    foreach (var line in identity.shown ?? Array.Empty<ShownLine>())
                    {
                        if (string.IsNullOrEmpty(line.method) || line.timing != "once" && line.timing != "kept") continue;
                        shown.Add((identity.@class.Replace('+', '.') + "." + line.method, InProject(string.IsNullOrEmpty(line.file) ? identity.file : line.file), line));
                    }
                }
            }
            var listed = new List<PurrSpan[]>();
            if (shown.Count == 0) return listed.ToArray();
            PurrSpan[] Plain(string text) => new[] { new PurrSpan { text = text } };
            listed.Add(Plain("Views and raises: plain C# that runs on each machine showing the object, outside the simulation."));
            listed.Add(Plain("  shown once: plays in the frame after its tick, even if that tick was a wrong prediction"));
            listed.Add(Plain("  kept true:  runs when the object first shows, and each frame a field it reads has changed"));
            string method = null;
            foreach (var (named, file, line) in shown.OrderBy(one => one.method, StringComparer.Ordinal).ThenBy(one => one.line.line))
            {
                if (named != method)
                {
                    method = named;
                    listed.Add(Plain("  " + named));
                }
                string says;
                if (line.timing == "kept")
                {
                    says = "kept true, follows " + string.Join(", ", line.follows ?? Array.Empty<string>());
                }
                else
                {
                    var handed = (line.values ?? Array.Empty<Handed>()).Select(value => value.name).ToArray();
                    says = "shown once" + (line.lines > 1 ? $", {line.lines} lines" : "") + (handed.Length > 0 ? ", takes " + string.Join(", ", handed) : "");
                    if (line.reads != null && line.reads.Length > 0) says += ", reads " + string.Join(", ", line.reads) + " from the object";
                }
                var place = string.IsNullOrEmpty(file) || line.line <= 0 ? default : new PurrPlace { file = file, line = line.line };
                listed.Add(new[]
                {
                    new PurrSpan { text = "    " },
                    new PurrSpan { text = place.Known ? $"{Path.GetFileName(file)}:{line.line}" : "line " + line.line, place = place },
                    new PurrSpan { text = "  " + says },
                });
            }
            return listed.ToArray();
        }

        // A path by the project's folder, where it is in it
        internal static string InProject(string file)
        {
            if (string.IsNullOrEmpty(file)) return file;
            var path = file.Replace('\\', '/');
            var project = PurrSettings.ProjectFolder.Replace('\\', '/').TrimEnd('/') + "/";
            return path.StartsWith(project, StringComparison.OrdinalIgnoreCase) ? path.Substring(project.Length) : path;
        }

        /// <summary>The full path of a place's file.</summary>
        public static string FullPath(PurrPlace place)
        {
            return Path.IsPathRooted(place.file) ? place.file : Path.Combine(PurrSettings.ProjectFolder, place.file);
        }

        /// <summary>
        /// Opens a place in the code editor, or selects it in the Project window. Returns false if its file is gone.
        /// </summary>
        public static bool Open(PurrPlace place)
        {
            if (!place.Known) return false;
            var full = FullPath(place);
            if (!File.Exists(full)) return false;
            var asset = Path.IsPathRooted(place.file) ? null : AssetDatabase.LoadMainAssetAtPath(place.file);
            if (asset is MonoScript) return AssetDatabase.OpenAsset(asset, Math.Max(place.line, 1), Math.Max(place.column, 0));
            if (full.EndsWith(".cs", StringComparison.OrdinalIgnoreCase) || full.EndsWith(".purr", StringComparison.OrdinalIgnoreCase))
            {
                return UnityEditorInternal.InternalEditorUtility.OpenFileAtLineExternal(full, Math.Max(place.line, 1), Math.Max(place.column, 0));
            }
            if (asset == null) return false;
            Selection.activeObject = asset;
            EditorGUIUtility.PingObject(asset);
            return true;
        }
    }
}
