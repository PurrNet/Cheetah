// purr-cs --math-coverage <folder> [--purrc <purrc>] [--update]: Unity's math, member by member.
// Every public member of the stand-in's Mathf, Vector2/3/4, Vector2Int/3Int, Quaternion and Color (constructors and
// operators too) is written once in a game made for it, a system and a line each, and that game is lowered. A member
// lowers, or is refused; one refused with only "isn't mapped to Purr" fails: it needs Purr's spelling in the lowering,
// or the reason it has none and what to write (Lowerer.UnityMathRefused). What each member came to is the folder's
// `members.expected`, a member a line, so a change to any is seen and a member a newer Unity adds fails until it is
// decided. With --purrc, the members that lower are compiled: each mapping is Purr that purrc takes.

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
    static readonly string[] MathTypes = { "Mathf", "Vector2", "Vector3", "Vector4", "Vector2Int", "Vector3Int", "Quaternion", "Color" };

    // The probe's component: a field of each type the members take and give.
    static readonly (string Type, string Field)[] MathSlots =
    {
        ("float", "f"), ("int", "i"), ("bool", "b"), ("Vector2", "v2"), ("Vector3", "v3"), ("Vector4", "v4"),
        ("Vector2Int", "i2"), ("Vector3Int", "i3"), ("Quaternion", "q"), ("Color", "c"),
    };

    sealed class MathProbe
    {
        public string Label;    // `Mathf.Atan2(float, float)`
        public string Code;     // the statements that use the member
        public string Outcome;  // `mapped`, or `refused: <ID>: <message>`
    }

    // purr-cs --math-members [<UnityEngine.CoreModule.dll>]: the members the coverage goes through, a line each: the
    // stand-in's, or a Unity's own (Editor/Data/Managed/UnityEngine/UnityEngine.CoreModule.dll), whose list the
    // stand-in's must be. The two compared say what a newer Unity added.
    static int MathMembers(string unity)
    {
        var references = unity == null ? References() : new[] { MetadataReference.CreateFromFile(typeof(object).Assembly.Location), MetadataReference.CreateFromFile(unity) };
        foreach (var probe in MathProbes(new List<string>(), CSharpCompilation.Create("Members", new SyntaxTree[0], references)))
            Console.WriteLine(probe.Label);
        return 0;
    }

    static int MathCoverage(string folder, string purrc, bool update)
    {
        // The members are lowered together, where a helper one member's Purr calls may be there for another's: that
        // each helper brings the ones it calls is checked of the helpers themselves
        var problems = new List<string>(Lowerer.UnityHelperProblems());
        var probes = MathProbes(problems, CSharpCompilation.Create("Coverage", new SyntaxTree[0], References()));
        var temp = Path.Combine(Path.GetTempPath(), "purr-cs-math-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temp);
        try
        {
            // First every member: which lower, and what the others are told
            string file = Path.Combine(temp, "UnityMathProbes.cs");
            var result = LowerProbes(file, probes, out var lines);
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
                if (diagnostic.Message.Contains("has no simulated version"))
                    problems.Add($"{probe.Label} is neither mapped nor refused with a reason (Lowerer.UnityMathRefused)");
                if (probe.Outcome == "mapped")
                    probe.Outcome = "refused: " + diagnostic.Id + ": " + diagnostic.Message;
            }

            // ...then the ones that lower, alone: no diagnostic, and Purr that purrc takes
            var mapped = probes.Where(p => p.Outcome == "mapped").ToList();
            result = LowerProbes(file, mapped, out lines);
            if (result == null)
                return 1;
            foreach (var diagnostic in result.Diagnostics)
                problems.Add($"with only the members that lower, {diagnostic.Id}: {diagnostic.Message}");
            if (purrc != null && !result.Failed)
            {
                var refused = new List<string>();
                if (!Compile(purrc, result, null, null, refused))
                {
                    foreach (var error in refused)
                    {
                        // `UnityMathProbes.cs(12): message`, the line a member's
                        int open = error.IndexOf('('), close = error.IndexOf(')');
                        var of = open > 0 && close > open && int.TryParse(error.Substring(open + 1, close - open - 1), out var line) && lines.TryGetValue(line, out var probe) ? probe : null;
                        problems.Add(of == null ? "purrc: " + error : $"{of.Label} lowers to Purr that purrc refuses ({of.Code}):{error.Substring(close + 2)}");
                    }
                    // What it says that is no error (a warning) is said as it says it
                    if (refused.Count == 0)
                    {
                        Compile(purrc, result, null, null);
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
        string expected = Path.Combine(folder, "members.expected");
        if (update)
            File.WriteAllText(expected, text.ToString());
        else if (!File.Exists(expected))
            problems.Add($"no {expected}: `purr-cs --math-coverage {folder} --update` writes it");
        else if (!SameText(File.ReadAllText(expected), text.ToString(), "what each member of Unity's math came to", expected))
            problems.Add("a member came to something else than members.expected says: `purr-cs --math-coverage <folder> --update` writes it again, once the change is meant");
        foreach (var problem in problems)
            Console.Error.WriteLine("  " + problem);
        return problems.Count == 0 ? 0 : 1;
    }

    // The game of the probes: a component with a field of each type, and a system a member on a line of its own.
    static LoweringResult LowerProbes(string file, List<MathProbe> probes, out Dictionary<int, MathProbe> lines)
    {
        lines = new Dictionary<int, MathProbe>();
        var text = new StringBuilder();
        text.Append("using System;\nusing PurrNet.Cheetah;\nusing UnityEngine;\n\n");
        text.Append("public struct Probe : IComponent\n{\n");
        foreach (var (type, field) in MathSlots)
            text.Append("    public ").Append(type).Append(' ').Append(field).Append(";\n");
        text.Append("}\n\npublic struct Main : IScene { }\n\npublic static class Probes\n{\n");
        text.Append("    [On<Events.EarlySpawned>, With<Main>] static void Setup() => PurrNet.Cheetah.Match.Spawn(new Probe { i = 1 });\n");
        int line = 14 + MathSlots.Length;
        for (int i = 0; i < probes.Count; i++)
        {
            text.Append("    [Simulate] static void P").Append(i).Append("(ref Probe h) { ").Append(probes[i].Code).Append(" }\n");
            lines[line++] = probes[i];
        }
        text.Append("}\n");
        File.WriteAllText(file, text.ToString());
        // The line counted is the line written
        var written = text.ToString().Split('\n');
        foreach (var pair in lines)
        {
            if (!written[pair.Key - 1].Contains(pair.Value.Code))
                throw new InvalidOperationException("the probes' lines are counted wrong");
        }
        return Lower(new List<string> { file }, new List<string>(), null, "Game", null, out _, out _);
    }

    // A probe for every public member of the math types that Unity hasn't marked obsolete: fields, properties (read,
    // and written where they can be), methods of their own (not `object`'s), constructors, operators and conversions.
    static List<MathProbe> MathProbes(List<string> problems, Compilation compilation)
    {
        var probes = new List<MathProbe>();
        foreach (var typeName in MathTypes)
        {
            var type = compilation.GetTypeByMetadataName("UnityEngine." + typeName);
            if (type == null)
            {
                problems.Add($"UnityEngine.{typeName} isn't referenced");
                continue;
            }
            var of = new List<MathProbe>();
            foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
            {
                if (member.GetAttributes().Any(a => a.AttributeClass?.Name == "ObsoleteAttribute"))
                    continue;
                string self = member.IsStatic ? typeName : Value(type);
                switch (member)
                {
                    case IFieldSymbol field:
                        of.Add(new MathProbe { Label = $"{typeName}.{field.Name}", Code = Keep(field.Type, $"{self}.{field.Name}") });
                        break;
                    case IPropertySymbol property when property.IsIndexer:
                        if (property.GetMethod != null)
                            of.Add(new MathProbe { Label = $"{typeName}[int]", Code = Keep(property.Type, $"{self}[0]") });
                        if (property.SetMethod != null)
                            of.Add(new MathProbe { Label = $"{typeName}[int] =", Code = $"{self}[0] = {Value(property.Type)};" });
                        break;
                    case IPropertySymbol property:
                        if (property.GetMethod != null)
                            of.Add(new MathProbe { Label = $"{typeName}.{property.Name}", Code = Keep(property.Type, $"{self}.{property.Name}") });
                        if (property.SetMethod != null)
                            of.Add(new MathProbe { Label = $"{typeName}.{property.Name} =", Code = $"{self}.{property.Name} = {Value(property.Type)};" });
                        break;
                    // A conversion: where the value is taken as the other type, and written as a cast
                    case IMethodSymbol conversion when conversion.MethodKind == MethodKind.Conversion:
                    {
                        string from = Value(conversion.Parameters[0].Type), label = $"{typeName} {(conversion.Name == "op_Implicit" ? "implicit" : "explicit")} operator {Name(conversion.ReturnType)}({Name(conversion.Parameters[0].Type)})";
                        if (from == null || Value(conversion.ReturnType) == null)
                        {
                            problems.Add($"{label} is of a type the coverage has no value of (MathCoverage.cs, Value)");
                            break;
                        }
                        if (conversion.Name == "op_Implicit")
                            of.Add(new MathProbe { Label = label, Code = Keep(conversion.ReturnType, from) });
                        of.Add(new MathProbe { Label = label + (conversion.Name == "op_Implicit" ? ", as a cast" : ""), Code = Keep(conversion.ReturnType, $"({Name(conversion.ReturnType)}){from}") });
                        break;
                    }
                    case IMethodSymbol method when method.MethodKind == MethodKind.Ordinary && !method.IsOverride
                        || method.MethodKind == MethodKind.Constructor || method.MethodKind == MethodKind.UserDefinedOperator:
                    {
                        var before = new List<string>();
                        var arguments = new List<string>();
                        string missing = null;
                        foreach (var parameter in method.Parameters)
                        {
                            string argument = Argument(parameter, before);
                            missing ??= argument == null ? Name(parameter.Type) : null;
                            arguments.Add(argument);
                        }
                        string types = string.Join(", ", method.Parameters.Select(p => (p.RefKind == RefKind.Ref ? "ref " : p.RefKind == RefKind.Out ? "out " : p.RefKind == RefKind.In ? "in " : p.IsParams ? "params " : "") + Name(p.Type)));
                        string label, call;
                        if (method.MethodKind == MethodKind.Constructor)
                        {
                            label = $"new {typeName}({types})";
                            call = $"new {typeName}({string.Join(", ", arguments)})";
                        }
                        else if (method.MethodKind == MethodKind.UserDefinedOperator)
                        {
                            string sign = SyntaxFacts.GetText(SyntaxFacts.GetOperatorKind(method.MetadataName));
                            label = $"{typeName} operator {sign}({types})";
                            call = arguments.Count == 1 ? sign + arguments[0] : $"{arguments[0]} {sign} {arguments[1]}";
                        }
                        else
                        {
                            label = $"{typeName}.{method.Name}({types})";
                            call = $"{self}.{method.Name}({string.Join(", ", arguments)})";
                        }
                        if (missing != null)
                        {
                            problems.Add($"{label} takes a {missing}, which the coverage has no value of (MathCoverage.cs, Value)");
                            break;
                        }
                        var returns = method.MethodKind == MethodKind.Constructor ? type : method.ReturnType;
                        of.Add(new MathProbe { Label = label, Code = string.Concat(before.Select(b => b + " ")) + Keep(returns, call) });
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

    static string Name(ITypeSymbol type) => type.ToDisplayString(SymbolDisplayFormat.MinimallyQualifiedFormat);

    // A value of a type, from the probe's component.
    static string Value(ITypeSymbol type)
    {
        string name = Name(type);
        foreach (var (slot, field) in MathSlots)
        {
            if (slot == name)
                return "h." + field;
        }
        switch (name)
        {
            case "string": return "\"0.0\"";
            case "ushort": return "(ushort)h.i";
            case "IFormatProvider": return "null";
        }
        return null;
    }

    static string Argument(IParameterSymbol parameter, List<string> before)
    {
        if (parameter.IsParams && parameter.Type is IArrayTypeSymbol array)
        {
            // Three, so that an overload of two isn't the one called
            string one = Value(array.ElementType);
            return one == null ? null : $"{one}, {one}, {one}";
        }
        string value = Value(parameter.Type);
        if (value == null)
            return null;
        if (parameter.RefKind == RefKind.Ref)
        {
            before.Add($"var r{parameter.Ordinal} = {value};");
            return "ref r" + parameter.Ordinal;
        }
        if (parameter.RefKind == RefKind.Out)
            // The last of them into the component, so the Purr written uses what the method gives
            return parameter.Ordinal == ((IMethodSymbol)parameter.ContainingSymbol).Parameters.Length - 1 ? "out " + value : "out var o" + parameter.Ordinal;
        return value;
    }

    // What a member gives is kept in the component's field of its type, so the Purr written uses it.
    static string Keep(ITypeSymbol type, string value)
    {
        if (type.SpecialType == SpecialType.System_Void)
            return value + ";";
        string slot = MathSlots.Any(s => s.Type == Name(type)) ? Value(type) : null;
        return slot != null ? $"{slot} = {value};" : $"var kept = {value};";
    }
}
