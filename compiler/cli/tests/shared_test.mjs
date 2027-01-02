// What a project's .purr files are told to GDScript, TypeScript and C# as, what none of them can have and in which words,
// and the copies a match is built of: `purr schedule --bindings-gdscript | --bindings-typescript | --bindings-csharp
// --stage`. C++'s are compiler/unreal/tests/run.mjs's.
// node shared_test.mjs <purr> <a scratch folder> [--update]   --update writes the expected files again
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, symlinkSync, writeFileSync, cpSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const [purr, work] = process.argv.slice(2, 4).map(path => resolve(path)), update = process.argv.includes("--update");
const here = fileURLToPath(new URL("./shared/", import.meta.url));
const project = join(work, "project"), staged = join(work, "staged");
const HOSTS = { GDScript: "--bindings-gdscript", TypeScript: "--bindings-typescript", "C#": "--bindings-csharp" };
rmSync(work, { recursive: true, force: true });
mkdirSync(project, { recursive: true });

async function runIn(folder, ...args) {
    const child = spawn(purr, ["schedule", folder, "--bindings", ...args], { stdio: ["ignore", "pipe", "pipe"], timeout: 120000, windowsHide: true });
    let out = "", said = "";
    child.stdout.setEncoding("utf8").on("data", text => out += text);
    child.stderr.setEncoding("utf8").on("data", text => said += text);
    const code = await new Promise((resolve, reject) => child.on("error", reject).on("close", resolve));
    assert.doesNotMatch(said, /Sanitizer|runtime error:/);
    return { code, said: said.replaceAll("\r\n", "\n"), json: code === 0 ? JSON.parse(out) : null };
}
const run = (...args) => runIn(project, ...args);
function put(path, text, folder = project) {
    mkdirSync(dirname(join(folder, path)), { recursive: true });
    writeFileSync(join(folder, path), text);
}
function expect(name, text) {
    if (update) writeFileSync(join(here, name), text);
    assert.equal(text, readFileSync(join(here, name), "utf8").replaceAll("\r\n", "\n"), name);
}

// A library with all that one may hold, in every language, from one run
for (const name of ["Combat.purr", "Rules.purr"]) cpSync(join(here, name), join(project, name));
{
    const { json, said } = await run("--bindings-gdscript", "--bindings-csharp");
    assert.equal(said, "");
    assert.deepEqual(json.files.map(f => f.path), ["Combat.purr.gd", "purr.generated/Combat.Marked.gd", "PurrShared.g.cs"]);
    expect("expected.gd", json.files[0].text);
    expect("expected.node.gd", json.files[1].text);
    expect("expected.cs", json.files[2].text.replaceAll(project.replaceAll("\\", "/") + "/", ""));
    const make = json.declarations.find(d => d.name === "Combat.CreateStats");
    assert.equal(make.called, "create_stats");
    assert.deepEqual(make.params.map(p => [p.name, p.as, !!p.default]), [["health", "int", false], ["speed", "float", true],
        ["at", "Vector3", true], ["stance", "Combat.Stance", true], ["hits", "Array[int]", true]]);
    assert.equal(json.declarations.find(d => d.name === "Combat.HTTP2Code").called, "http_2_code");
    assert.equal(json.declarations.find(d => d.name === "Combat.Say").params[0].as, "PlayerID", "the lowering tells a player from an int");
    const typescript = await run("--bindings-typescript");
    assert.equal(typescript.said, "");
    expect("expected.d.ts", typescript.json.files[0].text);
    assert.equal(typescript.json.declarations.find(d => d.name === "Combat.CreateStats").called, "createStats");
}

// A type's name can be as long as its namespace makes it: every language has the field and the function all the same
rmSync(project, { recursive: true });
const long = "Northwind.Traders.Warehouse.Inventory.Replenishment.Regional.Automation.Scheduling";
put("Long.purr", `namespace ${long};\nstruct ReplenishmentOrderLine { int amount; }\n`
    + "struct Shelf { Map<string, ReplenishmentOrderLine> newest; Map<ReplenishmentKind, ReplenishmentOrderLine> byKind; }\n"
    + "enum ReplenishmentKind { Slow, Fast }\nint Count(Map<ReplenishmentKind, ReplenishmentOrderLine> lines) { return lines.count; }");
for (const [language, flag] of Object.entries(HOSTS)) {
    const { code, said, json } = await run(flag);
    assert.equal(code, 0, `${language}: ${said}`);
    assert.match(json.files[0].text, /(\bbyKind\b|\bby_kind\b)/, `${language} has the field\n${json.files[0].text}`);
    assert.match(json.files[0].text, /\b(Count|count)\b/, `${language} has the function`);
    assert.ok(json.declarations.some(d => (d.fields ?? []).some(f => f.name === "byKind"
        && f.type === `Map<${long}.ReplenishmentKind, ${long}.ReplenishmentOrderLine>`)), `${language}: the type's whole name`);
}

// What each can't have is left out of what it's told, and never stops the build. Why is said in one sentence, where the
// language alone differs: in `without` for the front ends that read it, and in C# at the name itself. null where it can.
// The name is as the language would write it
const all = why => ({ GDScript: why, TypeScript: why, "C#": why });
const scripts = why => ({ GDScript: why, TypeScript: why, "C#": null });
const cases = [
    ["T Same<T>(T it) { return it; }", "Same", all("can't have a generic one"), "share one of the type you need"],
    ["struct Pair<T> { T a; T b; }", "Pair", all("can't have a generic one"), "share one of the type you need"],
    ["struct Stats { int hp; bool Alive() { return hp > 0; } }", "Stats", all("can't have the method 'Alive'"), "share a function that takes the value"],
    ["struct Stats { int[2][2] cells; }", "Stats", all("can't have the field 'cells', an int[2][2]"), "a shared struct or enum"],
    ["int Get(Time t) { return 1; }", "Get", all("can't have the parameter 't', a Time"), "a shared struct or enum"],
    ["Rect Area() { return default; }", "Area", scripts("can't have what it gives, a Rect"), "a shared struct or enum"],
    ["struct Stats { List<List<int>> hits; }", "Stats", scripts("can't have the field 'hits', a List<List<int>>"), "put the inner one in a struct"],
    ["struct Stats { Map<long, int> at; }", "Stats", scripts("can't have the field 'at', a Map<long, int>"), "key it by an int"],
    ["struct Stats { Set<int> at; }", "Stats", { ...scripts("can't have the field 'at', a Set<int>"), TypeScript: null }, "a List or Map of them"],
    ["struct Stats { long hp; }", "Stats", scripts("can't have the field 'hp', a long"), "use bool, int, float"],
    ["void Hurt(mut int hp) { hp -= 1; }", "Hurt", scripts("can't have a function that changes what it's given, as 'hp'"), "give back the changed one"],
    ["async int Later() { await Wait.Ticks(1); return 1; }", "Later", scripts("can't have a function that waits"), "gives its value at once"],
    ["int Half(int a) { return a; } int half(int a) { return a; }", "half", scripts("can't have two of the name 'half'"), "give each its own"],
    ["int Hit(int a) { return a; } int Hit(float a) { return 1; }", "Hit", { ...scripts("can't have two of the name 'hit'"), "C#": null }, "give each its own"],
    ["struct Stats { int signal; int constructor; }", "Stats", { GDScript: "has 'signal' for itself", TypeScript: "has 'constructor' for itself", "C#": null }, "rename it"],
    ["int New() { return 1; }", "New", scripts("has 'new' for itself"), "rename it"],
    ["struct Transform3D { int a; }", "Transform3D", { GDScript: "has 'Transform3D' for itself", TypeScript: null, "C#": null }, "rename it"],
    ["enum Kind { value__ }", "Kind", { GDScript: null, TypeScript: null, "C#": "has 'value__' for itself" }, "rename it"],
    ["int Combat() { return 1; }", "Combat", { GDScript: null, TypeScript: null, "C#": "can't have it beside the namespace Combat" }, "rename one of them"],
    ["struct Stats { int hp = Math.Max(1, 2); }", "Stats", { GDScript: "can't have the default of 'hp'", TypeScript: null, "C#": null }, "write it as a number"],
    ["event Hit { long at; }", "Hit", { GDScript: "can't have the value 'at', a long", TypeScript: "can't have the field 'at', a long", "C#": null }, "use bool, int, float"],
    ["component Player { int hp; } command(long by) Heal(mut Player player, with ownership) { player.hp += 1; }", "Heal", scripts("can't have the value 'by', a long"), "use bool, int, float"],
    ["component Player { int heal; } command(int by) Heal(mut Player player, with ownership) { player.heal += by; }", "Heal",
        { ...scripts("can't have it on Combat.Player beside its field"), "C#": null }, "rename one of them"],
    ["component Player { int hp; } command() Heal(mut Player player, PlayerID sender) { player.hp += 1; } command() heal(mut Player player, PlayerID sender) { player.hp += 2; }", "heal",
        { ...scripts("can't have it on Combat.Player beside the command Combat.Heal"), "C#": null }, "rename one of them"],
    ["component Player { int owner; }", "Player", { GDScript: "has 'owner' for itself", TypeScript: "has 'owner' on every component", "C#": null }, "rename it"],
];
async function refused(at) {
    const [text, whole, why, fix] = cases[at], folder = join(work, "refused", String(at));
    put("rules/Combat.purr", "namespace Combat;\n" + text, folder);
    for (const [language, flag] of Object.entries(HOSTS)) {
        const { code, said, json } = await runIn(folder, flag);
        assert.equal(code, 0, `${language}: ${text}\n${said}`);
        assert.equal(said, "", `${language}: ${text}`);
        const reason = `Combat.${whole}: ${language} ${why[language]}`;
        const told = json.files.filter(f => /\.(gd|ts|cs)$/.test(f.path)).map(f => f.text).join("\n"); // A component of GDScript's has its own
        if (!why[language]) assert.doesNotMatch(told + (json.without ? "left out" : ""), /can't have|for itself|left out/, `${language} has ${text}`);
        else {
            assert.ok(told.includes(language === "C#" ? reason : `${language} ${why[language]}`) && told.toLowerCase().includes(fix.toLowerCase()), `${language} is told why it has no ${text}\n${told}`);
            if (language === "C#") continue;
            const left = json.without;
            assert.equal(new Set(left.map(w => w.name)).size, 1, `one thing is left out, and two of one name both are\n${JSON.stringify(left)}`);
            const { name, says, fix: todo, file, line } = left.at(-1);
            assert.ok(says.startsWith(reason) && todo.toLowerCase().includes(fix.toLowerCase()) && file.endsWith("rules/Combat.purr") && line === 2 && name.startsWith("Combat."),
                `${language}: ${text}\n${JSON.stringify(left)}`);
        }
    }
}
let next = 0;
const wrong = [];
await Promise.all([1, 2, 3, 4].map(async () => { while (next < cases.length) await refused(next++).catch(e => wrong.push(e.message)); }));
assert.ok(!wrong.length, wrong.join("\n\n"));
rmSync(project, { recursive: true });
put("Loose.purr", "int Bare() { return 1; }\nint Other() { return 2; }");
for (const language of ["GDScript", "TypeScript"]) {
    const { code, said, json } = await run(HOSTS[language]);
    assert.equal(code, 0, said);
    assert.deepEqual(json.without.map(w => [w.name, w.says, w.fix, w.line, w.column]), ["Bare", "Other"].map((name, i) => [name.toLowerCase(),
        `${name}: ${language} can't have what is shared outside a namespace`, "Write `namespace Combat;` at the top of the file.", i + 1, 5]));
}
// A type has the rest of its fields, what holds one the language has none of says whose reason it is, and nothing else goes
rmSync(project, { recursive: true });
put("Combat.purr", "namespace Combat;\nstruct Stats { long hp; int armor; }\nstruct Pair { Stats first; Basis second; }\nint Of(Pair pair) { return 1; }\n"
    + "int Wrong(byte b) { return 1; }\nstruct Basis { int turn; }");
{
    const { json } = await run("--bindings-gdscript");
    assert.deepEqual(json.without.map(w => w.name), ["Combat.Stats.hp", "Combat.Pair.second", "Combat.wrong", "Combat.Basis"]);
    assert.match(json.without[1].fix, /Combat\.Basis: GDScript has 'Basis' for itself/, "the reason is the type's own");
    const [stats, pair] = json.declarations.filter(d => d.kind === "struct");
    assert.deepEqual([...stats.fields, ...pair.fields].map(f => !!f.as), [false, true, true, false]);
    assert.match(json.files[0].text, /var armor: int/);
    assert.doesNotMatch(json.files[0].text, /var (hp|second)\b/);
}

// A component is a node's in GDScript: a script of its own for each, in a namespace or in none, and a function takes its node,
// one that changes it too
rmSync(project, { recursive: true });
put("Duel.purr", "namespace Duel;\nstruct Stats { float armor = 2; }\ncomponent Player { int health = 100; Stats stats; long score; string name; Entity target; local int heard; }\n"
    + "bool Alive(Player p) { return p.health > 0; }\nvoid Harden(mut Player p, float by) { p.stats.armor += by; }\nPlayer Fresh() { return Player { health = 5 }; }\n"
    + "bool Take(out Player p) { p = default; return true; }");
put("Spin.purr", "component Spin { float speed = 1; }");
{
    const names = join(work, "nodes.txt");
    writeFileSync(names, "node name\n");
    const { json } = await run("--bindings-gdscript", "--taken", names);
    assert.deepEqual(json.files.map(f => f.path), ["Duel.purr.gd", "purr.generated/Duel.Player.gd", "purr.generated/Spin.gd"]);
    assert.deepEqual(json.declarations.filter(d => d.kind === "component").map(d => [d.name, d.node]), [["Duel.Player", "DuelPlayer"], ["Spin", "Spin"]]);
    const [space, node, loose] = json.files.map(f => f.text);
    assert.match(space, /const Player = preload\("res:\/\/purr\.generated\/Duel\.Player\.gd"\)/);
    assert.match(space, /func alive\(_p: Duel\.Player\) -> bool:/);
    assert.match(space, /func harden\(_p: Duel\.Player, _by: float\) -> void:/, "a node is the same one in every variable, so what changes it can be had");
    assert.match(node, /class_name DuelPlayer\nextends SimulatedComponent/);
    assert.match(node, /@export var health: int = 100/);
    assert.match(node, /@export var target: Node3D|@export var target: Node/);
    assert.match(loose, /class_name Spin\nextends SimulatedComponent\n\n@export var speed: float = 1\.0/);
    assert.deepEqual(json.without.map(w => w.name), ["Duel.Player.score", "Duel.Player.name", "Duel.fresh", "Duel.take"]);
    assert.match(json.without[2].says, /can't have what it gives, a component by itself/);
    assert.match(json.without[3].says, /can't have a function that changes what it's given, as 'p'/, "an `out` one is made, not a node's");
}
// ...and in a C# game a class: a file for each, in a folder for its namespace, with each kind of field for Godot's Inspector or
// this addon's own, and a function beside the one that takes the component's struct. Named as the engine names something
// already, it's told where code uses it
rmSync(project, { recursive: true });
put("Duel.purr", `namespace Duel;
enum Team { Red, Blue }
struct Inner { int small = 6; }
struct Stats { float armor = 2; Inner inner; }
/// Who fights
component Fighter {
    int health = 100; Team team = Team.Blue; Stats stats; Entity target; List<Entity> seen; Map<Team, int> worth; PlayerID captain;
    Color tint = Color(1, 0.5, 0); string said = "hi \\"you\\""; float3 place = float3(1, 2, 3); long big = 5000000000; int name; List<Stats> rounds;
}
component Timer { int left; }
void Hurt(mut Fighter f, int by) { f.health -= by; }
bool Alive(Fighter f) { return f.health > 0; }`);
put("Spin.purr", "component Spin { float speed = 1; }");
{
    const names = join(work, "nodes.txt");
    writeFileSync(names, "node name\nglobal DuelTimer\n");
    const { json, said } = await run("--bindings-csharp-nodes", "--taken", names);
    assert.equal(said, "");
    assert.deepEqual(json.files.map(f => f.path), ["purr.generated/Duel/DuelFighter.cs", "purr.generated/Spin.cs", "PurrShared.g.cs"]);
    expect("expected.node.cs", json.files[0].text.replaceAll(project.replaceAll("\\", "/") + "/", ""));
    assert.match(json.files[1].text, /namespace PurrNet\.Cheetah\.Authoring\n[^]*PurrNode\("Spin"\)\]\n    public partial class Spin : /);
    const shared = json.files[2].text;
    assert.match(shared, /static void Hurt\(ref global::PurrNet\.Cheetah\.Game\.Duel\.Fighter f, int by\)/);
    assert.match(shared, /static void Hurt\(global::PurrNet\.Cheetah\.Game\.Duel\.DuelFighter f, int by\)/);
    assert.match(shared, /static bool Alive\(global::PurrNet\.Cheetah\.Game\.Duel\.DuelFighter f\)/);
    assert.match(shared, /Obsolete\("Duel\.Timer: Godot has 'DuelTimer' for itself\. Rename it\.", true\)\] public class DuelTimer/);
    // Unity's have no nodes: their authoring components are its own (csharp_api.c)
    const unity = (await run("--bindings-csharp")).json;
    assert.deepEqual(unity.files.map(f => f.path), ["PurrShared.g.cs"]);
    assert.doesNotMatch(unity.files[0].text, /DuelFighter/);
}
rmSync(project, { recursive: true });
put("Duel.purr", "namespace Duel; component Player { int health; }");
// Two that would be one node class: neither takes the other's name, and the reason names both
put("Pair.purr", "namespace Duel; component Shot { int a; }");
put("Loose.purr", "component DuelShot { int b; }");
{
    const { json } = await run("--bindings-gdscript");
    assert.equal(json.without.filter(w => /Shot/.test(w.name)).length, 1, JSON.stringify(json.without));
    assert.match(json.without.find(w => /Shot/.test(w.name)).says, /DuelShot/);
}

// What runs on entities only a level makes, reaches a component only one gives them, or hears what only a script sends is
// right as it is: these files are read for what they declare
rmSync(project, { recursive: true });
put("Duel.purr", "namespace Duel; component Spin { int turns; } component Player { Entity<Player> target; int seen; } event Struck { int by; }\n[Tick] system Look(mut Player player, World world) { if (world.Has<Spin>(player.target)) player.seen++; }\nevent(Struck struck) Hear(mut Player player) { player.seen += struck.by; }");
for (const host of ["--bindings-gdscript", "--bindings-typescript", "--bindings-csharp", "--bindings-csharp-nodes"]) assert.equal((await run(host)).said, "", host);

// Libraries can have nothing for the host's code: then there's no file for it, and that's said as well
rmSync(project, { recursive: true });
put("Burn.purr", "namespace Burn; extern void BurnTick(); system Burning() { BurnTick(); }");
for (const host of [[], ["--bindings-gdscript"], ["--bindings-typescript"], ["--bindings-csharp"], ["--bindings-gdscript", "--bindings-csharp-nodes"]]) {
    const { json, said } = await run(...host);
    assert.equal(said, "", host.join(" "));
    assert.ok(Array.isArray(json.files), `${host.join(" ")}: ${JSON.stringify(json)}`);
    assert.ok(!json.files.some(f => f.path.endsWith(".gd")), JSON.stringify(json.files));
}

// A file for each namespace, whose names can't differ by case alone
rmSync(project, { recursive: true });
put("A.purr", "namespace Combat; int One() { return 1; }");
put("B.purr", "namespace combat; int Two() { return 1; }\nint Three() { return 1; }");
{
    const { json } = await run("--bindings-gdscript");
    assert.deepEqual(json.files.map(f => f.path), ["Combat.purr.gd"]);
    assert.match(json.files[0].text, /func one\(/);
    assert.deepEqual(json.without.map(w => w.name), ["combat.two", "combat.three"]);
    assert.ok(json.without[0].says.startsWith("combat.Two: GDScript can't have the namespace combat beside Combat, as their files have one name"), json.without[0].says);
    assert.equal((await run("--bindings-typescript")).json.without, undefined);
}
// The names only the host knows it has, a line each: for a namespace or a type, for a namespace alone, and for what's in one
rmSync(project, { recursive: true });
put("A.purr", "namespace Combat; struct Mob { int hp; int owner; } int Get() { return 1; } int Hit() { return 1; }");
put("B.purr", "namespace Music; int Play() { return 1; }");
put("C.purr", "namespace Mob; int One() { return 1; }");
{
    const names = join(work, "taken.txt");
    writeFileSync(names, "class Mob\nglobal Music\nmember get\nmember owner\n");
    const { json, said } = await run("--bindings-gdscript", "--taken", names);
    assert.equal(said, "");
    assert.deepEqual(json.without.map(w => w.name), ["Combat.Mob", "Combat.get", "Music.play", "Mob.one"]);
    assert.deepEqual(json.files.map(f => f.path), ["Combat.purr.gd"]);
    writeFileSync(names, "member owner\n");
    assert.deepEqual((await run("--bindings-gdscript", "--taken", names)).json.without.map(w => w.name), ["Combat.Mob.owner"]);
    const missing = await run("--bindings-gdscript", "--taken", join(work, "none.txt"));
    assert.ok(missing.code !== 0 && missing.said.includes("none.txt"), missing.said);
}

// The copies: as the project's lie, without what isn't its own, each written when it changes
rmSync(project, { recursive: true });
const stage = (...args) => run("--bindings-typescript", "--stage", staged, "--leave-out", "node_modules", "--leave-out", join(project, "made", "here"), ...args);
const copies = () => existsSync(staged) ? readdirSync(staged, { recursive: true }).map(f => f.replaceAll("\\", "/")).filter(f => /\.purr(graph)?$/.test(f)).sort() : [];
const one = (name, n = 1) => `namespace ${name};\nint One() { return ${n}; }\n`;
put("A.purr", one("A"));
put("sub/deep/B.purr", one("B").replaceAll("\n", "\r\n"));
const graph = { purrgraph: 1, nextId: 20, decls: [{ kind: "function", id: 11, name: "Twice", returnType: "int", params: [{ id: 12, mode: "read", type: "int", name: "x" }],
    body: { entry: 13, nodes: [{ id: 13, k: "return", x: 300, y: 0, value: 14 }, { id: 14, k: "binary", x: 100, y: 80, op: "*", lhs: 15, rhs: 16 },
        { id: 15, k: "name", x: -100, y: 80, name: "x" }, { id: 16, k: "int", x: -100, y: 160, text: "2" }] } }] };
put("C.purrgraph", JSON.stringify(graph));
{
    const { json, said } = await stage();
    assert.equal(said, "");
    assert.deepEqual(json.without.map(w => [w.name, w.fix]), [["twice", 'Give the graph one: "namespace": "Combat".']]);
}
put("C.purrgraph", JSON.stringify({ ...graph, namespace: "Graphs" }));
put("made/D.purr", one("D"));
for (const path of ["node_modules/x/X.purr", "sub/node_modules/X.purr", "made/here/X.purr", ".hidden/X.purr", "old~/X.purr", "package/X.purr", "written/X.purr"]) put(path, "not purr");
put("package/purr.packages", "package Unused\n");
put("written/.purr-generated", "");
{
    const { code, said } = await stage();
    assert.equal(code, 0, said);
}
assert.deepEqual(copies(), ["A.purr", "C.purrgraph", "made/D.purr", "sub/deep/B.purr"]);
for (const path of copies()) assert.equal(readFileSync(join(staged, path), "utf8"), readFileSync(join(project, path), "utf8"), path);
const written = () => copies().map(path => statSync(join(staged, path), { bigint: true }).mtimeNs);
const first = written();
await stage();
assert.deepEqual(written(), first, "nothing changed, and nothing is written");
await new Promise(done => setTimeout(done, 20)); // Past one step of the clock files are timed by, or the new time is the old one
put("A.purr", one("A", 2));
assert.equal((await stage()).code, 0);
assert.deepEqual(written().map((t, i) => t === first[i]), [false, true, true, true]);
put("A.purr", "namespace A; struct {");
assert.notEqual((await stage()).code, 0);
assert.equal(readFileSync(join(staged, "A.purr"), "utf8"), one("A", 2), "what doesn't check isn't put there");
rmSync(join(project, "A.purr"));
rmSync(join(project, "made"), { recursive: true });
assert.equal((await stage()).code, 0);
assert.deepEqual(copies(), ["C.purrgraph", "sub/deep/B.purr"]);
// Never through a link, which would write among someone else's files
rmSync(join(staged, "sub"), { recursive: true });
mkdirSync(join(work, "elsewhere", "deep"), { recursive: true });
symlinkSync(join(work, "elsewhere"), join(staged, "sub"), "junction");
{
    const { code, said } = await stage();
    assert.ok(code !== 0 && said.includes("staged/sub is a link") && said.includes("move it elsewhere"), said);
    assert.deepEqual(readdirSync(join(work, "elsewhere", "deep")), []);
}
console.log("ok: shared libraries in GDScript, TypeScript and C#");
