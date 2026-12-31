// purr-cs --effects-coverage <folder> [--host godot] [--purrc <purrc>] [--update]: a call that does something in every
// place an engine's member takes a value: what the member is asked of, and each of its arguments.
// tests/same_answers puts such calls in every place of the language, and runs both. The engine's members it can't run,
// and what a member lowers to may name what it's given twice (`Pick().forward`), in another order (`a.DirectionTo(b)` is
// `b - a`), or not at all. So each public member of the engine's stand-in, and of Cheetah's own types, is used by itself,
// alone, for a local, and in a condition that nothing can be written before, with a call in each place: one that gives
// the value itself, and one that gives the object it's reached through. What it lowers to has each call once, in
// C#'s order, or the line is refused in words. `refused.expected` lists those whose call can't be kept: a lost line
// (PUR0001), or one that needs a local before it (PCS0132).

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using PurrNet.Cheetah.CSharp;

static partial class Program
{
    sealed class EffectsPlace
    {
        public string Member, Code, Refused;
        public int From, To;                // Its calls' numbers
        public string Said => Member + ": `" + Regex.Replace(Code, @"\b(T\d+|Of)\(\d+\)", "call()") + "`";
    }

    sealed class EffectsGame
    {
        public readonly List<EffectsPlace> Places = new List<EffectsPlace>();
        public readonly List<ITypeSymbol> Types = new List<ITypeSymbol>(); // What the calls give: T0(), T1(), ...
        public readonly HashSet<int> Without = new HashSet<int>();         // Those simulated code has none of
        int calls = 100;
        bool through, reached;

        // A call that gives a `type`, and does something: it adds its number, by which it's found. `through`: one that
        // gives an object, which is asked for its Transform, its component or its parent of that type
        public string Call(ITypeSymbol type)
        {
            if (through && Reached(type) is string by)
            {
                reached = true;
                return $"Of({++calls})" + by;
            }
            int at = Types.FindIndex(known => SymbolEqualityComparer.Default.Equals(known, type));
            if (at < 0)
            {
                at = Types.Count;
                Types.Add(type);
            }
            return $"T{at}({++calls})";
        }

        static string Reached(ITypeSymbol type)
        {
            if (type.Name is "Transform" or "GameObject" && !godotHost)
                return type.Name == "Transform" ? ".transform" : ".gameObject";
            for (var t = type; t != null; t = t.BaseType)
                if (t.Name == (godotHost ? "Node" : "Component"))
                    return (godotHost ? ".GetParent<" : ".GetComponent<") + type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat) + ">()";
            return null;
        }

        public void Add(string member, Func<string> code)
        {
            foreach (bool by in new[] { false, true })
            {
                int from = calls + 1;
                through = by;
                reached = false;
                string line = code();
                if (reached == by)
                    Places.Add(new EffectsPlace { Member = member, Code = line, From = from, To = calls });
            }
            through = false;
        }

        public static IEnumerable<int> TypesIn(string code) => Regex.Matches(code, @"\bT(\d+)\(").Select(call => int.Parse(call.Groups[1].Value));
    }

    static int EffectsCoverage(string folder, string purrc, bool update)
    {
        if (!OnlyListedIsHarmless())
            return 1;
        var purr = File.ReadAllLines(Path.Combine(folder, "purr.txt")).Select(l => l.Trim()).Where(l => l.Length > 0).Select(l => Path.Combine(folder, l)).ToList();
        var game = EffectsPlaces();
        // Under a plain node what a node is asked of its place, and given, is lines of its own (Lowerer.Godot.Plain.cs): its members once more
        if (plainParents != null)
            game.Places.RemoveAll(place => !Regex.IsMatch(place.Member, @"^(Node|Node2D|Node3D|Simulated\w+)\."));
        // An error hides the lines that are lost, and a member that isn't the match's hides its errors: until there are none
        LoweringResult result;
        int refused;
        do
        {
            foreach (var place in game.Places.Where(place => place.Refused == null && EffectsGame.TypesIn(place.Code).Any(game.Without.Contains)))
                place.Refused = "";
            if (!EffectsLower(game, purr, purrc, out result, out refused))
                return 1;
        }
        while (refused > 0);
        var problems = new List<string>();
        var bodies = Regex.Matches(result.Purr, @"^system Uses_Case(\d+)\b[^\n]*\n\{\r?\n(.*?)^\}", RegexOptions.Multiline | RegexOptions.Singleline).ToDictionary(m => int.Parse(m.Groups[1].Value), m => m.Groups[2].Value);
        for (int i = 0; i < game.Places.Count; i++)
        {
            var place = game.Places[i];
            if (place.Refused != null)
                continue;
            if (!bodies.TryGetValue(i, out var body))
            {
                problems.Add(place.Said + " came to nothing");
                continue;
            }
            int after = -1;
            for (int call = place.From; call <= place.To; call++)
            {
                var came = Regex.Matches(body, @"\bUses_(?:T\d+|Of)\((?:\w+, )?" + call + @"\)");
                string wrong = came.Count == 0 ? "loses a call" : came.Count > 1 ? "makes a call more than once" : came[0].Index < after ? "makes its calls in another order"
                    : Sometimes(body, came[0].Index) && !Sometimes(place.Code, Regex.Match(place.Code, @"\(" + call + @"\)").Index) ? "makes a call only sometimes" : null;
                if (wrong != null)
                {
                    problems.Add(place.Said + " " + wrong + ":\n" + body.TrimEnd());
                    break;
                }
                after = came[0].Index;
            }
        }
        foreach (var problem in problems)
            Console.Error.WriteLine("purr-cs: " + problem);
        var kept = new StringBuilder();
        foreach (var said in game.Places.Where(place => place.Refused is "PUR0001" or "PCS0132").Select(place => place.Refused + " " + place.Said).Distinct())
            kept.Append(said).Append('\n');
        Console.WriteLine($"{game.Places.Count} uses of the engine's members: {game.Places.Count(place => place.Refused == null)} with each call once and in order, {game.Places.Count(place => place.Refused != null)} refused");
        if (plainParents != null)
            return problems.Count == 0 && game.Places.Count > 0 ? 0 : 1;
        string file = Path.Combine(folder, "refused.expected");
        if (update)
            File.WriteAllText(file, kept.ToString());
        else if (!SameText(File.ReadAllText(file).Replace("\r\n", "\n"), kept.ToString(), "what is refused for its calls", file))
            return 1;
        return problems.Count == 0 ? 0 : 1;
    }

    // What does nothing is a list (Lowerer.Lost.Harmless.cs): each name in it is a member there is, and the same names on a
    // type that isn't in it do something, whoever's it is
    static bool OnlyListedIsHarmless()
    {
        var wrong = new List<string>();
        var known = new[] { References(), GodotReferences() }.Select(references => CSharpCompilation.Create("Listed", new SyntaxTree[0], references)).ToList();
        IEnumerable<INamedTypeSymbol> within(INamespaceOrTypeSymbol space) => space.GetMembers().OfType<INamespaceOrTypeSymbol>()
            .SelectMany(member => (member is INamedTypeSymbol type ? new[] { type } : Enumerable.Empty<INamedTypeSymbol>()).Concat(within(member)));
        var there = new HashSet<string>(known.SelectMany(host => within(host.GlobalNamespace)).SelectMany(type => type.GetMembers().OfType<IMethodSymbol>().Where(Lowerer.IsHarmless)
            .SelectMany(method => new[] { method.Name, "*" }).Select(name => Lowerer.NamedInList(type) + "." + name)));
        wrong.AddRange(Lowerer.HarmlessMembers.Where(member => !there.Contains(member)).Select(member => $"`{member}` is listed as harmless, and no engine has it"));
        // One that writes in what it's given does something. These take a list or an array too, and only read it
        const string reading = " System.String System.Array System.BitConverter System.Linq.Enumerable Godot.Variant Godot.TileMapLayer Godot.PhysicsRayQueryParameters2D Godot.PhysicsRayQueryParameters3D PurrNet.Cheetah.ParallelLoops ";
        static bool written(IParameterSymbol p) => p.RefKind == RefKind.Ref || p.Type is IPointerTypeSymbol || p.Type is INamedTypeSymbol { Name: "Span" or "Memory" };
        static bool filled(IParameterSymbol p) => !p.IsParams && (p.Type is IArrayTypeSymbol || p.Type is INamedTypeSymbol { Name: "List" or "Array" or "Dictionary" or "HashSet" or "IList" or "ICollection" or "StringBuilder" });
        wrong.AddRange(known.SelectMany(host => within(host.GlobalNamespace)).SelectMany(type => type.GetMembers().OfType<IMethodSymbol>().Where(Lowerer.IsHarmless)
            .Where(method => method.ReturnsVoid || method.Parameters.Any(p => written(p) || filled(p) && !reading.Contains(" " + Lowerer.NamedInList(type) + " "))))
            .Select(method => $"`{method.ToDisplayString()}` is listed as harmless, and may write in what it's given").Distinct());
        string members = string.Join(" ", Lowerer.HarmlessMembers.Select(member => member.Substring(member.LastIndexOf('.') + 1)).Where(name => name != "*").Distinct()
            .Select(name => $"public static int {name}(int by) => by; public int {name}() => 1; public static bool {name}<T>(out T found) {{ found = default; return true; }}"));
        var spaces = Lowerer.HarmlessMembers.Select(member => Regex.Match(member, @"^(System(\.\w+)*|UnityEngine|Unity\.Mathematics|Godot|PurrNet\.Cheetah)(?=\.\w+\.[\w*]+$)").Value).Where(space => space.Length > 0).Distinct();
        var others = CSharpCompilation.Create("Unlisted", new[] { CSharpSyntaxTree.ParseText(string.Join("\n", spaces.Select(space => $"namespace {space} {{ public class Unlisted {{ {members} }} }}"))) }, known[0].References, new CSharpCompilationOptions(OutputKind.DynamicallyLinkedLibrary));
        using var file = new MemoryStream();
        var made = others.Emit(file);
        if (!made.Success)
            throw new InvalidOperationException(string.Join("\n", made.Diagnostics.Where(d => d.Severity == DiagnosticSeverity.Error)));
        file.Position = 0;
        var unlisted = CSharpCompilation.Create("Uses", new SyntaxTree[0], known[0].References.Append(MetadataReference.CreateFromStream(file)));
        int asked = 0;
        foreach (var method in within(unlisted.GlobalNamespace).Where(type => type.Name == "Unlisted").SelectMany(type => type.GetMembers().OfType<IMethodSymbol>()))
        {
            asked++;
            if (Lowerer.IsHarmless(method))
                wrong.Add($"`{method.ToDisplayString()}` is harmless, and nobody listed it");
        }
        foreach (var said in wrong)
            Console.Error.WriteLine("purr-cs: " + said);
        return wrong.Count == 0 && asked > 0;
    }

    // Lowers every use that isn't refused yet: `refused` is how many are now, each marked with why
    static bool EffectsLower(EffectsGame game, List<string> purr, string purrc, out LoweringResult result, out int refused)
    {
        refused = 0;
        var text = new StringBuilder();
        var lines = new List<object> { null }; // Whose each line is: a place's, or a type's number
        void line(string code, object of = null)
        {
            text.Append(code).Append('\n');
            lines.Add(of);
        }
        line((godotHost ? "using Godot;" : "using UnityEngine;") + " using PurrNet.Cheetah;");
        line("public partial class Uses : " + (godotHost ? "SimulatedRigidBody3D" : "SimulatedIdentity"));
        line("{");
        line("    public int number;");
        line("    public Uses of;");
        line("    Uses Of(int call) { number += call; return of; }");
        var used = new HashSet<int>(game.Places.Where(place => place.Refused == null).SelectMany(place => EffectsGame.TypesIn(place.Code)));
        foreach (int i in used.OrderBy(i => i))
        {
            var type = game.Types[i];
            string name = type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
            bool kept = type.IsReferenceType && type.SpecialType != SpecialType.System_String;
            string gives = kept ? "of" + i : type.SpecialType == SpecialType.System_String ? "\"text\"" : type.SpecialType is SpecialType.System_Int32 or SpecialType.System_Single ? "call" : $"default({name})";
            line($"    {(kept ? $"public {name} of{i}; " : "")}{name} T{i}(int call) {{ number += call; return {gives}; }}", i);
        }
        for (int i = 0; i < game.Places.Count; i++)
            if (game.Places[i].Refused == null)
                line($"    [Simulate] void Case{i}() {{ {game.Places[i].Code} }}", game.Places[i]);
        line("}");
        var temp = Path.Combine(Path.GetTempPath(), "purr-cs-effects-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temp);
        try
        {
            var files = new List<string>
            {
                ReferenceFile(temp, "Uses.cs", text.ToString()),
                ReferenceFile(temp, "Main.cs", "using PurrNet.Cheetah;\n[assembly: Settings(title = \"Effects\", tickRate = 60)]\npublic struct Main : IScene { }\n"),
            };
            var said = Console.Error;
            result = null;
            var csharp = new StringWriter();
            Console.SetError(csharp);
            try { result = Lower(files, purr, purrc, "Game", null, out _, out _); }
            finally { Console.SetError(said); }
            var wrong = result != null ? result.Diagnostics.Where(d => !d.IsHint).Select(d => (d.Location.GetLineSpan().StartLinePosition.Line + 1, d.Id))
                .Concat(Lowerer.LostLines(result).Select(at => (at.GetLineSpan().StartLinePosition.Line + 1, "PUR0001"))).ToList()
                : Regex.Matches(csharp.ToString(), @"Uses\.cs\((\d+),\d+\): error (\w+)").Select(m => (int.Parse(m.Groups[1].Value), m.Groups[2].Value)).ToList();
            foreach (var (at, why) in wrong)
                if (lines[at] is EffectsPlace { Refused: null } place)
                {
                    place.Refused = why;
                    refused++;
                }
                else if (lines[at] is int type && game.Without.Add(type))
                    refused++;
            if (refused > 0 || result != null && wrong.Count == 0)
                return true;
            Console.Error.WriteLine("purr-cs: the uses of the engine's members don't lower:\n" + (result == null ? csharp.ToString() : string.Join("\n", result.Diagnostics.Where(d => !d.IsHint).Select(d => d.Message))));
            return false;
        }
        finally
        {
            Directory.Delete(temp, true);
        }
    }

    // A use of each member of the engine's types, with a call wherever it takes a value
    static EffectsGame EffectsPlaces()
    {
        var game = new EffectsGame();
        var known = CSharpCompilation.Create("Effects", new SyntaxTree[0], godotHost ? GodotReferences() : References());
        IEnumerable<INamedTypeSymbol> within(INamespaceOrTypeSymbol space) => space.GetMembers().OfType<INamespaceOrTypeSymbol>()
            .SelectMany(member => (member is INamedTypeSymbol type ? new[] { type } : Enumerable.Empty<INamedTypeSymbol>()).Concat(within(member)));
        string named(ITypeSymbol type) => type.ToDisplayString(SymbolDisplayFormat.FullyQualifiedFormat);
        bool fits(ITypeSymbol type) => type.TypeKind is TypeKind.Class or TypeKind.Struct or TypeKind.Enum or TypeKind.Interface && type.DeclaredAccessibility == Accessibility.Public
            && type.SpecialType != SpecialType.System_Void && !type.IsStatic && !(type is INamedTypeSymbol { IsGenericType: true });
        // How a value is asked about in a condition, or null
        string asked(ITypeSymbol type) => type.SpecialType == SpecialType.System_Boolean ? "" : type.SpecialType is SpecialType.System_Int32 or SpecialType.System_Single ? " > 0"
            : type.Name is "Vector2" or "Vector3" or "Quaternion" ? (godotHost ? ".X > 0" : ".x > 0") : type.Name == "Color" ? (godotHost ? ".R > 0" : ".r > 0") : null;
        void uses(string member, ITypeSymbol gives, Func<string> value, bool alone = false)
        {
            if (alone)
                game.Add(member, () => value() + ";");
            if (!fits(gives))
                return;
            game.Add(member, () => "var kept = " + value() + ";");
            if (asked(gives) is string test)
                game.Add(member, () => "if (number > 1 && (" + value() + ")" + test + ") number++;");
        }
        bool isPublic(INamedTypeSymbol type) => type == null || type.DeclaredAccessibility == Accessibility.Public && !type.IsGenericType && isPublic(type.ContainingType);
        foreach (var type in within(known.GlobalNamespace)
            .Where(type => isPublic(type) && type.TypeKind is TypeKind.Class or TypeKind.Struct && type.BaseType?.Name is not ("Attribute" or "PropertyAttribute" or "Exception"))
            .Where(type => Regex.IsMatch(type.ContainingNamespace.ToDisplayString(), godotHost ? @"^(Godot|PurrNet\.Cheetah$)" : @"^(UnityEngine|PurrNet\.Cheetah$)"))
            .OrderBy(named, StringComparer.Ordinal))
        {
            foreach (var member in type.GetMembers().Where(member => member.DeclaredAccessibility == Accessibility.Public && !member.IsOverride))
            {
                string name = type.Name + "." + member.Name;
                string on() => member.IsStatic ? named(type) : game.Call(type);
                if (!member.IsStatic && !fits(type) && !(member is IMethodSymbol { MethodKind: MethodKind.Constructor }))
                    continue;
                switch (member)
                {
                    case IMethodSymbol { MethodKind: MethodKind.Ordinary } method:
                    {
                        var takes = method.Parameters;
                        if (method.IsGenericMethod && (method.TypeParameters.Length > 1 || takes.Any(p => p.Type.TypeKind == TypeKind.TypeParameter)) || takes.Any(p => p.RefKind == RefKind.Ref || p.RefKind != RefKind.Out && !fits(p.Type)))
                            break;
                        // (with and without what it takes if it's given)
                        foreach (int count in new[] { takes.Length, takes.Count(p => !p.IsOptional) }.Distinct())
                            uses(name, method.ReturnType, () => (method.IsExtensionMethod ? game.Call(takes[0].Type) : on()) + "." + method.Name + (method.IsGenericMethod ? "<Uses>" : "") + "(" + string.Join(", ", takes.Take(count).Skip(method.IsExtensionMethod ? 1 : 0).Select(p => p.RefKind == RefKind.Out ? "out _" : game.Call(p.Type))) + ")", alone: true);
                        break;
                    }
                    case IMethodSymbol { MethodKind: MethodKind.Constructor, Parameters: { Length: > 0 } takes } when !type.IsAbstract && takes.All(p => p.RefKind == RefKind.None && fits(p.Type)):
                        uses("new " + type.Name, type, () => "new " + named(type) + "(" + string.Join(", ", takes.Select(p => game.Call(p.Type))) + ")");
                        break;
                    case IMethodSymbol { MethodKind: MethodKind.UserDefinedOperator } method when method.Parameters.All(p => fits(p.Type)):
                    {
                        string sign = SyntaxFacts.GetText(SyntaxFacts.GetOperatorKind(method.Name));
                        uses(type.Name + " " + sign, method.ReturnType, () => method.Parameters.Length == 1 ? sign + game.Call(method.Parameters[0].Type) : game.Call(method.Parameters[0].Type) + " " + sign + " " + game.Call(method.Parameters[1].Type));
                        break;
                    }
                    case IMethodSymbol { MethodKind: MethodKind.Conversion } method when fits(method.Parameters[0].Type) && fits(method.ReturnType):
                        uses(method.Parameters[0].Type.Name + " to " + method.ReturnType.Name, method.ReturnType, () => "(" + named(method.ReturnType) + ")" + game.Call(method.Parameters[0].Type));
                        if (method.Name == "op_Implicit")
                            game.Add(method.Parameters[0].Type.Name + " as " + method.ReturnType.Name, () => named(method.ReturnType) + " kept = " + game.Call(method.Parameters[0].Type) + ";");
                        break;
                    case IPropertySymbol { IsIndexer: true, Parameters: { Length: 1 } by } property when property.GetMethod != null && fits(by[0].Type):
                        uses(type.Name + "[]", property.Type, () => game.Call(type) + "[" + game.Call(by[0].Type) + "]");
                        break;
                    case IPropertySymbol { IsIndexer: false } property when fits(property.Type):
                        if (property.GetMethod?.DeclaredAccessibility == Accessibility.Public && !property.IsStatic)
                            uses(name, property.Type, () => on() + "." + property.Name);
                        if (property.SetMethod?.DeclaredAccessibility == Accessibility.Public && (property.IsStatic || type.IsReferenceType))
                            game.Add(name + " set", () => on() + "." + property.Name + " = " + game.Call(property.Type) + ";");
                        break;
                    case IFieldSymbol { IsStatic: false } field when fits(field.Type):
                        uses(name, field.Type, () => on() + "." + field.Name);
                        if (type.IsReferenceType && !field.IsReadOnly)
                            game.Add(name + " set", () => on() + "." + field.Name + " = " + game.Call(field.Type) + ";");
                        break;
                }
            }
        }
        return game;
    }

    // Whether what is at `at` is only done for some values of what is beside it, or more than once: after a `?`, `&&`, `||`
    // or `??` of the expression it's in, or under an `if` or a loop (tests/same_answers/sometimes.mjs, in C#)
    static bool Sometimes(string code, int at)
    {
        int deep = 0;
        bool beside = false; // What is here is another argument, or another line
        for (int i = at - 1; i >= 0; i--)
        {
            char c = code[i];
            if (c == ')' || c == ']' || c == '}' && deep > 0)
                deep++;
            else if (c == '(' || c == '[' || c == '{')
            {
                string head = code.Substring(0, i).TrimEnd(), word = Regex.Match(head, @"\b(if|while|for|foreach|else)$").Value;
                if (deep > 0)
                {
                    if (--deep == 0 && !beside && c == '(' && word.Length > 0)
                        return true;
                    continue;
                }
                if (c == '(' && (word == "while" || word == "for") || c == '{' && word == "else")
                    return true;
                beside = false;
            }
            else if (deep > 0)
                continue;
            else if (c == ',' || c == ';' || c == '}')
            {
                beside = true;
                if (c == '}')
                    deep++;
            }
            else if (!beside && Regex.IsMatch(code.Substring(Math.Max(i - 1, 0), Math.Min(5, code.Length - Math.Max(i - 1, 0))), @"^.(?:&& |\|\| |\?\? )|^ \? |^\Welse"))
                return true;
        }
        return false;
    }
}
