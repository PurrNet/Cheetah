// What a compile of Unity's hands its analyzers beside the C#: an additional file, <assembly>.UnityAdditionalFile.txt,
// that holds the project's folder. An IDE's compile and any other hands none.

using System;
using System.Collections.Generic;
using System.Collections.Immutable;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.Kept;

// The one place that asks the disk: whether a folder is there, and the mark of a match that plays
#pragma warning disable RS1035

namespace PurrNet.Cheetah.CSharp
{
    static class UnityCompile
    {
        // In Unity's additional file, after the project's folder: another folder for the lowered files
        internal const string OutputLine = "purr-output:";
        // While this file is there a match plays on what Csharp has, and a compile of Unity's writes nothing there: its
        // lowering is kept (KeptLowerings), and the editor puts it there when Play ends (PurrLiveHold)
        const string HeldMark = "Library/Purr/live/held", Csharp = "Library/Purr/csharp";

        internal static bool IsHeld(ImmutableArray<AdditionalText> files) =>
            !Lines(files).Any(line => line.StartsWith(OutputLine, StringComparison.Ordinal)) && File.Exists(Path.Combine(ProjectFolder(files), HeldMark));

        // Where Unity's compile has this assembly's Purr go. Unity's editor compile alone writes: a player build compiles
        // the scripts again with the player's symbols, and the game's Purr is the editor's, the same on every machine of a
        // match. Null in any other compile, which writes nothing.
        internal static string OutputPath(ImmutableArray<AdditionalText> files, Compilation compilation)
        {
            var assembly = compilation.AssemblyName;
            if (string.IsNullOrEmpty(assembly) || !Editors(compilation)) return null;
            var project = ProjectFolder(files);
            if (project == null) return null;
            var named = Lines(files).FirstOrDefault(line => line.StartsWith(OutputLine, StringComparison.Ordinal));
            var folder = named != null ? named.Substring(OutputLine.Length) : Path.Combine(project, Csharp);
            return Path.Combine(folder, assembly + ".purr");
        }

        // Unity's project folder; null in a compile that isn't Unity's
        internal static string ProjectFolder(ImmutableArray<AdditionalText> files)
        {
            var project = Lines(files).FirstOrDefault();
            return project == null || !Directory.Exists(project) ? null : project;
        }

        // The project's folder as the lowering takes it, where the compile writes the assembly's Purr: the order of the
        // files is taken from their paths in it (Lowerer.Order), and the identities' files are named from it
        internal static string Root(ImmutableArray<AdditionalText> files, string output) =>
            output == null ? null : Path.GetFullPath(ProjectFolder(files)).Replace('\\', '/').TrimEnd('/') + "/";

        // The same before Unity's file is at hand, by where the files are: `<project>/Assets/Menu.cs`. Null where none is
        // in a folder Unity compiles from
        internal static string LikelyRoot(Compilation compilation)
        {
            foreach (var tree in compilation.SyntaxTrees)
            {
                var path = (tree.FilePath ?? "").Replace('\\', '/');
                foreach (var folder in new[] { "/Assets/", "/Packages/", "/Library/PackageCache/" })
                {
                    int at = path.IndexOf(folder, StringComparison.Ordinal);
                    if (at > 0) return path.Substring(0, at + 1);
                }
            }
            return null;
        }

        // ---- Which compile an assembly is of ----
        //
        // Unity keeps the assemblies it has compiled and gives one back, with no compiler run, where everything it is
        // compiled from is as it was: nothing is lowered then, and what the last compile lowered is of other scripts. So
        // the assembly names the lowering that is its own, by a key of everything a lowering reads, and each is kept by its
        // key (KeptLowerings). In a method's body: the reference assembly other assemblies are compiled against, and
        // compiled again for, has no bodies.

        internal const string KeyFile = "Simulation.Lowered.g.cs";

        internal static string KeySource(string key) =>
            "// Which of this project's compiles this assembly is of, for what the simulation runs of it. Don't edit.\n"
            + "[global::System.Runtime.CompilerServices.CompilerGenerated]\n"
            + "static class Purr__Lowered { static string Of() => \"" + KeptLowerings.Mark + key + "\"; }\n";

        // The key the generator wrote in this compile. Null in any other than Unity's
        internal static string KeyIn(Compilation compilation)
        {
            var text = compilation.SyntaxTrees.LastOrDefault(tree => (tree.FilePath ?? "").EndsWith(KeyFile, StringComparison.Ordinal) && Generator.Wrote(tree))?.ToString();
            int at = text == null ? -1 : text.IndexOf(KeptLowerings.Mark, StringComparison.Ordinal);
            return at < 0 ? null : text.Substring(at + KeptLowerings.Mark.Length, KeptLowerings.KeyLength);
        }

        // The assembly's files, each by its path in the project and its text's checksum, which the compiler has made of each;
        // how they are compiled; and each reference by its module's id, which is of its contents (one that can't be read is
        // like no other). In an order of their own: nothing lowered depends on the compiler's (Lowerer.InOrder)
        internal static string Key(Compilation compilation, string project)
        {
            var text = new StringBuilder();
            void Line(string what) => text.Append(what).Append('\n');
            void Lines(IEnumerable<string> what)
            {
                foreach (var one in what.OrderBy(one => one, StringComparer.Ordinal)) Line(one);
                Line("");
            }
            Line(compilation.AssemblyName);
            Line(Generator.LoweringVersion);
            if (compilation.Options is CSharpCompilationOptions options)
                Line(options.AllowUnsafe + ";" + options.CheckOverflow + ";" + options.NullableContextOptions);
            if (compilation.SyntaxTrees.FirstOrDefault()?.Options is CSharpParseOptions parse)
            {
                Line(parse.LanguageVersion.ToString());
                Lines(parse.PreprocessorSymbolNames);
            }
            Lines(compilation.SyntaxTrees.Select(tree =>
            {
                var path = (tree.FilePath ?? "").Replace('\\', '/');
                return (path.StartsWith(project, StringComparison.OrdinalIgnoreCase) ? path.Substring(project.Length) : path) + "|" + BitConverter.ToString(tree.GetText().GetChecksum().ToArray());
            }));
            Lines(compilation.References.Select(ModuleId));
            using (var sha = SHA256.Create())
                return BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(text.ToString())), 0, KeptLowerings.KeyLength / 2).Replace("-", "").ToLowerInvariant();
        }

        static string ModuleId(MetadataReference reference)
        {
            var id = Guid.Empty;
            try
            {
                var metadata = (reference as PortableExecutableReference)?.GetMetadata();
                var module = metadata is AssemblyMetadata assembly ? assembly.GetModules()[0] : metadata as ModuleMetadata;
                if (module != null) id = module.GetModuleVersionId();
            }
            catch (Exception e) when (e is IOException || e is BadImageFormatException)
            {
            }
            return (id == Guid.Empty ? Guid.NewGuid() : id).ToString("N");
        }

        // Whether this is the C# compiler or its server, which hands a generator each compilation once, to compile it. An
        // IDE hands it one at each key
        internal static bool InCompiler = new[] { "csc", "VBCSCompiler" }.Contains(Path.GetFileNameWithoutExtension(AppDomain.CurrentDomain.FriendlyName), StringComparer.OrdinalIgnoreCase);

        static IEnumerable<string> Lines(ImmutableArray<AdditionalText> files)
        {
            if (files.IsDefaultOrEmpty) return Enumerable.Empty<string>();
            var file = files.FirstOrDefault(f => f.Path.EndsWith(".UnityAdditionalFile.txt", StringComparison.OrdinalIgnoreCase));
            var text = file?.GetText()?.ToString() ?? "";
            return text.Split('\n').Select(line => line.Trim()).Where(line => line.Length > 0);
        }

        // Whether it's the editor's compile (UNITY_EDITOR defined), or a compile outside Unity, which defines no UNITY_
        static bool Editors(Compilation compilation)
        {
            var tree = compilation.SyntaxTrees.FirstOrDefault();
            if (tree == null) return false;
            var symbols = tree.Options.PreprocessorSymbolNames.ToList();
            return symbols.Contains("UNITY_EDITOR") || !symbols.Any(s => s.StartsWith("UNITY_", StringComparison.Ordinal));
        }
    }
}
