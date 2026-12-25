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
    assert.deepEqual(json.files.map(f => f.path), ["Combat.purr.gd", "PurrShared.g.cs"]);
    expect("expected.gd", json.files[0].text);
    expect("expected.cs", json.files[1].text.replaceAll(project.replaceAll("\\", "/") + "/", ""));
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

// What each can't have, and in one sentence: the language alone differs. null where it can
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
];
async function refused(at) {
    const [text, whole, why, fix] = cases[at], folder = join(work, "refused", String(at));
    put("rules/Combat.purr", "namespace Combat;\n" + text, folder);
    for (const [language, flag] of Object.entries(HOSTS)) {
        const { code, said } = await runIn(folder, flag);
        if (!why[language]) assert.equal(code, 0, `${language} has ${text}\n${said}`);
        else {
            assert.notEqual(code, 0, `${language} has no ${text}`);
            assert.ok(said.includes("rules/Combat.purr:2:") && said.includes(`error: Combat.${whole}: ${language} ${why[language]}`) && said.includes(fix), `${language}: ${text}\n${said}`);
            assert.equal(said.match(/error:/g).length, 1, `one thing is said once\n${said}`);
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
    const { code, said } = await run(HOSTS[language]);
    assert.notEqual(code, 0);
    assert.ok(said.includes(`Loose.purr:1:5: error: Bare: ${language} can't have what is shared outside a namespace`) && said.includes("write `namespace Combat;`"), said);
    assert.equal(said.match(/error:/g).length, 1, said);
}
// All that is wrong at once, and what only holds another isn't
rmSync(project, { recursive: true });
put("Combat.purr", "namespace Combat;\nstruct Stats { long hp; }\nstruct Pair { Stats first; }\nint Of(Pair pair) { return 1; }\nint Wrong(byte b) { return 1; }");
{
    const { said } = await run("--bindings-gdscript");
    assert.deepEqual(said.match(/error: Combat\.\w+/g), ["error: Combat.Stats", "error: Combat.Wrong"], said);
}

// A file for each namespace, whose names can't differ by case alone
rmSync(project, { recursive: true });
put("A.purr", "namespace Combat; int One() { return 1; }");
put("B.purr", "namespace combat; int Two() { return 1; }\nint Three() { return 1; }");
{
    const { said } = await run("--bindings-gdscript");
    assert.ok(said.includes("B.purr:1:23: error: combat.Two: GDScript can't have the namespace combat beside Combat, as their files have one name"), said);
    assert.equal(said.match(/error:/g).length, 1, said);
    assert.equal((await run("--bindings-typescript")).code, 0);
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
    const { code, said } = await stage();
    assert.ok(code !== 0 && said.includes("TypeScript can't have what is shared outside a namespace") && said.includes('give the graph one: "namespace": "Combat"'), said);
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
