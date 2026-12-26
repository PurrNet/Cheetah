using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.Compilation;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The last waits after a change, for a report of a slow one: Unity's compiles, its script reloads and purr's
    // builds, a line each in Library/Purr/times.tsv. Project Settings > PurrNet Cheetah > Copy build times puts them
    // on the clipboard. They name no file and no path, and none of the project's own assemblies.
    [InitializeOnLoad]
    static class PurrTimes
    {
        const int Kept = 50;
        const string CompileKey = "PurrNet.Cheetah.Times.Compile"; // When the compile going on started
        const string EndedKey = "PurrNet.Cheetah.Times.Ended";     // "<started> <ended> <errors>": one that ended, not written yet
        const string ReloadKey = "PurrNet.Cheetah.Times.Reload";   // When the script reload going on started
        static readonly object writing = new object();
        static bool failed; // An assembly of the compile going on has an error

        internal static string Record; // The rows' file, kept here since a thread of our own writes them

        static PurrTimes()
        {
            Record = Path.Combine(PurrLibrary.BuildFolder, "times.tsv");
            if (AssetDatabase.IsAssetImportWorkerProcess() || PurrLibrary.IsVirtualPlayer) return;
            CompilationPipeline.compilationStarted += _ =>
            {
                failed = false;
                SessionState.SetString(CompileKey, Now());
            };
            CompilationPipeline.assemblyCompilationFinished += (_, said) => failed |= said.Any(m => m.type == CompilerMessageType.Error);
            CompilationPipeline.compilationFinished += _ =>
            {
                var started = SessionState.GetString(CompileKey, "");
                SessionState.EraseString(CompileKey);
                if (started == "") return;
                SessionState.SetString(EndedKey, $"{started} {Now()} {(failed ? 1 : 0)}");
                EditorApplication.delayCall += Compiled; // Where no reload follows: one takes this with it, and writes it after
            };
            AssemblyReloadEvents.beforeAssemblyReload += () => SessionState.SetString(ReloadKey, Now());
            AssemblyReloadEvents.afterAssemblyReload += () =>
            {
                Compiled();
                var started = SessionState.GetString(ReloadKey, "");
                SessionState.EraseString(ReloadKey);
                if (started != "") Add(Ticks(started), DateTime.UtcNow.Ticks, "Script reload", "");
            };
        }

        static string Now() => DateTime.UtcNow.Ticks.ToString(CultureInfo.InvariantCulture);

        static long Ticks(string text) => long.TryParse(text, NumberStyles.None, CultureInfo.InvariantCulture, out var ticks) ? ticks : 0;

        static void Compiled()
        {
            var said = SessionState.GetString(EndedKey, "").Split(' ');
            SessionState.EraseString(EndedKey);
            if (said.Length != 3) return;
            long started = Ticks(said[0]), ended = Ticks(said[1]);
            var profile = Path.Combine(PurrLibrary.ProjectFolder, "Library/Bee/fullprofile.json");
            var errors = said[2] == "1" ? "errors" : "";
            Task.Run(() => // Half a megabyte to read, which nobody waits for
            {
                var steps = "";
                try
                {
                    if (File.GetLastWriteTimeUtc(profile).Ticks >= started) steps = Steps(File.ReadAllText(profile));
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { } // The row goes without
                Add(started, ended, "Unity compile", string.Join(", ", new[] { errors, steps }.Where(s => s != "")));
            });
        }

        // purr's build of the game, from its start to its end
        internal static void Built(long startedTicks, long endedTicks, int code) =>
            Add(startedTicks, endedTicks, "Cheetah build", code == 0 ? "" : "errors");

        static readonly Regex Step = new Regex("\"dur\":\\s*(\\d+)[^{}]*\"name\":\\s*\"(Csc|ILPostProcess)\"[^{}]*\\{\\s*\"detail\":\\s*\"([^\"]*)\"");

        // What Unity's own profile of a compile says of the C# compiler and the post-processors, an assembly each,
        // the longest first. Its own assemblies and PurrNet's by name; the project's and other packages' as one.
        internal static string Steps(string profile)
        {
            var times = new Dictionary<string, (double ms, int count)>();
            foreach (Match m in Step.Matches(profile))
            {
                var file = Regex.Match(m.Groups[3].Value, @"([^\\/]+)\.dll").Groups[1].Value;
                if (file == "") continue;
                var known = Regex.IsMatch(file, @"^(Assembly-CSharp|Unity\.|UnityEngine|UnityEditor|PurrNet\.)");
                var key = (m.Groups[2].Value == "Csc" ? "C# " : "post-process ") + (known ? file : "others");
                times.TryGetValue(key, out var had);
                times[key] = (had.ms + double.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture) / 1000, had.count + 1);
            }
            var said = times.OrderByDescending(t => t.Value.ms).ToList();
            var text = string.Join(", ", said.Take(8).Select(t => $"{t.Key}{(t.Value.count > 1 ? $" x{t.Value.count}" : "")} {t.Value.ms:0} ms"));
            return said.Count > 8 ? $"{text}, {said.Count - 8} more" : text;
        }

        internal static void Add(long startedTicks, long endedTicks, string what, string detail)
        {
            if (startedTicks <= 0 || endedTicks < startedTicks) return;
            var row = string.Format(CultureInfo.InvariantCulture, "{0:yyyy-MM-dd HH:mm:ss.f}\t{1:0.00} s\t{2}\t{3}",
                                    new DateTime(startedTicks, DateTimeKind.Utc).ToLocalTime(), (endedTicks - startedTicks) / 1e7, what, detail);
            lock (writing)
            {
                try
                {
                    Directory.CreateDirectory(Path.GetDirectoryName(Record));
                    var rows = Rows();
                    rows.Add(row);
                    // By when each started: a compile's is written after what its reload took
                    rows.Sort(string.CompareOrdinal);
                    File.WriteAllLines(Record, rows.Skip(Math.Max(0, rows.Count - Kept)));
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { } // One wait fewer
            }
        }

        static List<string> Rows() => File.Exists(Record) ? File.ReadAllLines(Record).ToList() : new List<string>();

        // What Copy build times puts on the clipboard
        internal static string Text()
        {
#pragma warning disable CS0618 // Unity 6000.0 has no other
            var assemblies = CompilationPipeline.GetAssemblies(AssembliesType.Editor);
#pragma warning restore CS0618
            var own = assemblies.Where(a => a.sourceFiles.Any(f => f.StartsWith("Assets/", StringComparison.Ordinal))).ToList();
            var text = new StringBuilder();
            text.Append($"PurrNet Cheetah {UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PurrTimes).Assembly)?.version}, Unity {Application.unityVersion}, ");
            text.Append($"{SystemInfo.operatingSystem}, {SystemInfo.processorCount} threads, {CompilationPipeline.codeOptimization} mode\n");
            text.Append($"{own.Sum(a => a.sourceFiles.Length)} scripts in {own.Count} assemblies in Assets, {assemblies.Length} assemblies in all\n\n");
            text.Append("Steps of a compile run side by side, and so may Cheetah's build and a script reload.\n");
            text.Append("started\ttook\twhat\tof it\n");
            lock (writing)
                foreach (var row in Rows()) text.Append(row).Append('\n');
            return text.ToString();
        }
    }
}
