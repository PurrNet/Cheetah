// Unity's C# API and Godot's, member by member. What each answers plain C# (PlainMembers.cs), and where one has a public
// member the other hasn't: the type is the same to a developer who knows one engine, so what differs is an engine's own
// way, listed in api-differs.txt with its reason, or a gap.
extern alias godotapi;

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using GApi = godotapi::PurrNet.Cheetah;

static class ApiTest
{
    // The classes a call of each generic member is closed with
    sealed class UnityClass : PurrNet.Cheetah.SimulatedIdentity { }
    sealed class GodotClass : GApi.SimulatedIdentity { }
    sealed class GodotClass2D : GApi.SimulatedIdentity2D { }
    sealed class GodotPart : GApi.SimulatedComponent { }
    sealed class GodotBody : GApi.SimulatedRigidBody3D { }
    sealed class GodotBody2D : GApi.SimulatedRigidBody2D { }
    sealed class GodotStatic : GApi.SimulatedStaticBody3D { }
    sealed class GodotStatic2D : GApi.SimulatedStaticBody2D { }
    sealed class GodotMoved : GApi.SimulatedAnimatableBody3D { }
    sealed class GodotMoved2D : GApi.SimulatedAnimatableBody2D { }
    sealed class GodotCharacter : GApi.SimulatedCharacterBody3D { }
    sealed class GodotCharacter2D : GApi.SimulatedCharacterBody2D { }
    sealed class GodotArea : GApi.SimulatedArea3D { }
    sealed class GodotArea2D : GApi.SimulatedArea2D { }
    sealed class GodotCar : GApi.SimulatedVehicleBody3D { }

    static Assembly Unity => typeof(PurrNet.Cheetah.Match).Assembly;
    static Assembly Godot => typeof(GApi.Match).Assembly;

    static readonly Type[] UnityKnown = { typeof(UnityClass) };
    static readonly Type[] GodotKnown = { typeof(GodotClass), typeof(GodotClass2D), typeof(GodotPart), typeof(GodotBody),
        typeof(GodotBody2D), typeof(GodotStatic), typeof(GodotStatic2D), typeof(GodotMoved), typeof(GodotMoved2D), typeof(GodotCharacter), typeof(GodotCharacter2D),
        typeof(GodotArea), typeof(GodotArea2D), typeof(GodotCar) };

    public static List<string> Plain(bool godot)
    {
        PlainMembers.Known = godot ? GodotKnown : UnityKnown;
        var api = godot ? Godot : Unity;
        var problems = PlainMembers.Silent(api).Select(name => $"{name}: plain C# that calls it is told nothing and gets nothing. Make it do there what its name says, or `throw PlainCSharp.Simulated(\"{name}\")`").ToList();
        problems.AddRange(PlainMembers.Missaid(api));
        return problems;
    }

    // ---- The two APIs beside each other ----

    // The names both have for a type of the engine's: a vector is a vector
    static readonly Dictionary<string, string> Same = new Dictionary<string, string>(StringComparer.Ordinal)
    {
        ["float2"] = "Vector2", ["float3"] = "Vector3", ["float4"] = "Vector4", ["int2"] = "Vector2I", ["int3"] = "Vector3I",
        ["Vector2Int"] = "Vector2I", ["Vector3Int"] = "Vector3I", ["quaternion"] = "Quaternion",
        ["SimulatedIdentity"] = "Simulated", ["ISimulatedNode"] = "Simulated", ["GameObject"] = "Node", ["Node3D"] = "Node", ["Node2D"] = "Node",
    };

    static string Word(Type type)
    {
        if (type.IsByRef) return "ref " + Word(type.GetElementType());
        if (type.IsArray) return Word(type.GetElementType()) + "[]";
        if (Nullable.GetUnderlyingType(type) is Type held) return Word(held) + "?";
        string name = type.Name.Split('`')[0];
        if (Same.TryGetValue(name, out var same)) name = same;
        return type.IsGenericType ? name + "<" + string.Join(", ", type.GetGenericArguments().Select(Word)) + ">" : name;
    }

    static string Cased(string name) => name.Length > 0 && char.IsLower(name[0]) ? char.ToUpperInvariant(name[0]) + name.Substring(1) : name;

    static string TypeName(Type type)
    {
        string name = type.Name.Split('`')[0] + (type.IsGenericType ? "<" + type.GetGenericArguments().Length + ">" : "");
        return type.DeclaringType != null ? TypeName(type.DeclaringType) + "." + name : name;
    }

    // A type's public and protected members, each as one line a member of the other engine's reads the same as
    static SortedSet<string> Members(Type type)
    {
        const BindingFlags all = BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.Instance | BindingFlags.Static | BindingFlags.DeclaredOnly;
        bool shown(MethodBase m) => m != null && (m.IsPublic || m.IsFamily || m.IsFamilyOrAssembly);
        bool hidden(MemberInfo m) => m.GetCustomAttributesData().Any(a => a.AttributeType.Name == "EditorBrowsableAttribute") || m.Name.Contains("Purr__") || m.Name.StartsWith("_Purr", StringComparison.Ordinal);
        string given(MethodBase m) => "(" + string.Join(", ", m.GetParameters().Select(p => (p.IsOut ? "out " + Word(p.ParameterType.GetElementType()) : Word(p.ParameterType)) + (p.IsOptional ? " = " + (p.DefaultValue ?? "default") : ""))) + ")";
        var members = new SortedSet<string>(StringComparer.Ordinal);
        foreach (var member in type.GetMembers(all))
        {
            if (hidden(member)) continue;
            switch (member)
            {
                case FieldInfo f when f.IsPublic || f.IsFamily:
                    if (type.IsEnum && !f.IsLiteral) break;
                    members.Add(type.IsEnum ? Cased(f.Name) + " = " + Convert.ToInt64(f.GetRawConstantValue()) : Word(f.FieldType) + " " + Cased(f.Name));
                    break;
                case PropertyInfo p when shown(p.GetMethod) || shown(p.SetMethod):
                    members.Add(Word(p.PropertyType) + " " + Cased(p.Name) + (p.GetIndexParameters().Length > 0 ? "[]" : ""));
                    break;
                case EventInfo e:
                    members.Add("event " + Word(e.EventHandlerType) + " " + Cased(e.Name));
                    break;
                case ConstructorInfo c when shown(c):
                    if (!type.IsAbstract) members.Add("new" + given(c));
                    break;
                case MethodInfo m when shown(m) && (!m.IsSpecialName || m.Name.StartsWith("op_", StringComparison.Ordinal)):
                    members.Add(Word(m.ReturnType) + " " + Cased(m.Name) + (m.IsGenericMethod ? "<" + m.GetGenericArguments().Length + ">" : "") + given(m));
                    break;
            }
        }
        return members;
    }

    static Dictionary<string, Type> Types(Assembly api)
    {
        var types = new Dictionary<string, Type>(StringComparer.Ordinal);
        foreach (var type in api.GetExportedTypes().OrderBy(t => t.FullName, StringComparer.Ordinal))
        {
            if (type.GetCustomAttributesData().Any(a => a.AttributeType.Name == "EditorBrowsableAttribute")) continue;
            types.TryAdd(TypeName(type), type);
        }
        return types;
    }

    /// <summary>Every difference, a line each: `Type: Unity's Member(...)`, `Type: Godot's Member(...)`, `Type: only Unity's`.</summary>
    public static List<string> Differences()
    {
        var unity = Types(Unity);
        var godot = Types(Godot);
        var lines = new List<string>();
        foreach (var name in unity.Keys.Union(godot.Keys).OrderBy(n => n, StringComparer.Ordinal))
        {
            if (!godot.TryGetValue(name, out var g)) { lines.Add($"{name}: only Unity's"); continue; }
            if (!unity.TryGetValue(name, out var u)) { lines.Add($"{name}: only Godot's"); continue; }
            var ofUnity = Members(u);
            var ofGodot = Members(g);
            lines.AddRange(ofUnity.Except(ofGodot).Select(m => $"{name}: Unity's {m}"));
            lines.AddRange(ofGodot.Except(ofUnity).Select(m => $"{name}: Godot's {m}"));
        }
        return lines;
    }

    /// <summary>What differs and `file` gives no reason for, and what `file` says that differs no more.</summary>
    public static List<string> Unsaid(string file)
    {
        var said = File.ReadAllLines(file).Select((text, at) => (Text: text.Trim(), Line: at + 1))
            .Where(l => l.Text.Length > 0 && l.Text[0] != '#').ToList();
        var used = new bool[said.Count];
        var problems = new List<string>();
        foreach (var line in Differences())
        {
            bool any = false;
            for (int i = 0; i < said.Count; i++)
                if (Fits(said[i].Text, line)) used[i] = any = true;
            if (!any) problems.Add($"{line}: the other engine's C# hasn't it. Give it the same there, in its casing, or say why not in {Path.GetFileName(file)}");
        }
        for (int i = 0; i < said.Count; i++)
            if (!used[i]) problems.Add($"{Path.GetFileName(file)}({said[i].Line}): `{said[i].Text}` differs no more. Take the line out");
        return problems;
    }

    // `*` in a line is any text
    static bool Fits(string pattern, string line)
    {
        var parts = pattern.Split('*');
        if (parts.Length == 1) return pattern == line;
        if (!line.StartsWith(parts[0], StringComparison.Ordinal)) return false;
        int at = parts[0].Length;
        for (int i = 1; i < parts.Length - 1; i++)
        {
            int found = line.IndexOf(parts[i], at, StringComparison.Ordinal);
            if (found < 0) return false;
            at = found + parts[i].Length;
        }
        string last = parts[parts.Length - 1];
        return line.Length - at >= last.Length && line.EndsWith(last, StringComparison.Ordinal);
    }

    public static int Print(string what)
    {
        foreach (var line in what == "differ" ? Differences() : Plain(what == "godot")) Console.WriteLine(line);
        return 0;
    }
}
