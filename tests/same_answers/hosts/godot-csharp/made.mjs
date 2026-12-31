// Where a call can stand in Godot's C# that makes a node of a scene, gives it what it has, and adds it or frees it, for
// effects.mjs. hosts/csharp/adapter.mjs has the two scenes, One and Two, of each program that loads ItOne: in .NET as NODES
// says, and in the match as `prefabs` does.
import { effects } from "../../effects.mjs";

// What a Godot node and its scene are to .NET: the order C# works them out in is .NET's own
export const NODES = `public partial class Part
{
    Part above;
    readonly List<Part> under = new List<Part>();
    public Vector3 Rotation;
    public Vector3 Position { get => transform.localPosition; set => transform.localPosition = value; }
    public void AddChild(Part node, bool forceReadableName = false) { node.above = this; under.Add(node); }
    public void AddSibling(Part node, bool forceReadableName = false) => above.AddChild(node);
    public void QueueFree() { }
    public void Free() { }
    public Part GetParent() => above;
    public T GetParent<T>() where T : Part => (T)above;
    public int GetChildCount() => under.Count;
    public T GetChild<T>(int at) where T : Part => (T)under[at];
}
public class PackedScene
{
    public Func<Part> make;
    public T Instantiate<T>() where T : Part => (T)make();
}
public static class GD
{
    static readonly Dictionary<string, PackedScene> scenes = new Dictionary<string, PackedScene>();
    public static T Load<T>(string path) where T : PackedScene
    {
        if (!scenes.TryGetValue(path, out var its)) scenes[path] = its = new PackedScene();
        return (T)its;
    }
}
`;
export const loads = name => `        GD.Load<PackedScene>("res://${name}One.tscn").make = () => new ${name}Crate();\n        GD.Load<PackedScene>("res://${name}Two.tscn").make = () => new ${name}Crate { Hp = 5, Position = new Vector3(0, 6, 0) };\n`;
export const prefabs = names => `namespace GodotScenes\n{\n${names.map((name, i) => `    prefab Scene_${name}One { Transform; ${name}Crate; GodotScene { scene = ${i * 2} }; }\n`
    + `    prefab Scene_${name}Two { Transform { localPosition = float3(0, 6, 0) }; ${name}Crate { Hp = 5 }; GodotScene { scene = ${i * 2 + 1} }; }\n`).join("")}}\n`;

const source = places => `public class ItCrate
{
    public int Hp = 3;
    public ItCrate Target;
    public List<int> Marks = new List<int>();
    public int Raise(int by) { Hp += by; return Hp; }
    public ItCrate With(int by) { Hp += by; return this; }
}
public class It
{
    static readonly PackedScene One = GD.Load<PackedScene>("res://ItOne.tscn");
    static readonly PackedScene Two = GD.Load<PackedScene>("res://ItTwo.tscn");
    public int trace, n, r, had;
    public ItCrate first, kept;
    public List<ItCrate> units = new List<ItCrate>();
    public Dictionary<int, ItCrate> byId = new Dictionary<int, ItCrate>();
    public PackedScene[] scenes = new PackedScene[2];
    public PackedScene next;
    int Bump(int k) { trace = trace % 10000000 * 10 + k; n++; return k; }
    bool Fire(int k) { Bump(k); return k % 2 == 1; }
    float Half(int k) { Bump(k); return k * 0.5f; }
    Vector3 Place(int k) { Bump(k); return new Vector3(k, k + 1, 0); }
    ItCrate Pick(int k) { Bump(k); return first; }
    ItCrate Found(int k) { Bump(k); return k % 2 == 1 ? first : null; }
    PackedScene Scene(int k) { Bump(k); return k % 2 == 1 ? One : Two; }
    PackedScene Maybe(int k) { Bump(k); return k % 2 == 1 ? One : null; }
    ItCrate Ready(int k) { var unit = Scene(k).Instantiate<ItCrate>(); unit.Hp = Bump(k) + 10; return unit; }
    void Put(ItCrate unit, int by) { unit.Hp += by; AddChild(unit); }
${places.map(({ name, members, lines }) => `${members && members + "\n"}    int Go${name}()\n    {\n${lines.replace(/^(?=.)/gm, "        ")}\n        return r;\n    }`).join("\n")}
    void Reset()
    {
        var made = One.Instantiate<ItCrate>();
        made.Hp = 1;
        AddChild(made);
        first = made;
        had = GetChildCount();
        trace = n = r = 0;
        kept = null;
        units.Clear();
        byId.Clear();
        scenes[0] = One;
        scenes[1] = Two;
        next = One;
        if (had == 0) AddChild((n > 0 ? scenes[0] : next).Instantiate<ItCrate>()); // (what a field's scene has at its root is known by its use)
    }
    int Told(ItCrate unit)
    {
        int marks = unit.Marks.Count;
        foreach (var x in unit.Marks) marks = marks * 11 + x;
        return unit.Hp * 1000 + (int)(unit.Position.X * 2) * 100 + (int)(unit.Position.Y * 2) * 10 + (int)System.Math.Round(unit.Rotation.Y * 20) + (unit.Target != null ? 7 : 0) + marks % 9973 + unit.GetChildCount() * 100000;
    }
    void Tell(string name, int got)
    {
        Say($"{name} {trace} {n} {got} {r} {units.Count} {byId.Count} {(kept == null ? 0 : 1)}");
        int ours = 0, its = 0;
        for (int i = had; i < GetChildCount(); i++) ours += Told(GetChild<ItCrate>(i));
        for (int i = 0; i < first.GetChildCount(); i++) its += Told(first.GetChild<ItCrate>(i));
        Say($"{name} {GetChildCount() - had} {ours} {first.GetChildCount()} {its} {first.Hp}");
    }
    void Run()
    {
${places.map(({ name }) => `        Reset();\n        Tell("${name}", Go${name}());`).join("\n")}
    }
}
`;

const calls = {
    int: ["Bump(@)", "n", "trace", "n++"],
    bool: ["Fire(@)", "n > 1"],
    float: ["Half(@)"],
    vector: ["Place(@)"],
    node: ["Pick(@)", "first"],
    found: ["Found(@)"],
    scene: ["Scene(@)", "One", "next"],
    maybe: ["Maybe(@)"],
    unit: ["#scene.Instantiate<ItCrate>()", "Ready(@)"],
    line: ["Bump(@);", "r = r * 10 + Bump(@);"],
};

const nothing = { found: "Found(@ * 2)", maybe: "Maybe(@ * 2)" };

const shows = {
    int: "var shown = One.Instantiate<ItCrate>();\nshown.Hp = #int;\nAddChild(shown);",
    bool: "var shown = One.Instantiate<ItCrate>();\nAddChild(shown, #bool);",
    vector: "var shown = One.Instantiate<ItCrate>();\nshown.Position = #vector;\nAddChild(shown);",
    node: "#node.AddChild(One.Instantiate<ItCrate>());",
    scene: "AddChild(#scene.Instantiate<ItCrate>());",
    unit: "AddChild(#unit);",
};

const made = "var a = #scene.Instantiate<ItCrate>();\n";
const places = {
    int: ["#int + #int", "System.Math.Max(#int, #int)", "#bool ? #int : #int", "#found?.Hp ?? #int", "#node.Raise(#int)"],
    bool: ["#bool && #bool", "#bool || #bool", "!#bool", "#int > #int", "#found != null", "#maybe == null"],
    vector: ["new Vector3(#float, 0, #float)", "#vector + #vector", "#vector * #float"],
    scene: ["(#bool ? #scene : #scene)", "scenes[#int % 2]", "(#maybe ?? #scene)", "GD.Load<PackedScene>(\"res://ItTwo.tscn\")", "((#int % 2) switch { 0 => #scene, _ => One })"],
    unit: ["Ready(#int)", "(#bool ? #unit : #unit)"],
    line: [
        // Added at once
        "?AddChild(#scene.Instantiate<ItCrate>().With(#int));", "AddChild(#unit);", "AddChild(#unit, #bool);", "#node.AddChild(#unit);", "#node.AddChild(#unit, #bool);", "#node.AddSibling(#unit);", "#node.AddSibling(#unit, #bool);", "#node.AddChild(node: #unit);", "this.AddChild(#unit, forceReadableName: #bool);",
        "#found?.AddChild(#unit);", "#found?.AddChild(#unit, #bool);", "#found?.AddSibling(#unit, #bool);", "#found?.With(#int).AddChild(#unit, #bool);", "Put(#unit, #int);",
        // Kept, and added after it is given what it has
        made + "AddChild(a);", made + "#node.AddChild(a);", made + "#node.AddChild(a, #bool);", made + "#node.AddSibling(a);", made + "#node.AddSibling(a, #bool);", "?" + made + "#found?.AddChild(a);", "?" + made + "#found?.AddChild(a, #bool);",
        made + "a.Hp = #int;\nAddChild(a);", made + "a.Hp += #int;\n#node.AddChild(a, #bool);", made + "a.Hp = #int;\na.Hp *= #int;\na.Hp -= n;\nAddChild(a);", made + "a.Hp++;\na.Hp = a.Hp++ + #int;\nAddChild(a);", made + "r = a.Hp = #int;\nAddChild(a);", made + "a.Hp = r = #int;\n#node.AddChild(a);",
        made + "a.Position = #vector;\nAddChild(a);", made + "a.Position += #vector * #float;\n#node.AddChild(a, #bool);", made + "a.Rotation = new Vector3(0, #float * 0.1f, 0);\nAddChild(a);", made + "a.Position = #vector;\na.Rotation = new Vector3(0, #float * 0.1f, 0);\na.Hp = #int;\n#node.AddChild(a);",
        made + "a.Target = #node;\nAddChild(a);", made + "a.Target = #found;\n#node.AddChild(a);", made + "a.Target = #found ?? #node;\nAddChild(a);", made + "a.Marks = new List<int> { #int, #int };\na.Marks.Add(#int);\nAddChild(a);", made + "a.Marks.Add(#int);\na.Hp = a.Marks[0] + #int;\nAddChild(a);", "?" + made + "(a.Hp, r) = (#int, #int);\nAddChild(a);",
        made + "a.Raise(#int);\nAddChild(a);", made + "r = a.Raise(#int) + #int;\n#node.AddChild(a);", made + "a.With(#int).Hp += #int;\nAddChild(a);", made + "a.With(#int).With(#int);\n#node.AddChild(a);", made + "#node.AddChild(a.With(#int), #bool);", made + "#node.AddChild(a);\n#node.With(#int).Raise(#int);",
        "ItCrate a = #scene.Instantiate<ItCrate>();\na.Hp = #int;\nAddChild(a);", "ItCrate a;\na = #scene.Instantiate<ItCrate>();\na.Hp = #int;\n#node.AddChild(a);", "var from = #scene;\nBump(@);\nvar a = from.Instantiate<ItCrate>();\nAddChild(a);", "ItCrate a = #scene.Instantiate<ItCrate>(), b = #unit;\na.Hp = #int;\nAddChild(b);\nAddChild(a);", "var a = Ready(#int);\na.Hp += #int;\n#node.AddChild(a);", made + "Put(a, #int);",
        "ItCrate a;\nif (#bool) a = #scene.Instantiate<ItCrate>();\nelse a = #unit;\na.Hp += #int;\nAddChild(a);", "?ItCrate a = #bool ? #unit : null;\nif (a != null) AddChild(a, #bool);", "?ItCrate a = #bool ? #unit : null;\na?.Raise(#int);\nif (a != null) #node.AddChild(a);",
        // Given more once it is added
        made + "AddChild(a);\na.Hp = #int;", made + "#node.AddChild(a);\na.Hp += #int;\na.Position = #vector;", made + "AddChild(a);\na.Raise(#int);\nr = a.Hp + #int;", made + "#node.AddChild(a);\na.Rotation = new Vector3(0, #float * 0.1f, 0);", made + "AddChild(a);\nr = a.With(#int).Hp;", made + "a.Hp = #int;\nAddChild(a);\na.Hp += #int;\nr = a.Hp;", made + "AddChild(a);\na.Marks.Add(#int);\na.Marks[0] += #int;", made + "AddChild(a);\na.Target = #found;\na.Target?.Raise(#int);",
        made + "Bump(@);\nAddChild(a);\nr = GetChildCount() - had + #int;", made + "r = a.GetParent() == this ? 1 : 2;\n#node.AddChild(a, #bool);\nr += a.GetParent() == first ? 1 : 2;", made + "AddChild(a);\nr = #node.GetChildCount() * 10 + #int;",
        // Kept where the match keeps things, before and after
        made + "kept = a;\nAddChild(a);", made + "kept = a;\nkept.Hp = #int;\n#node.AddChild(kept, #bool);", made + "AddChild(a);\nkept = a;\nkept.Hp += #int;", made + "units.Add(a);\na.Hp = #int;\nAddChild(a);", made + "byId[#int] = a;\na.Hp = #int;\n#node.AddChild(a);", "units.Add(#unit);\nAddChild(units[#int * 0]);", "kept = #unit;\nkept.Hp = #int;\nAddChild(kept, #bool);", "kept = #unit;\n#node.AddChild(kept);\nkept.Raise(#int);", "kept ??= #unit;\nAddChild(kept);", "?#node.AddChild(kept = #unit, #bool);", "byId[#int] = #unit;\nforeach (var pair in byId) AddChild(pair.Value, #bool);",
        // One under another
        made + "var c = #unit;\nc.Hp = #int;\na.AddChild(c, #bool);\nAddChild(a);", made + "AddChild(a);\nvar c = #unit;\na.AddChild(c, #bool);\nc.Hp = #int;", made + "AddChild(a);\na.AddChild(#unit, #bool);", made + "var c = #unit;\na.Target = c;\nAddChild(a);\n#node.AddChild(c);", made + "var c = #unit;\nAddChild(c);\na.Hp = #int;\nc.Hp = #int;\nAddChild(a);", made + "AddChild(a);\na.AddSibling(#unit, #bool);", made + "var c = #unit;\n(#bool ? a : c).Hp = #int;\nAddChild(a);\nAddChild(c);",
        // Added on one way, and freed or left on another
        made + "if (#bool) AddChild(a);\nelse a.QueueFree();", made + "if (#bool)\n    a.QueueFree();\nelse\n{\n    a.Hp = #int;\n    #node.AddChild(a, #bool);\n}", made + "a.Hp = #int;\nif (#bool)\n{\n    a.QueueFree();\n    return n;\n}\nAddChild(a);", "?" + made + "a.Hp = #int;\nif (#bool)\n{\n    a.Free();\n    return n;\n}\n#node.AddChild(a);", made + "a.Hp = #int;\na.QueueFree();", "?" + made + "a.Raise(#int);\na.Free();", "?#unit.QueueFree();", "?#scene.Instantiate<ItCrate>().Free();",
        made + "if (#bool)\n{\n    a.Hp = #int;\n    AddChild(a);\n}\nelse\n{\n    a.Position = #vector;\n    #node.AddChild(a);\n}", made + "if (#bool) AddChild(a);\nelse if (#bool) #node.AddChild(a, #bool);\nelse #node.AddSibling(a);", made + "if (#bool && #bool) a.Hp += #int;\na.Hp += #int;\nAddChild(a);", made + "a.Hp = #int;\nif (#bool)\n{\n    #line\n    AddChild(a);\n    return n;\n}\n#line\n#node.AddChild(a);",
        made + "switch (#int % 3)\n{\n    case 0:\n        a.QueueFree();\n        return n;\n    case 1:\n        a.Hp = #int;\n        AddChild(a);\n        break;\n    default:\n        #node.AddChild(a, #bool);\n        break;\n}", made + "switch (#int % 2)\n{\n    case 0: a.Hp = #int; break;\n    default: a.Position = #vector; break;\n}\nAddChild(a);", made + "if (#bool)\n{\n    kept = a;\n    AddChild(a);\n}\nelse a.QueueFree();\nr = #int;", made + "AddChild(a);\nr = #bool ? a.Hp : #int;",
        made + "var on = #found;\nif (on != null) on.AddChild(a, #bool);\nelse a.QueueFree();", made + "if (#found is ItCrate on) on.AddChild(a, #bool);\nelse a.Free();", made + "if (#found == null) AddChild(a);\nelse first.AddChild(a, #bool);", made + "if (#bool) return n;\nAddChild(a);", made + "if (#bool)\n{\n    AddChild(a);\n    a.Hp = #int;\n}\nelse\n{\n    #node.AddChild(a, #bool);\n    a.Raise(#int);\n}",
        // In a loop
        "for (int i = 0; i < #int % 3; i++) AddChild(#unit);", "for (int i = 0; i < 2; i++)\n{\n    var a = #scene.Instantiate<ItCrate>();\n    a.Hp = i + #int;\n    #node.AddChild(a, #bool);\n}", "for (int i = 0; i < 3; i++)\n{\n    var a = #scene.Instantiate<ItCrate>();\n    if (i == #int % 3)\n    {\n        a.QueueFree();\n        continue;\n    }\n    a.Hp = #int;\n    AddChild(a);\n}", "?for (int i = 0; i < 3; i++)\n{\n    var a = #scene.Instantiate<ItCrate>();\n    if (#int % 3 == i)\n    {\n        #node.AddChild(a);\n        break;\n    }\n    a.Free();\n}",
        "foreach (var one in scenes)\n{\n    var a = one.Instantiate<ItCrate>();\n    a.Hp += #int;\n    AddChild(a, #bool);\n}", "while (n < 3)\n{\n    n++;\n    #node.AddChild(#unit, #bool);\n}", "do AddChild(#unit);\nwhile (n++ < 3);", made + "for (int i = 0; i < 2; i++) a.Hp += #int;\nAddChild(a);", "for (int i = 0; i < 2; i++) units.Add(#unit);\nforeach (var unit in units)\n{\n    unit.Hp = #int;\n    AddChild(unit);\n}",
        // The scene itself
        "next = #scene;\nAddChild(next.Instantiate<ItCrate>());", "next = #maybe;\nif (next != null) AddChild(next.Instantiate<ItCrate>(), #bool);", "next = #bool ? #scene : null;\nif (next != null) #node.AddChild(next.Instantiate<ItCrate>(), #bool);", "if (#scene == One) r = #int;", "?scenes[#int % 2].Instantiate<ItCrate>().QueueFree();", "if (#maybe is { } its) AddChild(its.Instantiate<ItCrate>());\nelse r = #int;", "next = null;\nnext ??= #scene;\nAddChild(next.Instantiate<ItCrate>());", "scenes[#int % 2] = #scene;\nAddChild(scenes[0].Instantiate<ItCrate>());", "scenes[#int % 2] ??= #scene;\nAddChild(scenes[#int % 2].Instantiate<ItCrate>(), #bool);",
        // As functions hand one about
        ["ItCrate Made~(int by)\n{\n    var unit = #scene.Instantiate<ItCrate>();\n    unit.Hp = by + #int;\n    AddChild(unit);\n    return unit;\n}", "Made~(#int).Hp += #int;"], ["?ItCrate Made~(PackedScene from, int by) => from.Instantiate<ItCrate>().With(by + #int);", "#node.AddChild(Made~(#scene, #int), #bool);"], ["PackedScene From~(int k) => k % 2 == #int % 2 ? null : #scene;", "AddChild((From~(#int) ?? #scene).Instantiate<ItCrate>());"], ["void Put~(ItCrate unit, ItCrate under)\n{\n    if (#bool) under.AddChild(unit, #bool);\n    else unit.QueueFree();\n}", "Put~(#unit, #node);"],
        // As it may not stand
        "?#unit;", "?" + made + "r = #int;",
    ],
};

export default effects({ places, calls, nothing, shows, source, names: ["A", "B"], declares: /^(?:var|ItCrate) / });
