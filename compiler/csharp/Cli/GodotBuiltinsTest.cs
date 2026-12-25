// Purr's built-ins as Godot's API has them (PurrNet.Cheetah.Math, World, Random, Wait), member by member: each is written
// once in a game made for it, in Godot's types, which is lowered and compiled by purrc. The API's file is written from
// the compiler's tables (`purrc --csharp-api-godot`), so a member added there that the lowering has no Purr for, or
// writes as Purr that purrc doesn't take, fails here and not in somebody's game.
extern alias godotapi;

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using GApi = godotapi::PurrNet.Cheetah;

static class GodotBuiltinsTest
{
    // A value of each type the members take, and where one they give goes
    static readonly Dictionary<string, string> Held = new Dictionary<string, string>(StringComparer.Ordinal)
    {
        ["Single"] = "f", ["Double"] = "d", ["Int32"] = "i", ["Int64"] = "l", ["Boolean"] = "b", ["Vector2"] = "v2", ["Vector3"] = "v3", ["Vector4"] = "v4",
        ["Vector2I"] = "i2", ["Vector3I"] = "i3", ["Quaternion"] = "q", ["Color"] = "c", ["Basis"] = "m", ["Entity"] = "e",
    };

    // Each with what reads it at the end, a value nothing reads being a warning
    static readonly (string name, string made, string read)[] Locals =
    {
        ("f", "float f = s.Number;", "f"), ("d", "double d = s.Number;", "(float)d"), ("i", "int i = s.Whole;", "i"), ("l", "long l = s.Whole;", "l"),
        ("b", "bool b = s.Whole > 0;", "(b ? 1 : 0)"), ("v2", "var v2 = new Vector2(1, 2);", "v2.X"), ("v3", "var v3 = new Vector3(1, 2, 3);", "v3.X"),
        ("v4", "var v4 = new Vector4(1, 2, 3, 4);", "v4.X"), ("i2", "var i2 = new Vector2I(1, 2);", "i2.X"), ("i3", "var i3 = new Vector3I(1, 2, 3);", "i3.X"),
        ("q", "var q = Quaternion.Identity;", "q.X"), ("c", "var c = new Color(1, 0, 0);", "c.R"), ("m", "var m = Basis.Identity;", "m.X.X"), ("e", "var e = s.One;", null),
    };

    static string Call(string on, MethodInfo method, int at, List<string> problems)
    {
        var given = new List<string>();
        foreach (var p in method.GetParameters())
        {
            if (p.IsOut) { given.Add("out var given" + at); continue; }
            string type = p.ParameterType.Name;
            if (p.ParameterType.IsGenericParameter) given.Add("new Part { Amount = i }");
            else if (type.StartsWith("EditBlock", StringComparison.Ordinal)) given.Add("(ref Part part) => { part.Amount += 1; }");
            else if (Held.TryGetValue(type, out var held)) given.Add(held);
            else { problems.Add($"{on}.{method.Name}: the test has no {type} to give it"); return null; }
        }
        string call = on + "." + method.Name + (method.IsGenericMethod ? "<Part>" : "") + "(" + string.Join(", ", given) + ")";
        if (method.ReturnType == typeof(void)) return call + ";";
        if (method.ReturnType.IsGenericParameter) return $"i += {call}.Amount;";
        if (method.ReturnType.Name == "PurrTask") return "await " + call + ";";
        if (Held.TryGetValue(method.ReturnType.Name, out var to)) return $"{to} = {call};";
        problems.Add($"{on}.{method.Name}: the test has nowhere to put the {method.ReturnType.Name} it gives");
        return null;
    }

    static string Game(List<string> problems)
    {
        const BindingFlags all = BindingFlags.Public | BindingFlags.Static | BindingFlags.Instance | BindingFlags.DeclaredOnly;
        var body = new StringBuilder();
        int at = 0, system = 0;
        void Systems(string on, Type type)
        {
            // Purr runs a component's writes at once only in a system that has the world to itself, so these are short
            var calls = type.GetMethods(all).Where(m => !m.IsSpecialName && m.DeclaringType != typeof(object) && !m.IsVirtual).OrderBy(m => m.ToString(), StringComparer.Ordinal)
                .Select(m => Call(on, m, at++, problems)).Where(c => c != null)
                .Concat(type.GetProperties(all).Where(p => Held.ContainsKey(p.PropertyType.Name)).Select(p => $"{Held[p.PropertyType.Name]} = {on}.{p.Name};")).ToList();
            for (int from = 0; from < calls.Count; from += 40)
            {
                string some = string.Join("\n        ", calls.Skip(from).Take(40));
                var used = Locals.Where(l => System.Text.RegularExpressions.Regex.IsMatch(some, $@"\b{l.name}\b")).ToList();
                string locals = string.Join("\n        ", used.Select(l => l.made));
                some += "\n        s.Number = " + string.Join(" + ", used.Where(l => l.read != null).Select(l => l.read)) + ";";
                body.Append($"\n    [Simulate]\n    static void Step{system++}({(on == "world" ? "ref World world, " : "")}ref Held s)\n    {{\n        {locals}\n        {some}\n    }}\n");
            }
        }
        Systems("Math", typeof(GApi.Math));
        Systems("Random", typeof(GApi.Random));
        Systems("world", typeof(GApi.World));
        var waits = typeof(GApi.Wait).GetMethods(all).Where(m => m.Name != "Frames").Select(m => Call("Wait", m, at++, problems)).Where(c => c != null);
        return "using Godot;\nusing PurrNet.Cheetah;\n\n[assembly: Settings(startScene = typeof(Main))]\npublic struct Main : IScene { }\npublic struct Part : IComponent { public int Amount; }\n"
            + "public struct Held : ISingleton { public float Number; public int Whole; public Entity One; }\n\npublic static class Everything\n{\n"
            + "    [Simulate]\n    static void Begin(ref Held s)\n    {\n        if (s.Whole == 0) Match.Spawn(new Part { Amount = 1 });\n        s.Whole = 1;\n    }\n"
            + body + "\n    [On<Events.Spawned>]\n    static async PurrTask Waits(Events.Spawned spawned, Part part)\n    {\n        int i = 1; float f = 1;\n        " + string.Join("\n        ", waits) + "\n        await Wait.Ticks(i + (int)f);\n    }\n}\n";
    }

    /// <summary>What is wrong, a line each. `run` lowers a folder as `purr-cs --host godot` does and gives what it said, or null.</summary>
    public static List<string> Problems(Func<string, string> run)
    {
        var problems = new List<string>();
        string game = Game(problems);
        string folder = Path.Combine(Path.GetTempPath(), "purr-cs-godot-builtins-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        try
        {
            File.WriteAllText(Path.Combine(folder, "Everything.cs"), game);
            string said = run(folder);
            if (said != null)
            {
                problems.Add("the game that calls each member once:\n" + said.TrimEnd());
                var lines = game.Split('\n');
                foreach (System.Text.RegularExpressions.Match at in System.Text.RegularExpressions.Regex.Matches(said, @"Everything\.cs[(:](\d+)"))
                    problems.Add("line " + at.Groups[1].Value + ": " + lines[int.Parse(at.Groups[1].Value) - 1].Trim());
            }
        }
        finally { Directory.Delete(folder, true); }
        return problems;
    }
}
