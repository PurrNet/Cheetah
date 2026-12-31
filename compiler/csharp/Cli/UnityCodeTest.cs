// purr-cs --unity-code <the package's Runtime folder> <folder>: whether the C# purr unity wrote into the folder, a
// project's Packages/dev.purrnet.cheetah.generated, compiles as Unity compiles it, in C# 9 and an assembly of its own.
// It is compiled against the package's own sources, so what it calls of the runtime is what the runtime has. Those name
// more of Unity than the stand-ins beside this program have, which is no fault of the folder's: errors in it alone count.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;

static partial class Program
{
    static int UnityCode(string runtimeFolder, string folder)
    {
        var parse = new CSharpParseOptions(LanguageVersion.CSharp9, preprocessorSymbols: new[] { "PURR_HAS_PLAYER_ID" });
        var options = new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary, allowUnsafe: true, nullableContextOptions: NullableContextOptions.Disable);
        CSharpCompilation Assembly(string name, string from, SearchOption within, IEnumerable<MetadataReference> references) => CSharpCompilation.Create(name,
            Directory.GetFiles(from, "*.cs", within).OrderBy(file => file, StringComparer.Ordinal)
                .Select(file => CSharpSyntaxTree.ParseText(File.ReadAllText(file), parse, file)), references, options);

        // Not the stand-in for the runtime, which has the runner's few members that a game's menu names
        var unity = References().Where(reference => Path.GetFileName(reference.Display) != "PurrNet.Cheetah.Runtime.dll").ToList();
        var runtime = Assembly("PurrNet.Cheetah.Runtime", runtimeFolder, SearchOption.TopDirectoryOnly, unity).ToMetadataReference();
        var both = Assembly("PurrNet.Cheetah.Runtime.CSharp", Path.Combine(runtimeFolder, "CSharp"), SearchOption.TopDirectoryOnly, unity.Append(runtime))
            .ToMetadataReference();
        var game = Assembly("PurrNet.Cheetah.Game", folder, SearchOption.AllDirectories, unity.Append(runtime).Append(both));
        if (!game.SyntaxTrees.Any(tree => Path.GetFileName(tree.FilePath) == "PurrGameData.cs"))
        {
            Console.Error.WriteLine("purr-cs: " + folder + " has no PurrGameData.cs, which purr unity writes there");
            return 1;
        }
        var errors = game.GetDiagnostics().Where(said => said.Severity == DiagnosticSeverity.Error).ToList();
        foreach (var error in errors.Take(20))
        {
            Console.Error.WriteLine(error);
            if (error.Location.IsInSource)
                Console.Error.WriteLine("    " + error.Location.SourceTree.GetText().Lines[error.Location.GetLineSpan().StartLinePosition.Line].ToString().Trim());
        }
        if (errors.Count > 20)
            Console.Error.WriteLine("... and " + (errors.Count - 20) + " more");
        return errors.Count == 0 ? 0 : 1;
    }
}
