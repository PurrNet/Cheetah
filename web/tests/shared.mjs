// Same checked library as the Unity and Godot tests, through both Vite and the dedicated server.
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, unlinkSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build, createServer } from "vite";
import { until as eventually } from "../../tools/test_program.mjs";
import { createPluginService } from "./ts_service.mjs";
import { prepareShared } from "../packages/vite/dist/shared.js";
import purr, { buildDedicatedServer } from "../packages/vite/dist/index.js";

const cli = resolve(process.argv[process.argv.indexOf("--purr") + 1]);
const tests = fileURLToPath(new URL(".", import.meta.url));
mkdirSync(join(tests, ".out"), { recursive: true });
const scratch = mkdtempSync(join(tests, ".out/shared-"));
const root = join(scratch, "game");
mkdirSync(root);

const until = (what, ready) => eventually(what, ready, { seconds: 30, every: 10 });

try {
    const file = join(root, "rules/Combat.purr");
    mkdirSync(join(root, "rules"));
    mkdirSync(join(root, "src"));
    copyFileSync(join(tests, "../../compiler/csharp/tests/shared-library/Combat.purr"), file);
    copyFileSync(join(tests, "lower/arena/tsconfig.json"), join(root, "tsconfig.json"));
    const fighter = join(root, "src/fighter.ts");
    writeFileSync(join(root, "index.html"), '<script type="module" src="/src/fighter.ts"></script>');
    writeFileSync(fighter, `import { Events, on, Simulated, simulate } from "@purrnet/cheetah";
export class Fighter extends Simulated {
    stats: Combat.Stats = new Combat.Stats();
    kind: Combat.Kind = Combat.Kind.Normal;

    @on(Events.Started) static start() { Fighter.spawn(); }
    @simulate tick() {
        this.stats = Combat.createStats(100);
        this.stats.health -= Combat.calculateDamage(10, this.stats.armor);
        this.kind = Combat.Kind.Heavy;
    }
}`);
    const server = () => buildDedicatedServer({ root, title: "Shared", purr: cli, dryRun: true });
    const first = await server();
    const text = readFileSync(first.purrFile, "utf8");
    assert.match(text, /Combat\.Stats stats;/);
    assert.match(text, /stats\.health -= Combat\.CalculateDamage\(10, purrSelf\.stats\.armor\)/);
    assert.match(text, /Combat\.CreateStats\(100\)/);
    assert.match(text, /Combat\.Kind\.Heavy/);
    await build({ root, configFile: false, logLevel: "warn", plugins: [purr({ title: "Shared", purr: cli, mode: "debug" })],
        build: { outDir: "dist/page" } });
    assert.equal(readFileSync(join(root, "node_modules/.purr/game/game.purr"), "utf8"), text);
    const plain = join(root, "src/plain.ts");
    writeFileSync(plain, "export const damage = Combat.calculateDamage(10, 5);");
    await assert.rejects(server, /PTS0007/);
    unlinkSync(plain);
    const original = readFileSync(file, "utf8");
    const api = join(root, "src/purr.generated.d.ts");
    const declarations = () => readFileSync(api, "utf8");
    const prepare = () => prepareShared(root, join(root, "node_modules/.purr/game"), join(root, "src/game"), async () => cli);
    const valid = declarations();
    const stamp = statSync(api, { bigint: true }).mtimeNs;
    await prepare();
    assert.equal(statSync(api, { bigint: true }).mtimeNs, stamp, "unchanged declarations keep their timestamp");
    // A TypeScript server that reads them as they change: Windows replaces no file that's open, so it's waited for
    writeFileSync(file, original.replace("int CalculateDamage(", "int Halved(int a) { return a / 2; }\nint CalculateDamage("));
    const reader = spawn(process.execPath, ["-e", `const file = require("fs").openSync(${JSON.stringify(api)}, "r");
        console.log("open"); setTimeout(() => require("fs").closeSync(file), 1500);`], { stdio: ["ignore", "pipe", "inherit"], windowsHide: true });
    const done = new Promise(over => reader.on("exit", over));
    await new Promise(open => reader.stdout.once("data", open));
    await prepare();
    assert.match(declarations(), /halved\(/);
    await done;
    writeFileSync(file, original);
    await prepare();
    assert.equal(declarations(), valid);
    writeFileSync(api, "declare const MyApp: number;");
    await assert.rejects(prepare, /move .*purr.generated.d.ts/);
    assert.equal(declarations(), "declare const MyApp: number;");
    unlinkSync(api);
    await prepare();
    assert.equal(declarations(), valid);
    const custom = join(root, "native-output");
    await buildDedicatedServer({ root, outDir: custom, title: "Shared", purr: cli, dryRun: true });
    await prepare();
    assert.equal(declarations(), valid, "Vite ignores generated .purr files in custom server outputs");
    writeFileSync(file, original + "\nstruct Incomplete {");
    await assert.rejects(prepare, error => {
        assert.match(error.message, /rules\/Combat\.purr:\d+:\d+:/);
        assert.doesNotMatch(error.message, /node_modules/);
        return true;
    });
    assert.equal(declarations(), valid, "failed edits leave the last known declarations intact");
    // What TypeScript can't have is left out, and the rest works. The line that uses one is told why, once and in no other words
    const fighterText = readFileSync(fighter, "utf8");
    const lacking = original + `
void Mutate(mut Stats s) { s.health += 1; }
struct Bad { long score; int kept; }
int New() { return 1; }
int Half(int a) { return a; }
int half(int a) { return a; }
T Identity<T>(T a) { return a; }
struct Pair<T> { T a; T b; }
struct Thing { int hp; bool Alive() { return hp > 0; } }
`;
    writeFileSync(file, lacking);
    writeFileSync(join(root, "rules/Bare.purr"), "int Bare() { return 1; }");
    await server();
    assert.match(declarations(), /kept/, "a type has the rest of its fields");
    const uses = [
        ["Combat.mutate(this.stats);", "Combat.Mutate: TypeScript can't have a function that changes what it's given, as 's'"],
        ["this.stats.health = this.bad.score;", "Combat.Bad: TypeScript can't have the field 'score', a long"],
        ["this.stats.health = Combat.half(4);", "TypeScript can't have two of the name 'half'"],
        ["this.stats.health = Combat.identity(4);", "Combat.Identity: TypeScript can't have a generic one"],
        ["const pair = new Combat.Pair();", "Combat.Pair: TypeScript can't have a generic one"],
        ["let pair: Combat.Pair;", "Combat.Pair: TypeScript can't have a generic one"],
        ["if (this.thing.alive()) this.stats.health = 1;", "Combat.Thing: TypeScript can't have the method 'Alive'"],
        ["this.stats.health = bare();", "Bare: TypeScript can't have what is shared outside a namespace"],
    ];
    const using = line => writeFileSync(fighter, fighterText.replace("kind: Combat", "bad: Combat.Bad = new Combat.Bad();\n    thing: Combat.Thing = new Combat.Thing();\n    kind: Combat")
        .replace("@simulate tick() {", "@simulate tick() {\n" + line));
    using("this.stats.health = this.bad.kept;");
    await server();
    for (const [line, expected] of uses) {
        using(line);
        await assert.rejects(server, error => {
            assert.ok(error.message.includes(expected) && /\(rules\/(Combat|Bare)\.purr:\d+\)/.test(error.message), line + "\n" + error.message);
            assert.equal(error.message.match(/PT[SC]\d+/g)?.join(), "PTS0099", line + "\n" + error.message);
            return true;
        });
    }
    unlinkSync(join(root, "rules/Bare.purr"));
    // A component is the .purr files' own to work on: a static method that asks for one is told what to write there
    writeFileSync(file, original + "component Player { int health = 5; }\nevent Hit { int damage; }\n");
    for (const [method, expected] of [
        ["@simulate static regen(player: Combat.Player) { player.health += 1; }", "Write this in the .purr file: system Regen(mut Combat.Player player) { ... }"],
        ["@on(Combat.Hit) static hurt(hit: Combat.Hit, player: Combat.Player) { }", "Write this in the .purr file: event(Combat.Hit e) Hurt(mut Combat.Player player) { ... }"],
        ["@view static show(player: Combat.Player) { }", "which the page reads with sim.entities(Combat.Player)."],
    ]) {
        writeFileSync(fighter, fighterText.replace("Simulated, simulate", "Simulated, simulate, view").replace("@simulate tick() {", method + "\n@simulate tick() {"));
        await assert.rejects(server, error => {
            assert.ok(error.message.includes(expected), method + "\n" + error.message);
            assert.equal(error.message.match(/PT[SC]\d+/g)?.join(), "PTS0004", method + "\n" + error.message);
            return true;
        });
    }
    // The server of a game that's all .purr
    writeFileSync(fighter, "export {};");
    await server();
    writeFileSync(fighter, fighterText);
    // All that a library may hold: a namespace in its own, a parameter left out, lists, Maps and Sets, a player, and the
    // values a page has as plain objects
    writeFileSync(file, original + `
struct Mark { Color tint = Color(1, 0.5, 0); int2 at; float4 weights; List<int> hits; Set<Kind> seen; Combat.Rules.Deep deep; }
Mark Place(Mark last, int2 by, int step = 2) { return last; }
Color Mixed(Color a, float by = 0.5) { return a; }
bool Owns(PlayerID who, Map<Kind, float> worth) { return true; }
namespace Rules { enum Zone { Near = 1, Far } struct Deep { Zone zone; } int Dig(Deep at) { return 1; } }
`);
    const plainFighter = readFileSync(fighter, "utf8");
    const marked = (...lines) => writeFileSync(fighter, `import { Events, noPlayer, on, Simulated, simulate, type f32, type i32, type PlayerID } from "@purrnet/cheetah";
export class Fighter extends Simulated {
    who: PlayerID = noPlayer;
    worth: Map<Combat.Kind, f32> = new Map();
    mark: Combat.Mark = new Combat.Mark();
    zone: Combat.Rules.Zone = Combat.Rules.Zone.Far;
    counts: Map<Combat.Kind, i32> = new Map();
    score: i32 = 0;

    @on(Events.Started) static start() { Fighter.spawn(); }
    @simulate tick() {
        ${lines.join("\n        ")}
    }
}`);
    marked("this.mark = Combat.place(this.mark, { x: 1, y: this.score });", "this.mark = Combat.place(this.mark, this.mark.at, 3);",
        "this.mark.tint = Combat.mixed({ r: 1, g: 0.5, b: this.mark.tint.b, a: 1 });", "this.mark.tint.a = this.mark.weights.w;",
        "this.mark.weights = { w: 4, z: 3, y: 2, x: 1 };", "this.mark.hits.push(this.mark.at.x);",
        "this.mark.seen.add(Combat.Kind.Heavy);", "this.counts.set(Combat.Kind.Heavy, this.mark.hits.length);",
        "this.score = Combat.Rules.dig(this.mark.deep);", "if (this.mark.deep.zone === Combat.Rules.Zone.Near) this.zone = this.mark.deep.zone;",
        "if (Combat.owns(this.who, this.worth)) this.score++;");
    const whole = (await server()).purrFile, wide = readFileSync(whole, "utf8");
    execFileSync(cli, ["schedule", dirname(whole)], { stdio: ["ignore", "ignore", "inherit"] }); // Which is a game to purr too
    for (const line of ["Combat.Place(purrSelf.mark, int2(1, purrSelf.score))", "Combat.Place(purrSelf.mark, purrSelf.mark.at, 3)",
        "purrSelf.mark.tint = Combat.Mixed(Color(1.0, 0.5, purrSelf.mark.tint.b, 1.0));", "purrSelf.mark.tint.a = purrSelf.mark.weights.w;",
        "purrSelf.mark.weights = float4(1.0, 2.0, 3.0, 4.0);", "purrSelf.mark.hits.Add(purrSelf.mark.at.x);", "Map<Combat.Kind, int> counts;",
        "purrSelf.score = Combat.Rules.Dig(purrSelf.mark.deep);", "purrSelf.mark.deep.zone == Combat.Rules.Zone.Near", "Combat.Owns(purrSelf.who, purrSelf.worth)"])
        assert.ok(wide.includes(line), line + " in\n" + wide);
    marked("this.mark = Combat.place(this.mark, { x: 1 } as { x: i32; y: i32 });");
    await assert.rejects(server, /Add y: \{ x: \.\.\., y: \.\.\. \}/);
    // Purr works its values out in the type's order, so two that run code can't be in another
    marked("this.mark.tint = Combat.mixed({ b: Math.random(), r: Math.random(), g: 1, a: 1 });");
    await assert.rejects(server, /const it = Math\.random\(\);/);
    marked("this.mark.tint = Combat.mixed({ r: Math.random(), g: 1, b: Math.random(), a: 1 });");
    await server();
    writeFileSync(fighter, plainFighter);
    writeFileSync(file, original);
    writeFileSync(plain, "declare global { const Combat: number; } export {}");
    await assert.rejects(server, /Combat conflicts with a global/);
    writeFileSync(plain, "export const Combat = { calculateDamage() { return 7; } }; Combat.calculateDamage();");
    await server();
    unlinkSync(plain);
    // Migrate to a package outside this project, with no loose files. A nested package must not
    // be compiled twice as a project library and as a package.
    const pkg = join(scratch, "combat");
    const manifest = join(root, "purr.packages");
    const source = join(pkg, "Combat.purr");
    const packaged = original.replace("Normal, Heavy", "Normal, Heavy = 5");
    mkdirSync(pkg);
    writeFileSync(join(pkg, "purr.packages"), "package Combat\n");
    writeFileSync(manifest, "../combat\n");
    writeFileSync(source, packaged);
    unlinkSync(file);
    const count = 256;
    for (let i = 0; i < count; ++i)
        writeFileSync(join(pkg, "part" + i + ".purr"), "namespace Combat; int Extra" + i + "() { return " + i + "; }");
    const built = await buildDedicatedServer({ root, title: "Shared", purr: cli });
    assert.ok(existsSync(built.executable));
    assert.match(declarations(), /Heavy = 5/);
    assert.ok(declarations().includes("extra255("));
    assert.equal(readFileSync(first.purrFile, "utf8"), text);
    assert.ok(!existsSync(join(first.outDir, "source/shared/rules/Combat.purr")));
    const folder = join(root, "nested");
    mkdirSync(folder);
    writeFileSync(join(folder, "purr.packages"), "package Unused\n");
    writeFileSync(join(folder, "Broken.purr"), "this is not a valid library");
    // A real external save must notify the running dev server, even with no .ts change.
    const dev = await createServer({ root, configFile: false, logLevel: "silent", server: { host: "127.0.0.1", port: 0 },
        plugins: [purr({ title: "Shared", purr: cli, mode: "debug" })] });
    try {
        const errors = [];
        let cleared = 0, reloads = 0;
        const send = dev.ws.send.bind(dev.ws);
        dev.ws.send = (msg, ...args) => {
            if (msg.type === "error") errors.push(msg.err);
            if (msg.type === "custom" && msg.event === "purr:clear") cleared++;
            if (msg.type === "custom" && msg.event === "purr:reload") reloads++;
            return send(msg, ...args);
        };
        await dev.listen();
        assert.equal(errors.length, 0, "package-only Vite build: " + JSON.stringify(errors));
        const { service } = createPluginService(root);
        const caller = fighter.replaceAll("\\", "/");
        const cursor = readFileSync(fighter, "utf8").indexOf("calculateDamage(");
        const completions = () => service.getCompletionsAtPosition(caller, cursor, {})?.entries.map(e => e.name) ?? [];
        const diagnostics = () => service.getSemanticDiagnostics(caller).map(d => d.messageText);
        const initial = completions();
        assert.ok(initial.includes("calculateDamage") && initial.includes("extra255"));
        assert.deepEqual(diagnostics(), [], "the tsserver plugin understands the shared library");
        unlinkSync(api);
        await until("restored declarations", () => existsSync(api) && declarations().includes("calculateDamage("));
        const before = declarations();
        writeFileSync(source, "namespace Combat; struct Stats {");
        await until("an error pointing to the broken package", () => errors.some(e => e.id?.endsWith("Combat.purr")));
        assert.equal(declarations(), before);
        writeFileSync(source, packaged);
        await until("the overlay to clear after restoring an identical game", () => cleared > 0);
        const started = performance.now();
        for (let n = 0; n < 10; n++)
            writeFileSync(source, original.replace("CalculateDamage", "GetDamage") + "\nint NewFunc" + n + "() { return 1; }\n");
        await until("the last save and a stale call error", () =>
            declarations().includes("newFunc9(") && errors.some(e => e.message.includes("calculateDamage") && e.id?.endsWith("fighter.ts")));
        const refreshed = performance.now();
        const names = completions();
        assert.ok(names.includes("getDamage") && names.includes("newFunc9") && !names.includes("calculateDamage"));
        const completed = performance.now();
        assert.match(JSON.stringify(diagnostics()), /calculateDamage/);
        console.log((count + 1) + " files, 10 saves: declarations and stale call in " + Math.round(refreshed - started) +
            " ms, language service returned new completions in " + Math.round(completed - refreshed) + " ms");
        writeFileSync(source, packaged);
        await until("valid signatures after a rename", () => declarations().includes("calculateDamage("));
        assert.deepEqual(diagnostics(), [], "plugin clears stale diagnostics without a TS edit");
        service.dispose();
        // A package's C is the match's too, though no declaration changes with it
        const native = join(pkg, "native.c");
        for (const value of [1, 2]) {
            const had = reloads;
            writeFileSync(native, "int combat_native(void)\n{\n    return " + value + ";\n}\n");
            await until("a build with the package's C", () => reloads > had);
        }
        errors.length = 0;
        rmSync(pkg, { recursive: true });
        await until("missing package diagnostic", () => errors.some(e => /package|combat/i.test(e.message)));
        unlinkSync(manifest);
        await until("declarations removed with the package manifest", () => !existsSync(api));
        assert.ok(!existsSync(join(root, "node_modules/.purr/shared.json")));
    } finally {
        await dev.close();
    }
    await assert.rejects(server, /Combat/);
    writeFileSync(fighter, 'import { Simulated } from "@purrnet/cheetah"; export class Fighter extends Simulated { hp = 5; }');
    await server();
    assert.ok(!existsSync(join(root, "src/purr.generated.d.ts")));
    assert.ok(!existsSync(join(first.outDir, "source/shared/rules/Combat.purr")));
    console.log("ok: shared Purr library on web and dedicated server, rename and removal");
} finally {
    rmSync(scratch, { recursive: true, force: true });
}
