// purr-cs --reference-coverage <folder> [--host godot] [--purrc <purrc>] [--update]: every settable member of every
// component, set through a reference from what a reference reads.
// The other coverages use a member alone, of the script's own entity. What goes wrong is two together: a value worked
// out before the Edit whose block has what it reads (`controller.height = Mathf.Max(height, controller.radius * 2f)`),
// or read before the line that may have changed it (`a.height = 1f; a.center = Vector3.up * b.height;`, where both may
// be one object). So each settable member is set from itself, and from each other member of its type, by a call, plainly
// and after another write, of the same reference and of a second one.
// The components are found, not listed: every public component of PurrNet.Cheetah's and the engine's own a script can
// reach, and a class of the game's, so one that is added is gone through as it is. A member that can't be set or read
// alone is left out, and listed with why. What is left lowers to Purr that purrc takes, and reads the second
// reference after the first write; or it is refused in words, which `members.expected` lists.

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
    sealed class ReferenceCase
    {
        public ReferenceClass Of;
        public string Member, Code, Refused;
        public bool Late;                   // It reads the second reference, which has to be after the first write
    }

    sealed class ReferenceClass
    {
        public string Name;                 // As the case's fields are typed
        public bool Asked;                  // Reached by GetComponent on another object: no field of the type is one
        public bool Alive;                  // A Godot node of the game's: tested by `Alive`
        public bool Flat;                   // In the 2D game
        public List<(string Name, ITypeSymbol Type)> Members = new List<(string, ITypeSymbol)>();
        public string Script => "Of" + Name;
    }

    // The engine's own components whose members the simulation keeps
    static readonly string[] ReferenceEngines = { "Transform", "BoxCollider", "SphereCollider", "CapsuleCollider", "BoxCollider2D", "CircleCollider2D", "CapsuleCollider2D", "AI.NavMeshObstacle", "AI.OffMeshLink", "Unity.AI.Navigation.NavMeshLink" };
    static readonly string[] ReferenceGodots = { "RayCast3D", "RayCast2D", "TileMapLayer", "NavigationObstacle3D", "NavigationRegion3D", "NavigationLink3D" };

    static int ReferenceCoverage(string folder, string purrc, bool update)
    {
        if (purrc == null)
        {
            Console.Error.WriteLine("purr-cs: --reference-coverage needs --purrc, which compiles what the cases lower to");
            return 1;
        }
        var problems = new List<string>();
        var classes = ReferenceClasses();
        var said = new StringBuilder();
        foreach (bool flat in new[] { false, true })
        {
            var purr = File.ReadAllLines(Path.Combine(folder, flat ? "purr2d.txt" : "purr.txt")).Select(l => l.Trim()).Where(l => l.Length > 0).Select(l => Path.Combine(folder, l)).ToList();
            var of = classes.Where(c => c.Flat == flat).ToList();
            // What can be set, and read, alone
            var alone = new List<ReferenceCase>();
            foreach (var c in of)
                foreach (var (name, type) in c.Members)
                {
                    alone.Add(new ReferenceCase { Of = c, Member = name, Code = $"a.{name} = {ReferenceValue(type)};" });
                    alone.Add(new ReferenceCase { Of = c, Member = name, Code = ReferenceKeep(type, "a." + name) });
                }
            if (!ReferenceLower(of, alone, purr, purrc, problems, out _))
                return ReferenceFailed(problems);
            var taken = alone.Where(c => c.Refused == null).ToList();
            if (!ReferenceLower(of, taken, purr, purrc, problems, out var each))
                return ReferenceFailed(problems);
            ReferenceCompile(taken, each, purr, purrc, problems);
            if (problems.Count > 0)
                return ReferenceFailed(problems);
            var cases = new List<ReferenceCase>();
            foreach (var c in of)
            {
                var usable = c.Members.Where(m => alone.Where(one => one.Of == c && one.Member == m.Name).All(one => one.Refused == null)).ToList();
                foreach (var m in usable)
                    cases.AddRange(ReferenceCases(c, m, usable));
            }
            if (!ReferenceLower(of, cases, purr, purrc, problems, out _))
                return ReferenceFailed(problems);
            // ...then those that lower, alone: Purr that purrc takes, in the order of the C#
            var kept = cases.Where(c => c.Refused == null).ToList();
            if (!ReferenceLower(of, kept, purr, purrc, problems, out var result))
                return ReferenceFailed(problems);
            foreach (var c in kept.Where(c => c.Refused != null))
                problems.Add($"{c.Of.Name}.{c.Member}: `{c.Code}`, with only the cases that lower: {c.Refused}");
            ReferenceCompile(kept, result, purr, purrc, problems);
            ReferenceOrder(kept, result.Purr, problems);
            foreach (var c in of)
            {
                var its = cases.Where(one => one.Of == c).ToList();
                said.Append(c.Name).Append(": ").Append(its.Select(one => one.Member).Distinct().Count()).Append(" members, ").Append(its.Count).Append(" cases\n");
                foreach (var m in its.GroupBy(one => one.Member))
                {
                    said.Append("  ").Append(m.Key).Append(": ").Append(m.Count(one => one.Refused == null)).Append('\n');
                    foreach (var one in m.Where(one => one.Refused != null))
                        said.Append("    ").Append(one.Code).Append(" refused: ").Append(one.Refused).Append('\n');
                }
                foreach (var m in alone.Where(one => one.Of == c && one.Refused != null).GroupBy(one => one.Member))
                    said.Append("  ").Append(m.Key).Append(" left out: ").Append(m.First().Refused).Append('\n');
            }
        }
        string all = said.ToString(), expected = Path.Combine(folder, "members.expected");
        if (update)
            File.WriteAllText(expected, all);
        else if (!File.Exists(expected))
            problems.Add($"no {expected}: `purr-cs --reference-coverage {folder}{(godotHost ? " --host godot" : "")} --purrc <purrc> --update` writes it");
        else if (!SameText(File.ReadAllText(expected), all, "what each member set through a reference came to", expected))
            problems.Add($"a member came to something else than members.expected says: `purr-cs --reference-coverage {folder}{(godotHost ? " --host godot" : "")} --purrc <purrc> --update` writes it again, once the change is meant");
        return ReferenceFailed(problems);
    }

    static int ReferenceFailed(List<string> problems)
    {
        foreach (var problem in problems.Take(40))
            Console.Error.WriteLine("  " + problem);
        if (problems.Count > 40)
            Console.Error.WriteLine($"  ...and {problems.Count - 40} more");
        return problems.Count == 0 ? 0 : 1;
    }

    static List<ReferenceClass> ReferenceClasses()
    {
        var known = CSharpCompilation.Create("References", new SyntaxTree[0], godotHost ? GodotReferences() : References());
        var found = new List<ReferenceClass>();
        void add(INamedTypeSymbol type, string name)
        {
            var c = new ReferenceClass { Name = name, Asked = !godotHost && type.Name.Contains("Joint"), Alive = name != type.Name, Flat = type.Name.Contains("2D") || type.Name == "TileMapLayer" };
            var seen = new HashSet<string>(StringComparer.Ordinal);
            for (var t = type; t != null; t = t.BaseType)
                foreach (var member in t.GetMembers())
                {
                    if (member.IsStatic || member.DeclaredAccessibility != Accessibility.Public || !seen.Add(member.Name))
                        continue;
                    // One that's there only for C# to say what to write in its place (PurrNavMeshAgent.updateUpAxis)
                    if (member.GetAttributes().Any(a => a.AttributeClass?.Name == "ObsoleteAttribute" && a.ConstructorArguments.Length == 2 && a.ConstructorArguments[1].Value is true))
                        continue;
                    var of = member is IPropertySymbol { IsIndexer: false, GetMethod: { }, SetMethod: { IsInitOnly: false, DeclaredAccessibility: Accessibility.Public } } p ? p.Type
                        : member is IFieldSymbol { IsReadOnly: false, IsConst: false } f ? f.Type : null;
                    if (of != null && ReferenceValue(of) != null)
                        c.Members.Add((member.Name, of));
                }
            c.Members.Sort((x, y) => string.CompareOrdinal(x.Name, y.Name));
            if (c.Members.Count > 0)
                found.Add(c);
        }
        bool under(INamedTypeSymbol type, string name)
        {
            for (var t = type.BaseType; t != null; t = t.BaseType)
                if (t.Name == name)
                    return true;
            return false;
        }
        foreach (var type in ReferenceTypes(known.GlobalNamespace.GetNamespaceMembers().First(n => n.Name == "PurrNet").GetNamespaceMembers().First(n => n.Name == "Cheetah")))
        {
            if (type.DeclaredAccessibility != Accessibility.Public || type.TypeKind != TypeKind.Class || type.IsStatic || type.IsGenericType)
                continue;
            if (!godotHost && type.Name.StartsWith("Purr", StringComparison.Ordinal) && under(type, "MonoBehaviour"))
                add(type, type.Name);
            // A Godot body is one a class of the game's is
            else if (godotHost && type.Name.StartsWith("Simulated", StringComparison.Ordinal) && under(type, "Node"))
                add(type, "My" + type.Name.Substring("Simulated".Length));
            else if (godotHost && type.Name.StartsWith("Purr", StringComparison.Ordinal) && under(type, "Node"))
                add(type, type.Name);
        }
        foreach (string name in godotHost ? ReferenceGodots : ReferenceEngines)
            add(known.GetTypeByMetadataName((godotHost ? "Godot." : name.StartsWith("Unity.", StringComparison.Ordinal) ? "" : "UnityEngine.") + name) ?? throw new InvalidOperationException("no " + name), name.Substring(name.LastIndexOf('.') + 1));
        return found.OrderBy(c => c.Name, StringComparer.Ordinal).ToList();
    }

    static IEnumerable<INamedTypeSymbol> ReferenceTypes(INamespaceSymbol of) => of.GetTypeMembers();

    static IEnumerable<ReferenceCase> ReferenceCases(ReferenceClass c, (string Name, ITypeSymbol Type) m, List<(string Name, ITypeSymbol Type)> all)
    {
        ReferenceCase one(string code, bool late = false) => new ReferenceCase { Of = c, Member = m.Name, Code = code, Late = late };
        string value = ReferenceValue(m.Type), gone = c.Alive ? "!a.Alive" : "a == null";
        string worked(string read) => ReferenceWorked(m.Type, read);
        yield return one($"a.{m.Name} = {worked("a." + m.Name)};");
        yield return one($"a.{m.Name} = a.{m.Name};");
        if (m.Type.SpecialType == SpecialType.System_Single)
            yield return one($"a.{m.Name} *= a.{m.Name};");
        yield return one($"if ({gone}) return; a.{m.Name} = {value}; a.{m.Name} = {worked("a." + m.Name)};");
        yield return one($"a.{m.Name} = {value}; a.{m.Name} = {worked("b." + m.Name)};", late: true);
        foreach (var o in all.Where(o => o.Name != m.Name && SymbolEqualityComparer.Default.Equals(o.Type, m.Type) && o.Type.TypeKind != TypeKind.Enum))
        {
            yield return one($"a.{m.Name} = {worked("a." + o.Name)};");
            yield return one($"a.{o.Name} = {value}; a.{m.Name} = {worked("b." + o.Name)};", late: true);
        }
    }

    // A value of a member's type, or null for a type the cases have none of
    static string ReferenceValue(ITypeSymbol type)
    {
        switch (type.SpecialType)
        {
            case SpecialType.System_Single: return "2f";
            case SpecialType.System_Int32: return "2";
            case SpecialType.System_UInt32: return "2u";
            case SpecialType.System_Boolean: return "true";
        }
        if (type.TypeKind == TypeKind.Enum)
            return type.GetMembers().OfType<IFieldSymbol>().FirstOrDefault(f => f.HasConstantValue) is IFieldSymbol first ? type.ToDisplayString() + "." + first.Name : null;
        switch (type.ToDisplayString())
        {
            case "UnityEngine.Vector2": return "Vector2.up";
            case "UnityEngine.Vector3": return "Vector3.up";
            case "UnityEngine.Quaternion": return "Quaternion.identity";
            case "Godot.Vector2": return "Vector2.Up";
            case "Godot.Vector3": return "Vector3.Up";
            case "Godot.Quaternion": return "Quaternion.Identity";
        }
        return null;
    }

    // ...and one worked out from what `read` reads, by a call
    static string ReferenceWorked(ITypeSymbol type, string read)
    {
        switch (type.SpecialType)
        {
            case SpecialType.System_Single: return $"Mathf.Max({read}, 0.5f)";
            case SpecialType.System_Int32: return $"Mathf.Max({read}, 1)";
            case SpecialType.System_UInt32: return $"(uint)Mathf.Max((int){read}, 1)";
            case SpecialType.System_Boolean: return $"Mathf.Max({read} ? 1f : 0f, 0.2f) > 0.5f";
        }
        string value = ReferenceValue(type);
        if (type.TypeKind == TypeKind.Enum)
            return $"Mathf.Max((int){read}, 1) > 1 ? {read} : {value}";
        string mix = type.Name == "Quaternion" ? "Slerp" : "Lerp";
        return godotHost ? $"{read}.{mix}({value}, 0.5f)" : $"{type.Name}.{mix}({read}, {value}, 0.5f)";
    }

    static string ReferenceKeep(ITypeSymbol type, string read) =>
        type.TypeKind == TypeKind.Enum ? $"flag = {read} == {ReferenceValue(type)};"
        : type.SpecialType == SpecialType.System_Boolean ? $"flag = {read};"
        : type.SpecialType == SpecialType.System_Single ? $"number = {read};"
        : type.SpecialType != SpecialType.None ? $"whole = (int){read};"
        : $"{type.Name.ToLowerInvariant()} = {read};";

    // The game of the cases: a script a component, a [Simulate] method a case, each on a line of its own
    static bool ReferenceLower(List<ReferenceClass> classes, List<ReferenceCase> cases, List<string> purr, string purrc, List<string> problems, out LoweringResult result)
    {
        var temp = Path.Combine(Path.GetTempPath(), "purr-cs-references-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temp);
        try
        {
            var files = new List<string>();
            var lines = new Dictionary<(string, int), ReferenceCase>();
            string field = godotHost ? "[Export] public " : "public ";
            foreach (var c in classes)
            {
                var text = new StringBuilder();
                text.Append(godotHost ? "using Godot;" : c.Name == "NavMeshObstacle" || c.Name.EndsWith("MeshLink", StringComparison.Ordinal) ? "using UnityEngine; using UnityEngine.AI; using Unity.AI.Navigation;" : "using UnityEngine;").Append(" using PurrNet.Cheetah;\n");
                text.Append("public partial class ").Append(c.Script).Append(" : SimulatedIdentity\n{\n    ");
                text.Append(c.Asked ? $"public {c.Script} a; public {c.Script} b;" : $"{field}{c.Name} a; {field}{c.Name} b;");
                text.Append(" public float number; public int whole; public bool flag; public Vector2 vector2; public Vector3 vector3; public Quaternion quaternion;\n");
                int line = 5, at = 0;
                foreach (var one in cases.Where(one => one.Of == c))
                {
                    string code = c.Asked ? Regex.Replace(one.Code, @"\b([ab])(?=\.| ==)", m => $"{m.Value}.GetComponent<{c.Name}>()") : one.Code;
                    text.Append("    [Simulate] void Case").Append(at++).Append("() { ").Append(code).Append(" }\n");
                    lines[(c.Script + ".cs", line++)] = one;
                }
                text.Append("}\n");
                if (c.Alive)
                    files.Add(ReferenceFile(temp, c.Name + ".cs", $"using PurrNet.Cheetah;\npublic partial class {c.Name} : Simulated{c.Name.Substring(2)} {{ }}\n"));
                files.Add(ReferenceFile(temp, c.Script + ".cs", text.ToString()));
            }
            // Godot's nodes are in the match, as purrc says of what no entity is
            var made = classes.Where(c => c.Alive).Select(c => $" Match.Spawn(new {c.Name}());").ToList();
            files.Add(ReferenceFile(temp, "Main.cs", "using PurrNet.Cheetah;\n[assembly: Settings(title = \"References\", tickRate = 60)]\npublic struct Main : IScene { }\n"
                + (made.Count == 0 ? "" : "public static class Made { [On<Events.EarlySpawned>, With<Main>] static void Setup(Events.EarlySpawned e) {" + string.Concat(made) + " } }\n")));
            result = Lower(files, purr, purrc, "Game", null, out _, out _);
            if (result == null)
            {
                problems.Add("the cases aren't C# that compiles (said above)");
                return false;
            }
            foreach (var diagnostic in result.Diagnostics.Where(d => !d.IsHint))
            {
                var place = diagnostic.Location.GetLineSpan();
                if (lines.TryGetValue((Path.GetFileName(place.Path), place.StartLinePosition.Line + 1), out var one))
                    one.Refused ??= diagnostic.Id + ": " + diagnostic.Message;
                else
                    problems.Add($"{diagnostic.Id} outside every case's line ({Path.GetFileName(place.Path)}:{place.StartLinePosition.Line + 1}): {diagnostic.Message}");
            }
            return problems.Count == 0;
        }
        finally
        {
            Directory.Delete(temp, true);
        }
    }

    static string ReferenceFile(string folder, string name, string text)
    {
        string path = Path.Combine(folder, name);
        File.WriteAllText(path, text);
        return path;
    }

    static void ReferenceCompile(List<ReferenceCase> cases, LoweringResult result, List<string> purr, string purrc, List<string> problems)
    {
        var refused = new List<string>();
        var given = PurrArguments(purr);
        if (godotHost)
            given.AddRange(new[] { "--packages", Path.GetFullPath(Path.Combine(Path.GetDirectoryName(purr[0]), ".")) });
        // (That no entity runs the cases is all it warns of)
        if (result.Failed || Compile(purrc, result, null, given, refused, warned: true))
            return;
        foreach (var error in refused)
        {
            var at = Regex.Match(error, @"Of(\w+)\.cs\((\d+)\): (.*)", RegexOptions.Singleline);
            var one = at.Success ? cases.Where(c => c.Of.Script == "Of" + at.Groups[1].Value).ElementAtOrDefault(int.Parse(at.Groups[2].Value) - 5) : null;
            problems.Add(one == null ? "purrc: " + error : $"{one.Of.Name}.{one.Member}: `{one.Code}` lowers to Purr that purrc refuses: {at.Groups[3].Value}");
        }
        if (refused.Count == 0)
            problems.Add("purrc didn't take the Purr the cases lower to");
    }

    // A case that writes `a` and then reads `b` does so in the Purr too: both may name one object
    static void ReferenceOrder(List<ReferenceCase> cases, string purr, List<string> problems)
    {
        var at = new Dictionary<ReferenceClass, int>();
        var bodies = Regex.Matches(purr, @"^system (\w+)\b[^\n]*\n\{\r?\n(.*?)^\}", RegexOptions.Multiline | RegexOptions.Singleline).ToDictionary(m => m.Groups[1].Value, m => m.Groups[2].Value);
        foreach (var one in cases)
        {
            int n = at.TryGetValue(one.Of, out var before) ? before : 0;
            at[one.Of] = n + 1;
            if (!one.Late)
                continue;
            string system = one.Of.Script + "_Case" + n;
            if (!bodies.TryGetValue(system, out var body))
            {
                problems.Add($"{one.Of.Name}.{one.Member}: `{one.Code}` lowers to no system {system}");
                continue;
            }
            // The first place that names each entity: `<this>.a` and `<this>.b`
            int written = Regex.Match(body, @"\b\w+\.a\b").Index, read = Regex.Match(body, @"\b\w+\.b\b").Index;
            if (read < written)
                problems.Add($"{one.Of.Name}.{one.Member}: `{one.Code}` reads `b` before it writes `a`, which may be the same object:\n{body.TrimEnd()}");
        }
    }
}
