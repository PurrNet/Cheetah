// Unity 7's build system: one file says what every assembly was compiled from, Editor<configuration>.json for the
// editor and Player<configuration>.json for a player. An assembly's own csc.rsp isn't in it but beside it.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;

namespace PurrNet.Cheetah.CSharp.PortTool
{
    sealed class MSBuildBuild : BuildSystem
    {
        const string ResponseFiles = "Library/MSBuild/ResponseFiles";
        const string EditorLocation = "Library/MSBuild/unitylocation.txt"; // Holds the path of the editor's Data folder
        const string ScriptUpdater = "Library/MSBuild/ScriptUpdater/unity.scriptupdater.json"; // ...and this of its .NET

        protected override string Folder => "Library/MSBuild/ProjectData";
        protected override string Pattern => "Editor*.json";

        protected override void Read(string root, JsonElement record, EditorBuild build)
        {
            var outputs = Items(record, "projects").Select(project => Text(project, "outputPath")).Where(output => output != null)
                .ToDictionary(output => Path.GetFileName(output), output => ProjectPaths.Full(root, output), StringComparer.OrdinalIgnoreCase);
            foreach (var project in Items(record, "projects"))
            {
                var compile = new Compile
                {
                    Assembly = Text(project, "name"),
                    LangVersion = Text(project, "langVersion"),
                    Unsafe = project.TryGetProperty("allowUnsafeBlocks", out var allowed) && allowed.ValueKind == JsonValueKind.True,
                };
                compile.Defines.AddRange(Texts(project, "defines"));
                build.Editors |= compile.ForEditor;
                compile.Sources.AddRange(Paths(root, project, "sourceFiles").Select(source => ProjectPaths.Shown(root, source)));
                compile.References.AddRange(Paths(root, project, "referencePaths").Select(reference => new Reference(Published(reference, outputs))));
                // None where Unity hasn't got to the assembly: one it needs didn't compile
                if (compile.References.Count == 0)
                    continue;
                string response = Path.Combine(root, ResponseFiles, compile.Assembly + ".rsp");
                if (File.Exists(response))
                    ResponseFile.Read(root, response, compile);
                if (compile.ForEditor)
                    build.Compiles.Add(compile);
            }
            build.Roslyn = Compiler(root);
        }

        static IEnumerable<string> Texts(JsonElement node, string name) =>
            Items(node, name).Where(item => item.ValueKind == JsonValueKind.String).Select(item => item.GetString());

        static IEnumerable<string> Paths(string root, JsonElement node, string name) =>
            Texts(node, name).Select(path => ProjectPaths.Full(root, path));

        // Another of the project's assemblies as Unity last published it. The path a record names may be of an older
        // build, or never written: Unity takes an assembly from a cache of the machine's where that has it.
        static string Published(string reference, Dictionary<string, string> outputs)
        {
            if (!outputs.TryGetValue(Path.GetFileName(reference), out string output) || !File.Exists(output))
                return reference;
            string unwoven = Unwoven(reference);
            return File.Exists(unwoven) && File.GetLastWriteTimeUtc(reference) == File.GetLastWriteTimeUtc(output) ? unwoven : output;
        }

        // For the output bin/<id>/<configuration>/X.dll, what csc was given instead: obj/<id>/<configuration>/ref/X.dll,
        // made before post-processors renamed methods
        static string Unwoven(string output)
        {
            string configuration = Path.GetDirectoryName(output), project = Path.GetDirectoryName(configuration), root = Path.GetDirectoryName(Path.GetDirectoryName(project));
            return root == null ? null : Path.Combine(root, "obj", Path.GetFileName(project), Path.GetFileName(configuration), "ref", Path.GetFileName(output));
        }

        // The editor's own .NET SDK has the compiler
        static string Compiler(string root) =>
            DotNets(root).Select(dotnet => Path.Combine(dotnet, "sdk")).Where(Directory.Exists).SelectMany(Directory.GetDirectories)
                .Select(sdk => Path.Combine(sdk, "Roslyn", "bincore")).FirstOrDefault(folder => File.Exists(Path.Combine(folder, "csc.dll")));

        static IEnumerable<string> DotNets(string root)
        {
            string location = Path.Combine(root, EditorLocation), updater = Path.Combine(root, ScriptUpdater);
            if (File.Exists(location))
                yield return Path.Combine(File.ReadAllText(location).Trim(), "DotNetSdk");
            if (!File.Exists(updater))
                yield break;
            using var document = JsonDocument.Parse(File.ReadAllText(updater));
            if (Text(document.RootElement, "dotnetPath") is string dotnet)
                yield return Path.GetDirectoryName(dotnet);
        }
    }
}
