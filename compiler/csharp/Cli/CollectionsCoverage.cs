// purr-cs --collections-coverage <folder> [--purrc <purrc>] [--update]: .NET's collections, member by member.
// Every public member of List<int>, Dictionary<int, int> (with its Keys and Values), HashSet<int>, Queue<int> and
// Stack<int>, as the .NET purr-cs runs on declares them, is used once in a game made for it, a method and a line each,
// by a simulated identity that holds one of each in its fields, and that game is lowered. A member lowers, or is
// refused; one refused with only the words that say a type has no such member ("has no simulated
// version", "is a .NET API and isn't available in simulated code") fails: it needs its Purr in the lowering (Lowerer.Collections.cs,
// Lowerer.Collections.Methods.cs, Lowerer.Library.cs), or the reason it has none and what to write instead. What each
// came to is the folder's `members.expected`, a member a line, so a change to any is seen, and a member a newer .NET
// adds fails until it is decided. With --purrc, the members that lower are compiled: each mapping is Purr that purrc
// takes.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    // The types whose every member the coverage goes through, the label each member is written under, and the probe's
    // value of each
    static readonly (string Metadata, string Label, string Self)[] CollectionsCovered =
    {
        ("System.Collections.Generic.List`1", "List", "list"),
        ("System.Collections.Generic.Dictionary`2", "Dictionary", "map"),
        ("System.Collections.Generic.Dictionary`2+KeyCollection", "Dictionary.KeyCollection", "map.Keys"),
        ("System.Collections.Generic.Dictionary`2+ValueCollection", "Dictionary.ValueCollection", "map.Values"),
        ("System.Collections.Generic.HashSet`1", "HashSet", "set"),
        ("System.Collections.Generic.Queue`1", "Queue", "queue"),
        ("System.Collections.Generic.Stack`1", "Stack", "stack"),
    };

    // The words of a refusal that says only that a collection has no such member: a member refused so has no reason
    static readonly string[] CollectionsUnreasoned = { "has no simulated version", "is a .NET API and isn't available in simulated code" };

    static int CollectionsCoverage(string folder, string purrc, bool update)
    {
        var problems = new List<string>();
        var references = CSharpCompilation.Create("Coverage", new SyntaxTree[0], References());
        var probes = CollectionProbes(problems, references);
        var temp = Path.Combine(Path.GetTempPath(), "purr-cs-collections-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temp);
        try
        {
            string file = Path.Combine(temp, "CollectionProbes.cs");
            var result = LowerCollectionProbes(file, probes, purrc, out var lines);
            if (result == null)
                return 1;
            foreach (var probe in probes)
                probe.Outcome = "mapped";
            foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
            {
                int line = diagnostic.Location.GetLineSpan().StartLinePosition.Line + 1;
                if (!lines.TryGetValue(line, out var probe))
                {
                    problems.Add($"{diagnostic.Id} outside every member's line: {diagnostic.Message}");
                    continue;
                }
                if (CollectionsUnreasoned.Any(words => diagnostic.Message.Contains(words)))
                    problems.Add($"{probe.Label} is neither mapped nor refused with a reason (Lowerer.Collections.Methods.cs): {diagnostic.Message}");
                if (probe.Outcome == "mapped")
                    probe.Outcome = "refused: " + diagnostic.Id + ": " + diagnostic.Message;
            }

            // ...then the ones that lower, alone: no diagnostic, and Purr that purrc takes
            var mapped = probes.Where(p => p.Outcome == "mapped").ToList();
            result = LowerCollectionProbes(file, mapped, purrc, out lines);
            if (result == null)
                return 1;
            foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
                problems.Add($"with only the members that lower, {diagnostic.Id}: {diagnostic.Message}");
            if (purrc != null && !result.Failed)
            {
                var refused = new List<string>();
                if (!Compile(purrc, result, null, new List<string>(), refused))
                {
                    foreach (var error in refused)
                    {
                        int open = error.IndexOf('('), close = error.IndexOf(')');
                        var of = open > 0 && close > open && int.TryParse(error.Substring(open + 1, close - open - 1), out var line) && lines.TryGetValue(line, out var probe) ? probe : null;
                        problems.Add(of == null ? "purrc: " + error : $"{of.Label} lowers to Purr that purrc refuses ({of.Code}):{error.Substring(close + 2)}");
                    }
                    if (refused.Count == 0)
                    {
                        Compile(purrc, result, null, new List<string>());
                        problems.Add("purrc didn't take the Purr the members lower to");
                    }
                }
            }
        }
        finally
        {
            Directory.Delete(temp, true);
        }

        var text = new StringBuilder();
        foreach (var probe in probes)
            text.Append(probe.Label).Append(": ").Append(probe.Outcome).Append('\n');
        // What the file says first: how many of each type's members map, and of how many
        var counts = new StringBuilder();
        foreach (var (_, label, _) in CollectionsCovered)
        {
            var of = probes.Where(p => p.Label.StartsWith(label + ".", StringComparison.Ordinal) && !p.Label.Substring(label.Length + 1).Contains("Collection.")
                || p.Label.StartsWith("new " + label + "(", StringComparison.Ordinal)).ToList();
            counts.Append($"# {label}: {of.Count(p => p.Outcome == "mapped")} of {of.Count} mapped, {of.Count(p => p.Outcome != "mapped")} refused with their reasons\n");
        }
        string all = counts.ToString() + text;
        string expected = Path.Combine(folder, "members.expected");
        if (update)
            File.WriteAllText(expected, all);
        else if (!File.Exists(expected))
            problems.Add($"no {expected}: `purr-cs --collections-coverage {folder} --update` writes it");
        else if (!SameText(File.ReadAllText(expected), all, "what each member of .NET's collections came to", expected))
            problems.Add("a member came to something else than members.expected says: `purr-cs --collections-coverage <folder> --update` writes it again, once the change is meant");
        foreach (var problem in problems)
            Console.Error.WriteLine("  " + problem);
        return problems.Count == 0 ? 0 : 1;
    }

    // The game of the probes: an identity with a collection of each kind and a value of each type the members take,
    // and a [Simulate] method a member, on a line of its own.
    static LoweringResult LowerCollectionProbes(string file, List<MathProbe> probes, string purrc, out Dictionary<int, MathProbe> lines)
    {
        lines = new Dictionary<int, MathProbe>();
        var text = new StringBuilder();
        text.Append("using System;\nusing System.Collections.Generic;\nusing PurrNet.Cheetah;\n\n");
        text.Append("public struct Main : IScene { }\n\n");
        // The file's script class first (PCS0526)
        text.Append("public class Probe : SimulatedIdentity\n{\n");
        var fields = new[]
        {
            "public List<int> list = new List<int>();",
            "public Dictionary<int, int> map = new Dictionary<int, int>();",
            "public HashSet<int> set = new HashSet<int>();",
            "public Queue<int> queue = new Queue<int>();",
            "public Stack<int> stack = new Stack<int>();",
            "public int[] array = new int[4];",
            "public int i;",
            "public bool b;",
        };
        foreach (var field in fields)
            text.Append("    ").Append(field).Append('\n');
        int line = 9 + fields.Length;
        for (int at = 0; at < probes.Count; at++)
        {
            // (Each probe also flips `b`, so a member that writes no Purr leaves its system no unused component)
            text.Append("    [Simulate] void P").Append(at).Append("() { ").Append(probes[at].Code).Append(" b = !b; }\n");
            lines[line++] = probes[at];
        }
        text.Append("}\n");
        text.Append("\npublic static class Probes\n{\n");
        text.Append("    [On<Events.EarlySpawned>, With<Main>] static void Setup() => PurrNet.Cheetah.Match.Spawn(new Probe());\n");
        text.Append("}\n");
        File.WriteAllText(file, text.ToString());
        var written = text.ToString().Split('\n');
        foreach (var pair in lines)
        {
            if (!written[pair.Key - 1].Contains(pair.Value.Code))
                throw new InvalidOperationException("the probes' lines are counted wrong");
        }
        return Lower(new List<string> { file }, new List<string>(), purrc, "Game", null, out _, out _);
    }

    // A probe for every public member of the covered types: properties and indexers read and written, methods,
    // constructors.
    static List<MathProbe> CollectionProbes(List<string> problems, Compilation compilation)
    {
        var probes = new List<MathProbe>();
        var integer = compilation.GetSpecialType(SpecialType.System_Int32);
        foreach (var (metadata, label, self) in CollectionsCovered)
        {
            var definition = compilation.GetTypeByMetadataName(metadata);
            if (definition == null)
            {
                problems.Add($"{metadata} isn't referenced");
                continue;
            }
            // List<int>; a dictionary's KeyCollection is Dictionary<int, int>.KeyCollection
            var type = definition.ContainingType != null
                ? definition.ContainingType.Construct(integer, integer).GetTypeMembers(definition.Name).Single()
                : definition.Construct(Enumerable.Repeat((ITypeSymbol)integer, definition.Arity).ToArray());
            string written = (type.ContainingType != null ? Name(type.ContainingType) + "." : "") + Name(type);
            var of = new List<MathProbe>();
            foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
            {
                if (member.GetAttributes().Any(a => a.AttributeClass?.Name == "ObsoleteAttribute"))
                    continue;
                string receiver = member.IsStatic ? written : self;
                switch (member)
                {
                    case IPropertySymbol property:
                    {
                        string parameters = string.Join(", ", property.Parameters.Select(p => Name(p.Type)));
                        string arguments = string.Join(", ", property.Parameters.Select(p => CollectionValue(p.Type)));
                        string read = property.IsIndexer ? $"{receiver}[{arguments}]" : $"{receiver}.{property.Name}";
                        string name = property.IsIndexer ? $"{label}.this[{parameters}]" : $"{label}.{property.Name}";
                        if (property.GetMethod != null && property.GetMethod.DeclaredAccessibility == Accessibility.Public)
                            of.Add(new MathProbe { Label = name, Code = CollectionKeep(property.Type, read) });
                        if (property.SetMethod != null && property.SetMethod.DeclaredAccessibility == Accessibility.Public)
                        {
                            string value = CollectionValue(property.Type);
                            if (value == null)
                                problems.Add($"{name} is of a type the coverage has no value of (CollectionsCoverage.cs, CollectionValue)");
                            else
                                of.Add(new MathProbe { Label = name + " =", Code = $"{read} = {value};" });
                        }
                        break;
                    }
                    case IMethodSymbol method when method.MethodKind == MethodKind.Ordinary && !method.IsOverride || method.MethodKind == MethodKind.Constructor:
                    {
                        var arguments = new List<string>();
                        string missing = null;
                        foreach (var parameter in method.Parameters)
                        {
                            string argument = parameter.RefKind == RefKind.Out ? $"out {Name(parameter.Type)} _" : CollectionValue(parameter.Type);
                            missing ??= argument == null ? Name(parameter.Type) : null;
                            arguments.Add(argument);
                        }
                        string types = string.Join(", ", method.Parameters.Select(p => (p.RefKind == RefKind.Out ? "out " : "") + Name(p.Type)));
                        string generic = method.TypeParameters.Length > 0 ? "<" + string.Join(", ", method.TypeParameters.Select(t => t.Name)) + ">" : "";
                        string name = method.MethodKind == MethodKind.Constructor ? $"new {label}({types})" : $"{label}.{method.Name}{generic}({types})";
                        if (missing != null)
                        {
                            problems.Add($"{name} takes a {missing}, which the coverage has no value of (CollectionsCoverage.cs, CollectionValue)");
                            break;
                        }
                        string call = method.MethodKind == MethodKind.Constructor ? $"new {written}({string.Join(", ", arguments)})" : $"{receiver}.{method.Name}({string.Join(", ", arguments)})";
                        // What a constructor makes is kept where a field of its kind is
                        string kept = method.MethodKind == MethodKind.Constructor ? CollectionMade(label, call) : CollectionKeep(method.ReturnType, call);
                        of.Add(new MathProbe { Label = name, Code = kept });
                        break;
                    }
                }
            }
            probes.AddRange(of.OrderBy(p => p.Label, StringComparer.Ordinal));
        }
        foreach (var twice in probes.GroupBy(p => p.Label).Where(g => g.Count() > 1))
            problems.Add($"{twice.Key} is there twice");
        return probes;
    }

    // A value of a type a member takes: the probe's field of it, a lambda for a delegate, .NET's default comparer
    static string CollectionValue(ITypeSymbol type)
    {
        string name = Name(type);
        switch (name)
        {
            case "int": return "i";
            case "bool": return "b";
            case "int[]": case "Span<int>": case "ReadOnlySpan<int>": return "array";
            case "IEnumerable<int>": case "ICollection<int>": case "IReadOnlyCollection<int>": case "IList<int>": case "IReadOnlyList<int>": return "list";
            case "IDictionary<int, int>": case "IReadOnlyDictionary<int, int>": case "IEnumerable<KeyValuePair<int, int>>": return "map";
            case "KeyValuePair<int, int>[]": return "new KeyValuePair<int, int>[4]";
            case "Predicate<int>": return "x => x > i";
            case "Action<int>": return "x => i += x";
            case "Comparison<int>": return "(x, y) => x.CompareTo(y)";
            case "Converter<int, TOutput>": return "x => x * 2";
            case "IComparer<int>": case "IComparer<int>?": return "Comparer<int>.Default";
            case "IEqualityComparer<int>": return "EqualityComparer<int>.Default";
            case "IEqualityComparer<int>?": return "EqualityComparer<int>.Default";
            case "Dictionary<int, int>": return "map";
            case "object": case "object?": return "null";
        }
        return null;
    }

    // What a member gives, kept where the Purr written uses it: in the probe's int or bool, anything else in a local
    static string CollectionKeep(ITypeSymbol type, string value)
    {
        if (type.SpecialType == SpecialType.System_Void)
            return value + ";";
        if (type.SpecialType == SpecialType.System_Int32)
            return $"i = {value};";
        if (type.SpecialType == SpecialType.System_Boolean)
            return $"b = {value};";
        return $"var kept = {value};";
    }

    // A collection made, kept in the probe's field of its kind
    static string CollectionMade(string label, string made) => label switch
    {
        "List" => $"list = {made};",
        "Dictionary" => $"map = {made};",
        "HashSet" => $"set = {made};",
        "Queue" => $"queue = {made};",
        "Stack" => $"stack = {made};",
        _ => $"var kept = {made};",
    };
}
