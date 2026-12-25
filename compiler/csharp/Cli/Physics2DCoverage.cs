// purr-cs --physics2d-coverage <folder> [--purrc <purrc>] [--update]: Unity's 2D physics, member by member.
// Every public member of the 2D stand-in's Physics2DCovered types (UnityStubs/UnityEngine.Physics2D.cs, written from
// Unitys' own assemblies by `purr-cs --physics2d-stand-in`, PhysicsStandIn.cs) is used once in a game made for it, a
// method and a line each, by a simulated identity that first makes what it asks the member of (its entity's
// Rigidbody2D), and that game is lowered, as the 3D's coverage does (PhysicsCoverage.cs). A member lowers, or is
// refused; one refused with only "has no simulated version" fails: it needs its Purr in the
// lowering (Lowerer.Unity.Physics2D.cs), or the reason it has none and what to write instead. A member that takes a
// ForceMode2D is used once with each mode. What each came to is the folder's `members.expected`, a member a line,
// so a change to any is seen and a member a newer Unity adds fails until it is decided. With --purrc, the members
// that lower are compiled with the packages the folder's `purr.txt` names (Box2D): each mapping is Purr that purrc
// takes. A Rigidbody2D's members are asked of the package's PurrRigidbody2D and written under its name, as the 3D's.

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
    // The types whose every member the 2D coverage goes through, as the pieces bring them, with what a probe's method
    // says first to have a value of the type, and its name
    static readonly (string Type, string Setup, string Self)[] Physics2DCovered =
    {
        ("Rigidbody2D", "var rb = GetComponent<Rigidbody2D>();", "rb"),
        ("Physics2D", "", "Physics2D"),
        ("RaycastHit2D", "var hit = Physics2D.Raycast(v2, v2);", "hit"),
        ("Collider2D", "var found = Physics2D.OverlapPoint(v2);", "found"),
        ("Collision2D", "", "collision"),
        ("ContactPoint2D", "var contact = collision.GetContact(0);", "contact"),
        ("ContactFilter2D", "", "filter"),
    };

    // A probe of a Collision2D or a ContactPoint2D is a method handed the Collision2D, called from a marked
    // OnCollisionEnter2D: a Collision2D is only what a message is handed
    static bool Physics2DHanded(MathProbe probe) =>
        new[] { "Collision2D", "ContactPoint2D" }.Any(t => probe.Label.StartsWith(t + ".", StringComparison.Ordinal) || probe.Label.StartsWith("new " + t + "(", StringComparison.Ordinal));

    // The probe's fields: a value of each type the members take and give
    static readonly (string Type, string Field)[] Physics2DSlots =
    {
        ("float", "f"), ("int", "i"), ("bool", "b"), ("Vector2", "v2"), ("Vector3", "v3"), ("Quaternion", "q"), ("Ray", "ray"), ("ContactFilter2D", "filter"),
    };

    static readonly string[] ForceModes2D = { "Force", "Impulse" };

    // purr-cs --physics2d-members: the members the 2D coverage goes through, a line each
    static int Physics2DMembers()
    {
        foreach (var probe in Physics2DProbes(new List<string>(), CSharpCompilation.Create("Members", new SyntaxTree[0], References())))
            Console.WriteLine(probe.Label);
        return 0;
    }

    static int Physics2DCoverage(string folder, string purrc, bool update)
    {
        var problems = new List<string>();
        var references = CSharpCompilation.Create("Coverage", new SyntaxTree[0], References());
        // The lowering's tables against Rigidbody2D's members, then each member lowered
        problems.AddRange(Lowerer.Rigidbody2DCoverage(references));
        problems.AddRange(Lowerer.Query2DCoverage(references));
        problems.AddRange(Lowerer.Touch2DCoverage(references));
        var probes = Physics2DProbes(problems, references);
        if (purrc == null)
        {
            Console.Error.WriteLine("purr-cs: --physics2d-coverage needs --purrc, which writes the Box2D package's C# the probes use");
            return 1;
        }
        var purr = new List<string>();
        var list = Path.Combine(folder, "purr.txt");
        if (File.Exists(list))
            purr.AddRange(File.ReadAllLines(list).Select(l => l.Trim()).Where(l => l.Length > 0).Select(l => Path.Combine(folder, l)));
        var temp = Path.Combine(Path.GetTempPath(), "purr-cs-physics2d-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temp);
        try
        {
            string file = Path.Combine(temp, "UnityPhysics2DProbes.cs");
            var asked = probes.Where(p => p.Code != null).ToList();
            var result = LowerPhysics2DProbes(file, asked, purr, purrc, out var lines);
            if (result == null)
                return 1;
            foreach (var probe in asked)
                probe.Outcome = "mapped";
            foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
            {
                int line = diagnostic.Location.GetLineSpan().StartLinePosition.Line + 1;
                if (!lines.TryGetValue(line, out var probe))
                {
                    problems.Add($"{diagnostic.Id} outside every member's line: {diagnostic.Message}");
                    continue;
                }
                if (diagnostic.Message.Contains("has no simulated version"))
                    problems.Add($"{probe.Label} is neither mapped nor refused with a reason (Lowerer.Unity.Physics2D.cs)");
                if (probe.Outcome == "mapped")
                    probe.Outcome = "refused: " + diagnostic.Id + ": " + diagnostic.Message;
            }

            // ...then the ones that lower, alone: no diagnostic, and Purr that purrc takes with the package
            var mapped = probes.Where(p => p.Outcome == "mapped").ToList();
            result = LowerPhysics2DProbes(file, mapped, purr, purrc, out lines);
            if (result == null)
                return 1;
            foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
                problems.Add($"with only the members that lower, {diagnostic.Id}: {diagnostic.Message}");
            if (!result.Failed)
            {
                var refused = new List<string>();
                if (!Compile(purrc, result, null, PurrArguments(purr), refused))
                {
                    foreach (var error in refused)
                    {
                        int open = error.IndexOf('('), close = error.IndexOf(')');
                        var of = open > 0 && close > open && int.TryParse(error.Substring(open + 1, close - open - 1), out var line) && lines.TryGetValue(line, out var probe) ? probe : null;
                        problems.Add(of == null ? "purrc: " + error : $"{of.Label} lowers to Purr that purrc refuses ({of.Code}):{error.Substring(close + 2)}");
                    }
                    if (refused.Count == 0)
                    {
                        Compile(purrc, result, null, PurrArguments(purr));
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
        foreach (var (unitys, _, _) in Physics2DCovered)
        {
            string type = TwinOf(references, unitys)?.Name ?? unitys;
            var of = probes.Where(p => p.Label.StartsWith(type + ".", StringComparison.Ordinal) || p.Label.StartsWith("new " + type + "(", StringComparison.Ordinal)).ToList();
            counts.Append(CoverageCounts(type, of));
        }
        string all = counts.ToString() + text;
        string expected = Path.Combine(folder, "members.expected");
        if (update)
            File.WriteAllText(expected, all);
        else if (!File.Exists(expected))
            problems.Add($"no {expected}: `purr-cs --physics2d-coverage {folder} --update` writes it");
        else if (!SameText(File.ReadAllText(expected), all, "what each member of Unity's 2D physics came to", expected))
            problems.Add("a member came to something else than members.expected says: `purr-cs --physics2d-coverage <folder> --update` writes it again, once the change is meant");
        foreach (var problem in problems)
            Console.Error.WriteLine("  " + problem);
        return problems.Count == 0 ? 0 : 1;
    }

    // The game of the probes: an identity with a field of each slot's type, and a [Simulate] method a member, on a
    // line of its own, that first makes the value it asks the member of (Physics2DCovered)
    static LoweringResult LowerPhysics2DProbes(string file, List<MathProbe> probes, List<string> purr, string purrc, out Dictionary<int, MathProbe> lines)
    {
        lines = new Dictionary<int, MathProbe>();
        var text = new StringBuilder();
        text.Append("using System;\nusing System.Collections.Generic;\nusing PurrNet.Cheetah;\nusing UnityEngine;\n\n");
        text.Append("public struct Main : IScene { }\n\n");
        // The file's script class first (PCS0526)
        text.Append("public class Probe : SimulatedIdentity\n{\n");
        foreach (var (type, field) in Physics2DSlots)
            text.Append("    public ").Append(type).Append(' ').Append(field).Append(";\n");
        int line = 10 + Physics2DSlots.Length;
        var handed = new List<int>();
        for (int i = 0; i < probes.Count; i++)
        {
            if (Physics2DHanded(probes[i]))
            {
                text.Append("    void P").Append(i).Append("(Collision2D collision) { ").Append(probes[i].Code).Append(" }\n");
                handed.Add(i);
            }
            else
                text.Append("    [Simulate] void P").Append(i).Append("() { ").Append(probes[i].Code).Append(" }\n");
            lines[line++] = probes[i];
        }
        if (handed.Count > 0)
            text.Append("    [On<Events.Touched2D>] void OnCollisionEnter2D(Collision2D collision) { ").Append(string.Concat(handed.Select(i => "P" + i + "(collision); "))).Append("}\n");
        text.Append("}\n");
        // An entity with the identity and a body, for its systems to run for (purrc says of one that never runs), and
        // the Target a body is sent to a place with (MovePosition: the build gives one to an object whose class sends it)
        // and the Weight its mass and inertia are kept in (the build gives one to an object whose class weighs it)
        text.Append("\npublic static class Probes\n{\n");
        text.Append("    [On<Events.EarlySpawned>, With<Main>] static void Setup() => PurrNet.Cheetah.Match.Spawn(new Probe(), new PurrNet.Cheetah.Game.Box2D.Body(), new PurrNet.Cheetah.Game.Box2D.Target(), new PurrNet.Cheetah.Game.Box2D.Weight());\n");
        text.Append("}\n");
        File.WriteAllText(file, text.ToString());
        var written = text.ToString().Split('\n');
        foreach (var pair in lines)
        {
            if (!written[pair.Key - 1].Contains(pair.Value.Code))
                throw new InvalidOperationException("the probes' lines are counted wrong");
        }
        return Lower(new List<string> { file }, purr, purrc, "Game", null, out _, out _);
    }

    // A probe for every public member of the covered types: properties read and written, methods (once with each
    // ForceMode2D where they take one), constructors
    static List<MathProbe> Physics2DProbes(List<string> problems, Compilation compilation)
    {
        var probes = new List<MathProbe>();
        foreach (var (typeName, setup, receiver) in Physics2DCovered)
        {
            var type = compilation.GetTypeByMetadataName("UnityEngine." + typeName);
            if (type == null)
            {
                problems.Add($"UnityEngine.{typeName} isn't referenced");
                continue;
            }
            // A body or a joint is the package's own of Unity's name, which the match has (PurrRigidbody): Unity's
            // members, asked of it
            var twin = TwinOf(compilation, typeName);
            string written = twin?.Name ?? typeName;
            var of = new List<MathProbe>();
            foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
            {
                string self = member.IsStatic ? written : receiver;
                string first = member.IsStatic || setup.Length == 0 ? "" : setup.Replace("<" + typeName + ">", "<" + written + ">") + " ";
                switch (member)
                {
                    case IPropertySymbol property when !property.IsIndexer:
                        if (property.GetMethod != null)
                            of.Add(twin != null && !TwinHas(twin, property) ? TwinLacks(twin, typeName, $"{written}.{property.Name}")
                                : new MathProbe { Label = $"{written}.{property.Name}", Code = first + Physics2DKeep(property.Type, $"{self}.{property.Name}") });
                        if (property.SetMethod != null && twin != null && !TwinHas(twin, property, set: true))
                            of.Add(TwinLacks(twin, typeName, $"{written}.{property.Name} ="));
                        else if (property.SetMethod != null)
                        {
                            string value = Physics2DValue(property.Type);
                            if (value == null)
                                problems.Add($"{written}.{property.Name} is of a type the coverage has no value of (Physics2DCoverage.cs, Physics2DValue)");
                            else
                            {
                                string back = type.IsValueType ? " " + Physics2DKeep(property.Type, $"{self}.{property.Name}") : "";
                                of.Add(new MathProbe { Label = $"{written}.{property.Name} =", Code = $"{first}{self}.{property.Name} = {value};{back}" });
                            }
                        }
                        break;
                    case IFieldSymbol field:
                        of.Add(new MathProbe { Label = $"{written}.{field.Name}", Code = first + Physics2DKeep(field.Type, $"{self}.{field.Name}") });
                        break;
                    case IMethodSymbol method when method.MethodKind == MethodKind.Ordinary && !method.IsOverride || method.MethodKind == MethodKind.Constructor:
                    {
                        bool moded = method.Parameters.Any(p => p.Type.Name == "ForceMode2D");
                        foreach (var mode in moded ? ForceModes2D : new string[] { null })
                        {
                            var arguments = new List<string>();
                            string missing = null;
                            string made = "";
                            foreach (var parameter in method.Parameters)
                            {
                                string buffer = parameter.RefKind == RefKind.None ? Physics2DBuffer(parameter.Type) : null;
                                if (buffer != null)
                                    made += $"var made{arguments.Count} = {buffer}; ";
                                string argument = parameter.Type.Name == "ForceMode2D" ? "ForceMode2D." + mode
                                    : parameter.RefKind == RefKind.Out ? $"out {Name(parameter.Type)} _"
                                    : buffer != null ? "made" + arguments.Count
                                    : Physics2DValue(parameter.Type);
                                missing ??= argument == null ? Name(parameter.Type) : null;
                                arguments.Add(parameter.RefKind == RefKind.In && argument != null ? "in " + argument : argument);
                            }
                            string types = string.Join(", ", method.Parameters.Select(p => p.Type.Name == "ForceMode2D" ? "ForceMode2D." + mode
                                : (p.RefKind == RefKind.Out ? "out " : p.RefKind == RefKind.In ? "in " : "") + Name(p.Type)));
                            string label = method.MethodKind == MethodKind.Constructor ? $"new {written}({types})" : $"{written}.{method.Name}({types})";
                            if (twin != null && !TwinHas(twin, method))
                            {
                                of.Add(TwinLacks(twin, typeName, label));
                                continue;
                            }
                            if (missing != null)
                            {
                                problems.Add($"{label} takes a {missing}, which the coverage has no value of (Physics2DCoverage.cs, Physics2DValue)");
                                break;
                            }
                            string call = method.MethodKind == MethodKind.Constructor ? $"new {written}({string.Join(", ", arguments)})" : $"{self}.{method.Name}({string.Join(", ", arguments)})";
                            string before = (method.MethodKind == MethodKind.Constructor ? "" : first) + made;
                            of.Add(new MathProbe { Label = label, Code = before + Physics2DKeep(method.MethodKind == MethodKind.Constructor ? type : method.ReturnType, call) });
                        }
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

    // A buffer a member fills, made in a local before the call as a game's code makes it (a call that changes the array
    // or list it is handed is handed a variable, PCS0015): an array of four, an empty list
    static string Physics2DBuffer(ITypeSymbol type)
    {
        if (type is IArrayTypeSymbol array)
            return $"new {Name(array.ElementType)}[4]";
        if (type is INamedTypeSymbol { Name: "List", Arity: 1 } list && list.ContainingNamespace.ToDisplayString() == "System.Collections.Generic")
            return $"new List<{Name(list.TypeArguments[0])}>()";
        return null;
    }

    // A value of a type: the probe's field of it, an enum's member that is no default, a LayerMask, a filter, text,
    // a collider found where the probe's body is, the probe's own body, and for any other object none
    static string Physics2DValue(ITypeSymbol type)
    {
        string name = Name(type);
        if (name == "Collider2D")
            return "Physics2D.OverlapPoint(v2)";
        if (name == "Rigidbody2D")
            return "GetComponent<Rigidbody2D>()";
        foreach (var (slot, field) in Physics2DSlots)
        {
            if (slot == name)
                return field;
        }
        if (type.TypeKind == TypeKind.Enum)
        {
            var members = type.GetMembers().OfType<IFieldSymbol>().Where(f => f.HasConstantValue).ToList();
            var chosen = members.FirstOrDefault(f => Convert.ToInt64(f.ConstantValue) != 0) ?? members.FirstOrDefault();
            return chosen == null ? null : name + "." + chosen.Name;
        }
        // Typed, as two overloads can take an object of each of two types
        if (type.TypeKind == TypeKind.Array || type.TypeKind == TypeKind.Class)
            return $"({name})null";
        switch (name)
        {
            case "LayerMask":
                return "new LayerMask()";
            case "ContactFilter2D":
                return "new ContactFilter2D()";
            case "RaycastHit2D":
                return "new RaycastHit2D()";
            case "string":
                return "\"\"";
        }
        return null;
    }

    // What a member gives, kept where the Purr written uses it: in the probe's field of its type, an enum compared
    // with one of its members, anything else in a local
    static string Physics2DKeep(ITypeSymbol type, string value)
    {
        if (type.SpecialType == SpecialType.System_Void)
            return value + ";";
        string name = Name(type);
        foreach (var (slot, field) in Physics2DSlots)
        {
            if (slot == name)
                return $"{field} = {value};";
        }
        if (type.TypeKind == TypeKind.Enum)
            return $"b = {value} == {Physics2DValue(type)};";
        return $"var kept = {value};";
    }
}
