using System;
using System.IO;
using UnityEditor;
using UnityEditor.Compilation;
using UnityEngine;

namespace PurrNet.Cheetah.Editor
{
    // The C# purr writes of the game's types (Packages/dev.purrnet.cheetah.generated) that stops compiling while the
    // editor is open: after dev.purrnet.cheetah or purr changed under it (an upgrade), or a file there was edited.
    // Unity loads no script while one fails, so what runs here is the package's editor as it was before. It has purr
    // write the folder again, once for each purr: a purr changed since writes it as that purr does. Where that leaves it
    // failing, it says what to do, and has purr write it again as soon as another purr is there. While the folder
    // compiles it does nothing but look at the name of each assembly Unity compiled.
    [InitializeOnLoad]
    static class PurrGenerated
    {
        const string AssemblyName = "PurrNet.Cheetah.Game";
        const string Folder = "Packages/dev.purrnet.cheetah.generated";
        // The first line of each C# file purr writes there (compiler/cli/unity_code.h, UNITY_CODE_WORDS)
        const string Words = "// Packages/dev.purrnet.cheetah.generated is purr's";
        const string FailsKey = "PurrNet.Cheetah.GeneratedFails"; // The first error, while the folder doesn't compile
        const string FileKey = "PurrNet.Cheetah.GeneratedFile";   // ...its file, from the project's folder
        const string AskedKey = "PurrNet.Cheetah.GeneratedAsked"; // The purr asked to write the folder again
        const string SaidKey = "PurrNet.Cheetah.GeneratedSaid";   // What was said of it, once

        static bool failing;
        static int askedAt = -1; // PurrBuild.Builds when purr was asked: a build ended since is its answer
        static double lookedAt;

        static PurrGenerated()
        {
            if (PurrSettings.OnlyReads) return;
            failing = SessionState.GetString(FailsKey, "").Length > 0;
            // The scripts load after a compile that succeeded, which needn't have compiled the folder again: one written
            // back as it was when it last compiled is Unity's compiled already, and says nothing of itself
            if (failing && !EditorUtility.scriptCompilationFailed) Compiles();
            CompilationPipeline.assemblyCompilationFinished += Compiled;
            EditorApplication.update += Update;
        }

        /// <summary>Whether the generated C# failed to compile the last time.</summary>
        public static bool Fails => failing;

        static void Compiled(string path, CompilerMessage[] messages)
        {
            if (!string.Equals(Path.GetFileNameWithoutExtension(path), AssemblyName, StringComparison.Ordinal)) return;
            foreach (var message in messages)
            {
                if (message.type != CompilerMessageType.Error) continue;
                failing = true;
                SessionState.SetString(FailsKey, $"{message.file}({message.line},{message.column}): {message.message}");
                SessionState.SetString(FileKey, (message.file ?? "").Replace('\\', '/'));
                return;
            }
            Compiles();
        }

        static void Compiles()
        {
            failing = false;
            askedAt = -1;
            foreach (var key in new[] { FailsKey, FileKey, AskedKey, SaidKey }) SessionState.EraseString(key);
        }

        // Once a second while the folder fails, between Unity's compiles and purr's builds
        static void Update()
        {
            if (!failing || EditorApplication.timeSinceStartup - lookedAt < 1) return;
            lookedAt = EditorApplication.timeSinceStartup;
            if (EditorApplication.isCompiling || EditorApplication.isUpdating || PurrBuild.Building || PurrBuild.GeneratedWaits) return;
            // Unity's last compile failed nowhere, so the folder compiles: written back as it last compiled it was
            // taken from Unity's build cache, which no assemblyCompilationFinished says, and the scripts' load that
            // would say it (the constructor) is still to come where Play or another tool holds it
            if (!EditorUtility.scriptCompilationFailed)
            {
                Compiles();
                return;
            }
            var file = SessionState.GetString(FileKey, "");
            if (!Purrs(file))
            {
                Say($"purr: {file} doesn't compile, and it isn't one of purr's files. " +
                    $"Move it out of {Folder} into Assets, or delete it. No script loads until it compiles. ({SessionState.GetString(FailsKey, "")})");
                return;
            }
            if (!PurrSettings.instance.buildWhileEditing)
            {
                Say($"purr: {Folder} doesn't compile ({SessionState.GetString(FailsKey, "")}). Purr generates this folder. " +
                    "To generate it again, turn on Build while editing in Project Settings > PurrNet Cheetah, or run " +
                    "`purr unity Assets -o Library/Purr --assets Assets --dev` in the project folder. No script loads until it compiles.");
                return;
            }
            var purr = Stamp(out var command, out var where);
            if (command == null)
            {
                Say($"purr: {Folder} doesn't compile ({SessionState.GetString(FailsKey, "")}). Purr generates it again as soon as purr is found. " +
                    $"{where} No script loads until then.");
                return;
            }
            if (SessionState.GetString(AskedKey, "") != purr)
            {
                // A build of its own, which purr's record of the last one can't call unchanged where the folder's files were
                SessionState.SetString(AskedKey, purr);
                askedAt = PurrBuild.Builds;
                PurrBuild.Changed();
                return;
            }
            if (askedAt < 0 || PurrBuild.Builds == askedAt) return; // Its build hasn't ended yet
            var madeBy = Path.Combine(PurrSettings.ProjectFolder, "Library", "Purr", "made-by");
            var by = File.Exists(madeBy) ? File.ReadAllText(madeBy).Trim() : "an unknown version";
            var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PurrGenerated).Assembly);
            Say($"purr: {Folder} still doesn't compile with dev.purrnet.cheetah {package?.version ?? ""} ({SessionState.GetString(FailsKey, "")}) " +
                $"after purr ({command}, built by {by}) generated it again, so purr and the package don't match. " +
                $"Set a purr built for this package version in {where}. No script loads until it compiles.");
        }

        // Whether purr wrote the file: each C# file of its own there starts with its words
        static bool Purrs(string file)
        {
            if (!file.StartsWith(Folder + "/", StringComparison.Ordinal)) return true; // Not the folder's: the error is purr's to answer
            try
            {
                using var reader = new StreamReader(Path.Combine(PurrSettings.ProjectFolder, file));
                return (reader.ReadLine() ?? "").StartsWith(Words, StringComparison.Ordinal);
            }
            catch (IOException)
            {
                return true; // Gone meanwhile: purr's sweep
            }
        }

        // The purr command the editor runs, by its file, as PurrBuild stamps it
        static string Stamp(out string command, out string where)
        {
            command = PurrSettings.Find(out where);
            if (command == null) return "";
            var info = new FileInfo(command);
            return $"{command}|{info.Length}|{info.LastWriteTimeUtc.Ticks}";
        }

        static void Say(string text)
        {
            if (SessionState.GetString(SaidKey, "") == text) return;
            SessionState.SetString(SaidKey, text);
            Debug.LogFormat(LogType.Error, LogOption.NoStacktrace, null, "{0}", text);
        }
    }
}
