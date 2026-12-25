using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using UnityEditor;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // Unity 7's compiles: what each assembly is made of in one file (Library/MSBuild/ProjectData/Editor<configuration>.json),
    // from which MSBuild runs the compiler of the editor's own .NET SDK. No response file is kept, so its options are
    // written here as MSBuild gives them.
    sealed class PurrMSBuildCompiles : IPurrCompiles
    {
        const string ResponseFiles = "Library/MSBuild/ResponseFiles";
        const string HostVariable = "DOTNET_HOST_PATH"; // What csc.dll starts its server with

        static readonly string[] fixedOptions =
        {
            "-target:library",
            "-optimize+",
            "-utf8output",
            "-preferreduilang:en-US",
            "-nowarn:0169,0649,0282",
            "-features:InterceptorsNamespaces=Unity.Burst.Interceptors",
        };

        [Serializable]
        sealed class ProjectData
        {
            public Assembly[] projects;
        }

        [Serializable]
        sealed class Assembly
        {
            public string name;
            public string outputPath;
            public string langVersion;
            public bool allowUnsafeBlocks;
            public string[] sourceFiles;
            public string[] defines;
            public string[] referencePaths;
            public string[] analyzerPaths;
        }

        string readFrom;
        DateTime written;
        ProjectData data;

        public string Folder => "Library/MSBuild/ProjectData";

        public PurrEditorCompile Of(string assembly)
        {
            var compiler = Compiler;
            var projects = Read()?.projects;
            // With no references Unity never got to it: an assembly it needs didn't compile
            var made = projects?.FirstOrDefault(p => p.name == assembly && p.referencePaths?.Length > 0);
            if (made == null || compiler == null) return null;
            var outputs = projects.Where(p => !string.IsNullOrEmpty(p.outputPath))
                .ToDictionary(p => Path.GetFileName(p.outputPath), p => p.outputPath, StringComparer.OrdinalIgnoreCase);
            return new PurrEditorCompile
            {
                program = PurrPort.Dotnet,
                before = $"exec \"{compiler}\" /noconfig /nostdlib ",
                options = Options(made, outputs),
                environment = new[] { new KeyValuePair<string, string>(HostVariable, PurrPort.Dotnet) },
            };
        }

        static string[] Options(Assembly made, Dictionary<string, string> outputs)
        {
            var options = new List<string>(fixedOptions) { "-langversion:" + made.langVersion };
            if (made.allowUnsafeBlocks) options.Add("-unsafe");
            options.AddRange(made.defines.Select(define => "-define:" + define));
            options.AddRange(made.referencePaths.Select(path => $"-r:\"{Published(path, outputs)}\""));
            options.AddRange(made.analyzerPaths.Distinct(StringComparer.OrdinalIgnoreCase).Select(path => $"-analyzer:\"{path}\""));
            options.AddRange(made.sourceFiles.Select(path => $"\"{Path.GetRelativePath(PurrSettings.ProjectFolder, path)}\""));
            // The assembly's own csc.rsp, last as MSBuild gives it
            var response = Path.Combine(PurrSettings.ProjectFolder, ResponseFiles, made.name + ".rsp");
            if (File.Exists(response)) options.AddRange(File.ReadAllLines(response));
            return options.ToArray();
        }

        ProjectData Read()
        {
            var folder = Path.Combine(PurrSettings.ProjectFolder, Folder);
            var newest = Directory.Exists(folder) ? Directory.GetFiles(folder, "Editor*.json").OrderByDescending(File.GetLastWriteTimeUtc).FirstOrDefault() : null;
            if (newest == null) return null;
            var at = File.GetLastWriteTimeUtc(newest);
            if (newest != readFrom || at != written)
            {
                data = JsonUtility.FromJson<ProjectData>(File.ReadAllText(newest));
                readFrom = newest;
                written = at;
            }
            return data;
        }

        // Another of the project's assemblies as Unity last published it. The path the record names may be of an older
        // build, or never written: Unity takes an assembly from a cache of the machine's where that has it.
        static string Published(string reference, Dictionary<string, string> outputs)
        {
            if (!outputs.TryGetValue(Path.GetFileName(reference), out var output) || !File.Exists(output)) return reference;
            var unwoven = Unwoven(reference);
            return File.Exists(unwoven) && File.GetLastWriteTimeUtc(reference) == File.GetLastWriteTimeUtc(output) ? unwoven : output;
        }

        // For the output bin/<id>/<configuration>/X.dll, what the compiler was given instead:
        // obj/<id>/<configuration>/ref/X.dll, made before post-processors renamed methods
        static string Unwoven(string output)
        {
            var configuration = Path.GetDirectoryName(output);
            var project = Path.GetDirectoryName(configuration);
            var root = Path.GetDirectoryName(Path.GetDirectoryName(project));
            return root == null ? null : Path.Combine(root, "obj", Path.GetFileName(project), Path.GetFileName(configuration), "ref", Path.GetFileName(output));
        }

        static string Compiler =>
            PurrPort.ScriptingFolders(EditorApplication.applicationContentsPath, "DotNetSdk").Select(dotnet => Path.Combine(dotnet, "sdk"))
                .Where(Directory.Exists).SelectMany(Directory.GetDirectories)
                .Select(sdk => Path.Combine(sdk, "Roslyn", "bincore", "csc.dll")).FirstOrDefault(File.Exists);
    }
}
