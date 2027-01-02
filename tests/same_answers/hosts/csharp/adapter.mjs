// C#: each program is a file with a simulated class, `It`, built and run by .NET as a plain class, and lowered by purr-cs
// into one game with the others, which `purr run` plays. hosts/csharp.mjs lowers it as Unity's, godot-csharp.mjs as
// Godot's; both have the cases of cases/csharp.
//
// Options: --purr      an installed purr
//          --purr-cs   a built purr-cs.dll. Without it, compiler/csharp/Cli is built into the work folder, which is quick
//                      where nothing changed
//          --dotnet    the .NET SDK's `dotnet`, where it isn't in the PATH
//
// A written case is all the file has but its `using`s (System, System.Collections.Generic and System.Linq):
//
//   ### SumOfTwo
//   public struct ItPair { public int a, b; }
//   public class It
//   {
//       public ItPair pair;
//       void Run() { pair.a = 2; Say($"{pair.a + pair.b}"); }
//   }
//
// `Run` runs once, and what it says is its answer. Every name a case declares beside its class starts with It, which
// becomes the case's name: a game has one of each name.
//
// A class asked for as another component of the object (`GetComponent<ItBody>()`) is made beside It, on the same object.
// Every class of a case has that and `transform.localPosition`, which is `Position` in Godot's.
// `Match.Spawn(new ItBody()).GetComponent<ItBody>()` is another object's, and a method that `Run` calls can wait:
// `async PurrTask Later() { await Wait.Ticks(1); ... }`. `[Simulate] void Step()` runs on six ticks after `Run`.
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { FIELDS, writer } from "../../generate.mjs";
import { limited, MOST_MEMORY } from "../../limited.mjs";
import { purrcSaid } from "../../purrc_said.mjs";
import effects from "./effects.mjs";
import * as handed from "./handed.mjs";
import * as anything from "./objects.mjs";
import { queries, source as asQueries, smaller as fewerQueries } from "./queries.mjs";
import * as through from "./through.mjs";
import * as loops from "../../loops.mjs";
import * as objects from "../../named.mjs";

const compiler = resolve(dirname(fileURLToPath(import.meta.url)), "../../../../compiler/csharp");
const USINGS = "using System;\nusing System.Collections.Generic;\nusing System.Linq;\n";
// .NET stops a loop over a List whose items changed, and over a Dictionary or a HashSet that got a new one
const LOOPS = { over: ["all", "few", "three", "by", "tags"], sized: "stops", mapSized: "stops", setStops: true, given: "another", ordered: false, dropsGoOn: true, arrays: ["few"], apart: true };
const GAME = 300; // Programs a game has: its kinds of component are 1024 at most (MAX_COMPONENTS)

// C#'s own strengths
const write = writer({
    binary: { "*": 12, "/": 12, "%": 12, "+": 11, "-": 11, "<<": 10, ">>": 10, "<": 9, ">": 9, "<=": 9, ">=": 9,
        "==": 8, "!=": 8, "&": 7, "^": 6, "|": 5, "&&": 4, "||": 3 },
    unary: 14, choice: 2,
    choose: (test, a, b) => `${test} ? ${a} : ${b}`,
    leaf(node, write) {
        switch (node.k) {
        case "int": case "bool": return String(node.value);
        case "float": return node.value + "f";
        case "text": return JSON.stringify(node.value);
        case "field": return (node.hidden ? "this." : "") + node.name;
        case "local": return node.name;
        case "call": return `${node.name}(${node.args.map(a => write(a)).join(", ")})`;
        case "index": return `${node.list}[${write(node.at)}]`;
        case "join": return [write(node.a, 11) + " + " + write(node.b, 12), 11];
        case "textLength": return write(node.a, 100) + ".Length";
        case "wrapped": return `unchecked(${write(node.of)})`;
        }
        throw Error(node.k);
    },
});

const types = { int: "int", float: "float", bool: "bool", text: "string", ints: "List<int>" };
const start = f => (f.type === "ints" ? `new List<int> { ${f.value.join(", ")} }` : f.type === "float" ? f.value + "f" : JSON.stringify(f.value));
const members = `${FIELDS.map(f => `    public ${types[f.type]} ${f.name} = ${start(f)};`).join("\n")}
    int bump(int by) { calls += 1; hp = (hp + by) % 97; return hp; }
    int mix(int a, int b) => a * 10 + b;
    bool ready(int n) { calls += 1; return n > 5; }
`;

const OPERATORS = { "+": (a, b) => a + b, "-": (a, b) => a - b, "*": Math.imul, "&": (a, b) => a & b, "|": (a, b) => a | b, "^": (a, b) => a ^ b,
    "/": (a, b) => a / b, "%": (a, b) => a % b, "<<": (a, b) => a << b, ">>": (a, b) => a >> b };
// The value of numbers alone, and whether C# refuses it for leaving 32 bits (CS0220)
function known(node) {
    if (node.k === "int") return { value: node.value };
    if (node.type !== "int" || (node.k !== "binary" && node.k !== "unary")) return null;
    const a = known(node.a), b = node.b ? known(node.b) : { value: 0 };
    if (!a || !b) return null;
    const exact = node.k === "unary" ? (node.op === "-" ? -a.value : ~a.value) : node.op === "*" ? a.value * b.value : OPERATORS[node.op](a.value, b.value);
    const value = node.op === "*" ? Math.imul(a.value, b.value) : exact | 0;
    return { value, leaves: a.leaves || b.leaves || (["*", "+", "-"].includes(node.op) && exact !== value) };
}

// The tree as C# has to say it: `this.` for the fields a local hides, and `unchecked` around numbers that wrap
function spoken(node, hidden) {
    if (Array.isArray(node)) return node.map(n => spoken(n, hidden));
    if (!node || typeof node !== "object") return node;
    if (known(node)?.leaves) return { k: "wrapped", of: node, type: node.type };
    const made = Object.fromEntries(Object.entries(node).map(([key, part]) => [key, spoken(part, hidden)]));
    return (node.k === "field" || node.k === "set") && hidden.has(node.name) ? { ...made, hidden: true } : made;
}

function source(body) {
    const lines = (list, pad) => list.flatMap(l => {
        switch (l.k) {
        case "local": return [`${pad}${l.changes ? "int" : "var"} ${l.name} = ${write(l.value)};`];
        case "set": return [`${pad}${l.hidden ? "this." : ""}${l.name} ${l.op} ${write(l.value)};`];
        case "put": return [`${pad}${l.list}[${write(l.at)}] = ${write(l.value)};`];
        case "step": return [`${pad}${l.name}++;`];
        case "add": return [`${pad}${l.name} += ${write(l.value)};`];
        case "say":
            // True and true (docs/pages/text.md), and what an interpolation's braces can't hold bare, through a local
            if (l.value.type === "bool") return [`${pad}var ${l.name} = ${write(l.value)};`, `${pad}Say($"${l.name}={(${l.name} ? 1 : 0)}");`];
            if (/[?":]/.test(write(l.value))) return [`${pad}var ${l.name} = ${write(l.value)};`, `${pad}Say($"${l.name}={${l.name}}");`];
            return [`${pad}Say($"${l.name}={${write(l.value)}}");`];
        case "if": return [`${pad}if (${write(l.test)})`, `${pad}{`, ...lines(l.then, pad + "    "), `${pad}}`,
            ...(l.other ? [`${pad}else`, `${pad}{`, ...lines(l.other, pad + "    "), `${pad}}`] : [])];
        case "count": return [`${pad}for (int ${l.name} = 0; ${l.name} < ${l.turns}; ${l.name}++)`, `${pad}{`, ...lines(l.body, pad + "    "), `${pad}}`];
        }
        throw Error(l.k);
    });
    const hidden = new Set(body.filter(l => l.k === "local").map(l => l.name));
    return `public class It\n{\n${members}\n    void Run()\n    {\n${lines(spoken(body, hidden), "        ").join("\n")}\n    }\n}\n`;
}

const named = c => c.source.replace(/\bIt(?=[A-Z_]|\b)/g, c.name);

// The classes of a case that are components of its object, beside its own
const beside = c => [...new Set([...named(c).matchAll(/\bGetComponent<(\w+)>/g)].map(m => m[1]))].filter(name => name !== c.name);
const made = c => [c.name, ...beside(c)].map(name => `new ${name}()`).join(", ");

// A case as a class of the game's, or .NET's plain one. A class that has a base of the case's own has it from there
function file(c, base, run, say) {
    let text = named(c).replace(new RegExp(`(?<!static )\\bclass (${c.name}\\w*)(\\s*:)?`, "g"), (all, name, has) => `partial class ${name}${has ?? base}`);
    if (!/\bvoid Run\(\)/.test(text)) throw Error(`${c.file ?? "generated"} ${c.name}: it has no "void Run()"`);
    if (/\bSay\((?!\$")|\}"\.\w+\(.*;\s*$/.test(text)) throw Error(`${c.file ?? "generated"} ${c.name}: Say takes a $"...", and nothing of it`);
    if (run.startsWith("public void")) text = text.replace("[Simulate] void Step()", "public override void Step()");
    text = text.replace(/\bvoid Run\(\)/, run).replace(/\bSay\(\$"/g, `${say}($"@@${c.name}|`);
    return USINGS + text;
}

// What the classes have of their object in .NET
const PART = `public struct Vector3
{
    public float x, y, z;
    public float X => x;
    public float Y => y;
    public Vector3(float x, float y, float z) { this.x = x; this.y = y; this.z = z; }
    public static Vector3 operator +(Vector3 a, Vector3 b) => new Vector3(a.x + b.x, a.y + b.y, a.z + b.z);
    public static Vector3 operator *(Vector3 a, float b) => new Vector3(a.x * b, a.y * b, a.z * b);
}
public class Transform { public Vector3 localPosition; }
public sealed class LengthAttribute : Attribute { public LengthAttribute(int length) { } }
public struct int2 { public int x, y; public int2(int x, int y) { this.x = x; this.y = y; } }
public struct int3 { public int x, y, z; public int3(int x, int y, int z) { this.x = x; this.y = y; this.z = z; } }
// A grid of the API's, whose cells are what's been set: a struct that names them, as it's there
public struct Grid2<T> where T : struct
{
    Dictionary<(int, int), T> cells;
    public int2 size;
    public Grid2(int width, int height) { cells = new(); size = new int2(width, height); }
    bool Has(int x, int y) => (size.x == 0 || x >= 0 && x < size.x) && (size.y == 0 || y >= 0 && y < size.y);
    public T this[int x, int y]
    {
        get => cells != null && cells.TryGetValue((x, y), out var cell) ? cell : default;
        set { if (Has(x, y)) (cells ??= new())[(x, y)] = value; }
    }
    public T this[int2 at] { get => this[at.x, at.y]; set => this[at.x, at.y] = value; }
    public void Clear() => cells?.Clear();
    public IEnumerator<int2> GetEnumerator() { for (int y = 0; y < size.y; y++) for (int x = 0; x < size.x; x++) yield return new int2(x, y); }
}
public struct Grid3<T> where T : struct
{
    Dictionary<(int, int, int), T> cells;
    public int3 size;
    public Grid3(int width, int height, int depth) { cells = new(); size = new int3(width, height, depth); }
    bool Has(int x, int y, int z) => (size.x == 0 || x >= 0 && x < size.x) && (size.y == 0 || y >= 0 && y < size.y) && (size.z == 0 || z >= 0 && z < size.z);
    public T this[int x, int y, int z]
    {
        get => cells != null && cells.TryGetValue((x, y, z), out var cell) ? cell : default;
        set { if (Has(x, y, z)) (cells ??= new())[(x, y, z)] = value; }
    }
    public void Clear() => cells?.Clear();
}
public partial class Part
{
    Part[] all;
    public Transform transform = new Transform();
    public virtual void Step() { }
    public T GetComponent<T>() where T : Part => (T)Array.Find(all, one => one is T);
    public bool TryGetComponent<T>(out T found) where T : Part => (found = GetComponent<T>()) != null;
    public static T Made<T>(T first, params Part[] others) where T : Part
    {
        var all = new List<Part>(others) { first }.ToArray();
        foreach (var one in all) { one.all = all; one.transform = first.transform; }
        return first;
    }
}
`;
// What the match does for a class: another object spawned, and its ticks, for the methods that wait, which go on once `Run` is done
const MATCH = `global using PurrTask = System.Threading.Tasks.Task;
${USINGS}public static class Match { public static T Spawn<T>(T one) where T : Part => Part.Made(one); }
public static class Wait
{
    static readonly List<(int left, System.Threading.Tasks.TaskCompletionSource<bool> go)> all = new();
    public static System.Threading.Tasks.Task Ticks(int ticks)
    {
        all.Add((ticks, new()));
        return all[^1].go.Task;
    }
    public static bool Turn()
    {
        var had = all.ToArray();
        all.Clear();
        foreach (var (left, go) in had)
            if (left > 1) all.Add((left - 1, go));
            else go.SetResult(true);
        return all.Count > 0;
    }
}
`;
// Godot's spelling of it
const godotSpelled = text => text.replace(/\btransform\.localPosition\b/g, "Position").replace(/\bPosition\.([xyz])\b/g, (all, part) => "Position." + part.toUpperCase());

const PLAIN = `<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net8.0</TargetFramework>
    <RollForward>Major</RollForward>
    <LangVersion>12</LangVersion>
    <Nullable>disable</Nullable>
    <ImplicitUsings>disable</ImplicitUsings>
    <InvariantGlobalization>true</InvariantGlobalization>
    <TreatWarningsAsErrors>false</TreatWarningsAsErrors>
    <WarningLevel>0</WarningLevel>
  </PropertyGroup>
</Project>
`;

// `nodes`: { NODES, loads, prefabs, table } of an engine whose code makes nodes of scenes (hosts/godot-csharp/made.mjs)
export function csharp(options, { engine, print, nodes }) {
    const dotnet = options.dotnet ?? "dotnet";
    const start = (program, args, more = {}) => {
        const ran = spawnSync(program, args, { encoding: "utf8", timeout: 300000, maxBuffer: 1 << 28, windowsHide: true, ...more, env: { ...process.env, PURR_HIDDEN: "1", ...more.env } });
        if (ran.error) throw Error(`${program} doesn't run (${ran.error.message})${program === dotnet ? ": give the .NET SDK's as --dotnet" : ""}`);
        return { status: ran.status, said: (ran.stdout + ran.stderr).replace(/\r/g, "") };
    };
    if (!existsSync(options.purr)) throw Error(`--purr names ${options.purr}, which is no file`);
    let lowerer = options["purr-cs"];
    if (lowerer && !existsSync(lowerer)) throw Error(`--purr-cs names ${lowerer}, which is no file`);
    if (!lowerer) {
        const into = join(options.work, "purr-cs");
        const built = start(dotnet, ["build", join(compiler, "Cli"), "-c", "Release", "--artifacts-path", into, "--nologo", "-v", "q"]);
        lowerer = join(into, "bin/purr-cs/release/purr-cs.dll");
        if (built.status !== 0 || !existsSync(lowerer)) throw Error(`compiler/csharp/Cli doesn't build:\n${built.said.slice(-3000)}`);
    }

    const makes = c => nodes !== undefined && c.source.includes(`"res://ItOne.tscn"`); // ...nodes of the two scenes it has
    const spelled = engine === "godot" ? godotSpelled : text => text;
    const plain = join(options.work, "plain"), game = join(options.work, "game"), src = join(options.work, "src");
    const fresh = folder => {
        rmSync(folder, { recursive: true, force: true });
        mkdirSync(folder, { recursive: true });
    };
    // name -> its lines, of what a run said. Every one that ran says its name alone first: the last is the one a run that
    // ends badly stopped at
    const heard = (said, answers) => {
        for (const [, name, line] of said.matchAll(/^@@(\w+)(?:\|(.*))?$/gm)) {
            if (line === undefined) answers.set(name, []);
            else answers.get(name).push(line);
        }
    };
    const stoppedAt = run => (run.status !== 0 || run.over ? [...run.said.matchAll(/^@@(\w+)$/gm)].pop()?.[1] : undefined);

    // What the programs of a kind have together, a file each
    const common = list => [...new Set(list.map(c => c.by?.common).filter(Boolean))].map((text, i) => [`Common${i}.cs`, USINGS + text]);

    async function host(list) {
        const answers = new Map();
        fresh(join(plain, "src"));
        writeFileSync(join(plain, "Plain.csproj"), PLAIN);
        for (const c of list) writeFileSync(join(plain, "src", c.name + ".cs"), file(c, " : Part", "public void Run()", "Console.WriteLine"));
        for (const [name, text] of common(list)) writeFileSync(join(plain, "src", name), text);
        writeFileSync(join(plain, "src/Part.cs"), USINGS + PART + (nodes?.NODES ?? ""));
        writeFileSync(join(plain, "src/Match.cs"), MATCH);
        for (let left = list; left.length;) {
            writeFileSync(join(plain, "src/Program.cs"), `${USINGS}static class Program\n{\n    static void One(string name, Part part, Action run)\n    {\n        Console.WriteLine("@@" + name);\n`
                + `        try { run(); for (int turn = 0; turn < 6; turn++) { if (turn < 4) Wait.Turn(); part.Step(); } } catch (Exception e) { Console.WriteLine($"@@{name}|throws {e.GetType().Name}"); }\n    }\n    static void Main()\n    {\n`
                + left.filter(makes).map(c => nodes.loads(c.name)).join("")
                + left.map(c => `        { var one = Part.Made(${made(c)}); One("${c.name}", one, one.Run); }\n`).join("") + "    }\n}\n");
            const built = start(dotnet, ["build", plain, "-c", "Release", "--nologo", "-v", "q", "-clp:NoSummary"]);
            if (built.status === 0) {
                const run = await limited(dotnet, [join(plain, "bin/Release/net8.0/Plain.dll")]), at = stoppedAt(run);
                // The match writes -0 as 0 (docs/pages/text.md)
                heard(run.said.replace(/(?<![\w.])-0(?![\w.])/g, "0"), answers);
                if (run.status === 0 && !run.over) return answers;
                if (!at) throw Error(`the plain C# (${plain}) ${run.over ? "went over " + run.over : "ended with " + run.status}:\n${run.said.slice(-3000)}`);
                answers.set(at, run.over ? { over: run.over } : { error: `it ended with ${run.status}: ${run.said.slice(-300)}` });
                left = left.filter(c => c.name !== at);
                continue;
            }
            const before = left.length;
            for (const [, name, message] of built.said.matchAll(/(\w+)\.cs\(\d+,\d+\): error (.*?)(?: \[.*)?$/gm))
                if (left.some(c => c.name === name)) {
                    answers.set(name, { error: message });
                    rmSync(join(plain, "src", name + ".cs"));
                    left = left.filter(c => c.name !== name);
                }
            if (left.length === before) throw Error(`the plain C# (${plain}) doesn't build:\n${built.said.slice(-3000)}`);
        }
        return answers;
    }

    // A case as the game's files: each of its classes is a script's, and has a file of its own
    function files(c) {
        const usings = `using PurrNet.Cheetah;\n${/\btransform\b/.test(c.source) || makes(c) ? (engine === "godot" ? "using Godot;\n" : "using UnityEngine;\n") : ""}${USINGS}`;
        const others = [];
        const text = spelled(file(c, " : SimulatedIdentity", `[On<Events.Spawned>] public void Run()`, print))
            .replace(/(\[On<Events\.Spawned>\] public void Run\(\)\s*)(\{|=>)/, (all, head, body) => (body === "{" ? `${head}{ ${print}("@@${c.name}");` : all))
            .replace(/^public partial class (\w+)[^\n]*(?:\}|\n\{\n[^]*?\n\})\n/gm, (all, name) => (name === c.name ? all : (others.push([name, usings + all]), "")));
        return [[c.name, usings + text.slice(USINGS.length)], ...others];
    }

    const lineOf = (path, line) => readFileSync(join(src, basename(path.replaceAll("\\", "/"))), "utf8").split("\n")[line - 1];
    const of = new Map(); // A file of the last game's -> its case
    function lower(list) {
        fresh(src);
        of.clear();
        for (const c of list)
            for (const [name, text] of files(c)) {
                of.set(name, c.name);
                writeFileSync(join(src, name + ".cs"), text);
            }
        for (const [name, text] of common(list)) writeFileSync(join(src, name), text);
        writeFileSync(join(src, "Starter.cs"), `using PurrNet.Cheetah;\n[assembly: Settings(title = "Same answers", tickRate = 60)]\npublic struct Main : IScene { }\npublic static class Starter\n{\n`
            + `    [On<Events.EarlySpawned>, With<Main>]\n    static void Setup(Events.EarlySpawned spawned)\n    {\n${list.map(c => `        Match.Spawn(${made(c)});\n`).join("")}    }\n}\n`);
        // (What purr built of the last game stays: the engine, which is the same for each)
        mkdirSync(game, { recursive: true });
        for (const name of readdirSync(game)) if (name !== ".purr") rmSync(join(game, name), { recursive: true, force: true });
        const makers = list.filter(makes).map(c => c.name);
        if (makers.length) writeFileSync(join(game, "objects.tprefab"), nodes.prefabs(makers));
        return start(dotnet, [lowerer, src, ...(engine === "godot" ? ["--host", "godot"] : []), ...(options.shared ? ["--say-copies"] : []), "-o", join(game, "game.purr"), "--line-map", join(game, "game.purr.map")], { env: { DOTNET_GCHeapHardLimit: MOST_MEMORY.toString(16) } });
    }

    // Those purr-cs itself stops at: each half, down to one
    function stoppers(list) {
        const { status, said } = lower(list);
        if (status === 0 || /\.cs\(\d+,\d+\): error /.test(said)) return [];
        if (list.length === 1) return [[list[0].name, { crash: said.split("\n").slice(0, 3).join(" ") }]];
        const half = list.length >> 1, found = [...stoppers(list.slice(0, half)), ...stoppers(list.slice(half))];
        if (!found.length) throw Error(`purr-cs stops at these together, and at none alone (${src}):\n${said.slice(-3000)}`);
        return found;
    }

    // Lowered and played together. One that is refused, or the game stops at, is said and left out of another go
    async function match(list) {
        if (list.length > GAME) return new Map([...await match(list.slice(0, GAME)), ...await match(list.slice(GAME))]);
        const answers = new Map();
        let left = list;
        const without = found => {
            for (const [name, said] of found) answers.set(name, said);
            left = left.filter(c => !answers.has(c.name));
        };
        while (left.length) {
            const lowered = lower(left);
            const refused = new Map();
            for (const [line, path, at, code, message] of lowered.said.matchAll(/^(.*?\.cs)\((\d+),\d+\): error (\w+): (.*)$/gm)) {
                const name = of.get(basename(path.replaceAll("\\", "/"), ".cs"));
                if (!left.some(c => c.name === name)) throw Error(line);
                if (!refused.has(name)) refused.set(name, { refused: [] });
                refused.get(name).refused.push({ code, message, at: lineOf(path, at) });
            }
            if (refused.size) {
                without([...refused]);
                continue;
            }
            if (lowered.status !== 0) {
                without(stoppers(left));
                continue;
            }
            const run = await limited(options.purr, ["run", game, "--frames", "8"], { begins: "purr: starting game", env: { ...process.env, PURR_HIDDEN: "1" } });
            // purrc's errors, at the line of the C# the Purr is of, or of the Purr
            const at = readFileSync(join(game, "game.purr.map"), "utf8").split("\n").map(l => l.split("\t")).filter(l => l.length > 2)
                .map(l => [Number(l[0]), of.get(basename(l[1], ".cs"))]);
            const leaks = new Map();
            for (const [, path, line, message] of purrcSaid(run.said).matchAll(/^(.*?\.(?:cs|purr))[:(](\d+)[:,]\d+\)?: error: (.*)$/gm)) {
                const name = path.endsWith(".cs") ? of.get(basename(path.replaceAll("\\", "/"), ".cs")) : at.filter(([l]) => l <= Number(line)).pop()?.[1];
                if (!left.some(c => c.name === name)) continue;
                if (!leaks.has(name)) leaks.set(name, { leak: message, leaks: [] });
                leaks.get(name).leaks.push({ message, at: path.endsWith(".cs") ? lineOf(path, line) : undefined });
            }
            if (leaks.size) {
                without([...leaks]);
                continue;
            }
            const said = new Map(), stopped = stoppedAt(run);
            heard(run.said, said);
            if (stopped) {
                without([[stopped, run.over ? { over: run.over } : { crash: `the game ended with ${run.status}: ${run.said.slice(-300)}` }]]);
                continue;
            }
            if (run.status !== 0 || run.over || !said.size) throw Error(`the game (${game}) ${run.over ? "went over " + run.over : "ended with " + run.status}:\n${run.said.slice(-3000)}`);
            for (const [name, lines] of said) answers.set(name, lines);
            return answers;
        }
        return answers;
    }

    return { traits: { wraps: true, ordered: true, shifts: true, hides: true }, source, host, match, cases: "csharp", lacks: engine === "godot" ? /\bGrid[23]</ : undefined,
        also: [...(options.shared ? [{ made: anything.objects, source: anything.source, smaller: anything.smaller, common: anything.common, refusable: 0.5 }] : []), { made: handed.handed, source: handed.source, smaller: handed.smaller }, { made: queries, source: asQueries, smaller: fewerQueries },
            { made: through.through, source: through.source, smaller: () => [], refusable: 0.8 },
            { made: (seed, count) => objects.named(seed, count, { loops: "fixed" }), source: objects.csharp, smaller: body => objects.smaller(body, "fixed"), refusable: 0.8 },
            { made: (seed, count) => loops.loops(seed, count, LOOPS), source: loops.csharp, smaller: body => loops.smaller(body, LOOPS) }, ...(nodes ? [nodes.table] : [])], effects };
}
