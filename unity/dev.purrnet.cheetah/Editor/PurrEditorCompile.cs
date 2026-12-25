using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // One assembly's compile as Unity's editor last ran it, to be run again on the side (PurrLive). Where it is found
    // depends on the build system Unity compiled this very editor's scripts with.
    sealed class PurrEditorCompile
    {
        const string UnitysFile = ".UnityAdditionalFile.txt"; // The analyzer finds the project's folder by it
        const string OutputLine = "purr-output:";              // ...and by this line of it where its files go (PurrAnalyzer)

#if UNITY_MSBUILD_ENABLED
        static readonly IPurrCompiles compiles = new PurrMSBuildCompiles();
#else
        static readonly IPurrCompiles compiles = new PurrBeeCompiles();
#endif

        public string program;
        public string before = "", after = ""; // Its arguments, around its response file's
        public string[] options;               // Its response file's lines
        public KeyValuePair<string, string>[] environment = Array.Empty<KeyValuePair<string, string>>();

        internal static string Records => compiles.Folder;

        // Null where Unity's build has no compile of it for the editor
        internal static PurrEditorCompile Of(string assembly) => compiles.Of(assembly);

        // From the project's folder, with '/'
        internal IEnumerable<string> Sources =>
            options.Where(line => line.Length > 2 && line[0] == '"').Select(line => line.Trim('"').Replace('\\', '/'));

        // The same compile, all it writes in `folder` (from the project's), with no PDB emitted
        internal ProcessStartInfo Aside(string assembly, string folder)
        {
            var project = PurrSettings.ProjectFolder;
            var output = $"{folder}/{assembly}";
            var text = new StringBuilder();
            foreach (var line in options)
            {
                if (!NamesOutput(line)) text.Append(line).Append('\n');
            }
            text.Append($"-additionalfile:\"{output}{UnitysFile}\"\n-out:\"{output}.dll\"\n-debug-\n");
            File.WriteAllText(Path.Combine(project, output + ".rsp"), text.ToString());
            File.WriteAllText(Path.Combine(project, output + UnitysFile), $"{project}\n{OutputLine}{Path.Combine(project, folder)}\n");
            // Keep Roslyn's compiler server (VBCSCompiler) warm across edits so a 1-script edit takes ~80 ms instead
            // of cold-starting .NET + JITing Roslyn and the analyzer (~1 s). Keyed to this editor version so two Unity
            // versions never collide on one pipe.
            var shared = (before + after).IndexOf("-shared", StringComparison.OrdinalIgnoreCase) >= 0 || (before + after).IndexOf("/shared", StringComparison.OrdinalIgnoreCase) >= 0
                ? ""
                : $"-shared:purr-live-{Hash128.Compute(Application.unityVersion + "|" + program + before).ToString().Substring(0, 12)} ";
            var start = new ProcessStartInfo
            {
                FileName = program,
                Arguments = $"{before}{shared}\"@{output}.rsp\"{after}",
                WorkingDirectory = project,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true,
                StandardOutputEncoding = Encoding.UTF8,
                StandardErrorEncoding = Encoding.UTF8,
            };
            foreach (var variable in environment) start.EnvironmentVariables[variable.Key] = variable.Value;
            return start;
        }

        static bool NamesOutput(string line) =>
            line.StartsWith("-out:", StringComparison.Ordinal)
            || line.StartsWith("-refout:", StringComparison.Ordinal)
            || line.StartsWith("-pdb:", StringComparison.Ordinal)
            || line.StartsWith("-debug:", StringComparison.Ordinal)
            || line == "-debug" || line == "-debug+"
            || line.TrimEnd('"').EndsWith(UnitysFile, StringComparison.OrdinalIgnoreCase);
    }

    // The compiles one of Unity's build systems recorded
    interface IPurrCompiles
    {
        string Folder { get; } // From the project's
        PurrEditorCompile Of(string assembly);
    }
}
