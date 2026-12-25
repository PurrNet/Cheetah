// The names the API shares with UnityEngine: a
// script with `using UnityEngine;` and `using PurrNet.Cheetah;` at its top says `Time`, `Transform`, `Random` and the
// rest and means Unity's, so no public type of the namespace PurrNet.Cheetah may have the name of a public type of
// the namespace UnityEngine: those are PurrNet.Cheetah.Builtins'. The same for UnityEngine.InputSystem, whose
// `Keyboard` and `Mouse` a script with `using UnityEngine.InputSystem;` means, and for UnityEngine.SceneManagement, whose
// `Scene` simulated code names beside `SceneManager`: their names are those the stubs
// purr-cs compiles against declare there (compiler/csharp/UnityStubs), what the lowering reads. And Builtins
// holds only those, so a script that names one of Purr's other types needs no more than `using PurrNet.Cheetah;`.
//
// `tests/unity-names/names.txt` is every public type of the namespace UnityEngine in the editors the package is run
// in, a line each, as metadata names it (`Mesh`, and `Object`; a generic one with its count, `LazyLoadReference`1`),
// read from the editors' own assemblies as files (nothing of Unity is loaded or run):
//
//   purr-cs --unity-names <folder> <Unity editor's Data folder>... [--check]
//       writes <folder>/names.txt, the union of the editors' names; --check says whether it is current instead
//   (in --tests) unity-names: fails for a public type of PurrNet.Cheetah whose name is on the list, and for one of
//       PurrNet.Cheetah.Builtins whose name isn't

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Reflection.Metadata;
using System.Reflection.PortableExecutable;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;

static class UnityNames
{
    const string File = "names.txt";

    // Every public type of the namespace UnityEngine an editor has: its engine's modules and its editor's own assembly,
    // which declares a few there too.
    static SortedSet<string> Of(string data)
    {
        var managed = Path.Combine(data, "Managed");
        var dlls = Directory.GetFiles(Path.Combine(managed, "UnityEngine"), "*.dll").ToList();
        if (System.IO.File.Exists(Path.Combine(managed, "UnityEditor.dll")))
            dlls.Add(Path.Combine(managed, "UnityEditor.dll"));
        var names = new SortedSet<string>(StringComparer.Ordinal);
        foreach (var dll in dlls)
        {
            using var stream = System.IO.File.OpenRead(dll);
            using var pe = new PEReader(stream);
            if (!pe.HasMetadata)
                continue;
            var reader = pe.GetMetadataReader();
            foreach (var handle in reader.TypeDefinitions)
            {
                var type = reader.GetTypeDefinition(handle);
                if ((type.Attributes & TypeAttributes.VisibilityMask) != TypeAttributes.Public || reader.GetString(type.Namespace) != "UnityEngine")
                    continue;
                names.Add(reader.GetString(type.Name));
            }
        }
        return names;
    }

    public static int Write(string folder, IEnumerable<string> editors, bool check)
    {
        var names = new SortedSet<string>(StringComparer.Ordinal);
        var from = new List<string>();
        foreach (var data in editors)
        {
            var mine = Of(data);
            if (mine.Count == 0 || !mine.Contains("GameObject"))
            {
                Console.Error.WriteLine($"purr-cs: {data} has no UnityEngine.GameObject: give a Unity editor's Data folder (Editor/Data)");
                return 1;
            }
            names.UnionWith(mine);
            from.Add($"# {Path.GetFileName(Path.GetDirectoryName(Path.GetDirectoryName(Path.GetFullPath(data).TrimEnd('/', '\\'))))}: {mine.Count}");
        }
        var text = "# Every public type of the namespace UnityEngine, as metadata names it, in the editors below (purr-cs --unity-names;\n"
            + "# compiler/csharp/Cli/UnityNames.cs). No public type of PurrNet.Cheetah may have one of these names.\n"
            + string.Join("\n", from) + "\n" + string.Join("\n", names) + "\n";
        var path = Path.Combine(folder, File);
        if (check)
        {
            bool same = System.IO.File.Exists(path) && System.IO.File.ReadAllText(path).Replace("\r\n", "\n") == text;
            Console.WriteLine(same ? $"{path} is current" : $"{path} isn't what these editors have: run purr-cs --unity-names without --check");
            return same ? 0 : 1;
        }
        System.IO.File.WriteAllText(path, text);
        Console.WriteLine($"wrote {path}: {names.Count} names from {from.Count} editors");
        return 0;
    }

    public static List<string> Problems(string folder, IEnumerable<MetadataReference> references)
    {
        var problems = new List<string>();
        var path = Path.Combine(folder, File);
        if (!System.IO.File.Exists(path))
            return new List<string> { $"{path} is missing: purr-cs --unity-names {folder} <Unity editor's Data folder>... writes it" };
        var unity = new HashSet<string>(System.IO.File.ReadAllLines(path).Select(l => l.Trim()).Where(l => l.Length > 0 && !l.StartsWith("#", StringComparison.Ordinal)), StringComparer.Ordinal);
        // A list that lost its lines would let anything through
        foreach (var known in new[] { "GameObject", "Transform", "Time", "Debug", "MonoBehaviour" })
            if (!unity.Contains(known))
                problems.Add($"{path} has no {known}, which every UnityEngine has: write it again with purr-cs --unity-names");
        var compilation = CSharpCompilation.Create("UnityNames", new SyntaxTree[0], references);
        // The names of Unity's namespaces a simulated script also says with a using, as the stubs have them: the Input
        // System's (a package's, which no editor's Data folder holds) and SceneManagement's
        var stubs = compilation.References.Select(compilation.GetAssemblyOrModuleSymbol).OfType<IAssemblySymbol>().FirstOrDefault(a => a.Name == "UnityEngine.CoreModule");
        var engine = stubs?.GlobalNamespace.GetNamespaceMembers().FirstOrDefault(n => n.Name == "UnityEngine");
        var others = new Dictionary<string, string>(StringComparer.Ordinal); // A name, and the namespace it's Unity's in
        foreach (var (space, known) in new[] { ("InputSystem", "Keyboard"), ("SceneManagement", "Scene") })
        {
            var ns = engine?.GetNamespaceMembers().FirstOrDefault(n => n.Name == space);
            if (ns == null || !ns.GetTypeMembers(known).Any())
                return new List<string> { $"the UnityEngine stubs beside purr-cs declare no UnityEngine.{space}.{known}" };
            foreach (var t in ns.GetTypeMembers().Where(t => t.DeclaredAccessibility == Accessibility.Public))
                others.TryAdd(t.MetadataName, "UnityEngine." + space);
        }
        var api = compilation.References.Select(compilation.GetAssemblyOrModuleSymbol).OfType<IAssemblySymbol>().FirstOrDefault(a => a.Name == "PurrNet.Cheetah.Api");
        if (api == null)
            return new List<string> { "PurrNet.Cheetah.Api isn't beside purr-cs" };
        var simulation = api.GlobalNamespace.GetNamespaceMembers().FirstOrDefault(n => n.Name == "PurrNet")?.GetNamespaceMembers().FirstOrDefault(n => n.Name == "Cheetah");
        var builtins = simulation?.GetNamespaceMembers().FirstOrDefault(n => n.Name == "Builtins");
        if (simulation == null || builtins == null)
            return new List<string> { "PurrNet.Cheetah.Api declares no PurrNet.Cheetah.Builtins" };
        foreach (var type in simulation.GetTypeMembers().Where(t => t.DeclaredAccessibility == Accessibility.Public).OrderBy(t => t.MetadataName, StringComparer.Ordinal))
            if (unity.Contains(type.MetadataName) || others.ContainsKey(type.MetadataName))
                problems.Add($"PurrNet.Cheetah.{type.MetadataName} has the name of {(unity.Contains(type.MetadataName) ? "UnityEngine" : others[type.MetadataName])}'s {type.MetadataName}: a script with `using {(unity.Contains(type.MetadataName) ? "UnityEngine" : others[type.MetadataName])};` and `using PurrNet.Cheetah;` can't say either. "
                    + "Put it in PurrNet.Cheetah.Builtins: one purrc writes, by adding its name to `shared_with_unity` in compiler/src/csharp_data.c and running `purrc --csharp-api` again; one written by hand, in a `namespace Builtins` block");
        foreach (var type in builtins.GetTypeMembers().Where(t => t.DeclaredAccessibility == Accessibility.Public).OrderBy(t => t.MetadataName, StringComparer.Ordinal))
            if (!unity.Contains(type.MetadataName) && !others.ContainsKey(type.MetadataName))
                problems.Add($"PurrNet.Cheetah.Builtins.{type.MetadataName} has a name neither UnityEngine, UnityEngine.InputSystem nor UnityEngine.SceneManagement has: put it back in PurrNet.Cheetah, where `using PurrNet.Cheetah;` alone finds it");
        return problems;
    }
}
