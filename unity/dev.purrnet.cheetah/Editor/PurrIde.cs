using System;
using System.IO;
using System.Linq;
using System.Security;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The IDE's half of the thread hints (PurrHints has the editor's). The analyzer that lowers the game's C# runs
    // in Rider, Visual Studio and VS Code too, where it says a hint only the whole game decides when it is handed
    // the schedule of the game's last build (PurrAnalyzer.Schedule). It is handed it as an additional file of the
    // projects Unity writes for IDEs: Unity's IDE packages call OnGeneratedCSProject for each project they write,
    // and a project that runs the analyzer gets one more item,
    //   <AdditionalFiles Include="<project>/Library/Purr/ide/PurrNet.Cheetah.schedule.txt" />
    // a file that is always there (empty until the game is first built here) and that follows the schedule of each
    // build that built. An IDE reads an additional file again when it is written, so a hint comes and goes there
    // with the editor's builds, with nothing to reopen.
    //
    // Its lines are what a hint of code that isn't built yet is held to, one a system: `Link_Drift<TAB>on one thread: it
    // changes Transform, ...` (compiler/csharp/Lowering/ScheduleHold.cs), and one a use of a reference nothing tested, as purr
    // wrote it (UntestedUses.cs), which the analysis says as PCS0938. Not the build's own Library/Purr/schedule.json:
    // purr removes that one where a build fails, and a project naming a file that isn't there is one more thing an IDE may
    // complain of. A failed build leaves this file as the last good build wrote it: the analyzer holds a hint by its
    // method's name against the code as it is now, so an old schedule can keep a hint that was true or drop one, and never
    // puts one on another line.
    sealed class PurrIde : AssetPostprocessor
    {
        // The file's name, which the analyzer finds it by (PurrAnalyzer.ScheduleFile)
        internal const string FileName = "PurrNet.Cheetah.schedule.txt";
        const string Analyzer = "PurrNet.Cheetah.CSharp.Analyzer.dll";
        const string LookedKey = "PurrNet.Cheetah.IdeProjectsLookedAt";

        internal static string SchedulePath => Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr", "ide", FileName);

        // Called by Unity's IDE packages for each project file they write, with its text: what is returned is written
        static string OnGeneratedCSProject(string path, string content)
        {
            var handed = Handed(content, SchedulePath);
            if (!ReferenceEquals(handed, content)) Exists();
            return handed;
        }

        // A project's text with the schedule's file among its additional files, where the project runs the analyzer
        // and doesn't name the file yet; the text itself otherwise
        internal static string Handed(string content, string file)
        {
            if (string.IsNullOrEmpty(content) || content.IndexOf(Analyzer, StringComparison.OrdinalIgnoreCase) < 0) return content;
            if (content.IndexOf(FileName, StringComparison.OrdinalIgnoreCase) >= 0) return content;
            var end = content.LastIndexOf("</Project>", StringComparison.Ordinal);
            if (end < 0) return content;
            var line = content.Contains("\r\n") ? "\r\n" : "\n";
            return content.Substring(0, end) + "  <ItemGroup>" + line + "    <AdditionalFiles Include=\"" + SecurityElement.Escape(file) + "\" />" + line +
                   "  </ItemGroup>" + line + content.Substring(end);
        }

        // The file is there from the first project that names it, empty until a build writes the schedule
        static void Exists()
        {
            try
            {
                var path = SchedulePath;
                if (File.Exists(path)) return;
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                File.WriteAllText(path, "");
            }
            catch (Exception)
            {
                // A Library that can't be written: the IDE is told no hint, as before a build
            }
        }

        // A build left this schedule: the IDEs' file follows where it says otherwise
        internal static void Built(PurrScheduleFile built)
        {
            try
            {
                var path = SchedulePath;
                var schedule = string.Concat(built.systems.Where(system => system.kind != "(a view)").Select(system => system.purr + "\t" + system.threads + "\n")
                    .Concat((built.untested ?? Array.Empty<PurrScheduleFile.Use>()).Where(use => !string.IsNullOrEmpty(use.ide)).Select(use => use.ide + "\n")));
                if (!File.Exists(path) || File.ReadAllText(path) != schedule)
                {
                    Directory.CreateDirectory(Path.GetDirectoryName(path));
                    File.WriteAllText(path, schedule);
                }
            }
            catch (Exception)
            {
                return; // Being read by an IDE: the next build writes it
            }
            // Projects written before this package handed them the file get it now, once: looked at once a session,
            // and not in a batch run, which has no IDE
            if (Application.isBatchMode || SessionState.GetBool(LookedKey, false)) return;
            SessionState.SetBool(LookedKey, true);
            if (Stale(PurrSettings.ProjectFolder)) EditorApplication.delayCall += () => global::Unity.CodeEditor.CodeEditor.CurrentEditor.SyncAll();
        }

        // Whether the IDE projects in `folder` were written before the file was handed to them: the first that runs
        // the analyzer says it for all, as they are written together
        internal static bool Stale(string folder)
        {
            try
            {
                foreach (var project in Directory.GetFiles(folder, "*.csproj"))
                {
                    var content = File.ReadAllText(project);
                    if (content.IndexOf(Analyzer, StringComparison.OrdinalIgnoreCase) < 0) continue;
                    return content.IndexOf(FileName, StringComparison.OrdinalIgnoreCase) < 0;
                }
            }
            catch (Exception)
            {
                // Being written: Unity's packages are writing them, and call OnGeneratedCSProject for each
            }
            return false;
        }
    }
}
