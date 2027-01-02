// purr_unreal_lower: simulated C++ made Purr. Each folder here is a project's Source:
//   expected.errors  what purr says of it, and then nothing is written
//   expected.purr    the Purr it becomes, which purrc compiles
//   expected.fields  lines of game.fields, which the plugin reads, or of game.asks, which its editor bakes by
//   expected.schedule  what purrc calls each system of it and where it is, and its thread hints
//   expected.untested  each use of a pointer that purrc sees no test of, with where it is and in which method
//   refused.errors   what purrc says of that Purr, at the C++'s lines
//   expected.log     what a match of it says, with rig.purr's Actors and what rig.purrbake bakes, run by an installed purr
//   *.purr           what the project shares with its C++, each beside the *.purr.h purr writes of it
// The plugin's README and the arena (unreal/Demo) are lowered too, as they are.
//   node compiler/unreal/tests/run.mjs --purr <purr> --purrc <purrc> --installed <purr or ""> --work <folder> [--update] [--only <name>,<name>]
// PURR_UNREAL_SHARD=<i>/<n>: every n-th folder from the i-th, for a machine of its own; what isn't a folder's takes seconds, and every one checks it
import { spawn, spawnSync } from "node:child_process";
import { copyFileSync, cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { availableParallelism } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { typesOf } from "../../../tools/unreal_names.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const args = process.argv.slice(2);
const given = (name) => args[args.indexOf(name) + 1];
const purr = resolve(given("--purr")), purrc = resolve(given("--purrc")), work = resolve(given("--work"));
const installed = given("--installed"), update = args.includes("--update");
const only = args.includes("--only") ? given("--only").split(",") : null; // Those alone, while one is being written
const env = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", NO_COLOR: "1" };
const run = (program, ...words) => {
    const r = spawnSync(program, words, { encoding: "utf8", env, windowsHide: true, timeout: 180000 });
    return { code: r.status, said: `${r.stdout}${r.stderr}`.replaceAll("\r\n", "\n") };
};
// ...while others run
const runs = (program, ...words) => new Promise((done) => {
    const child = spawn(program, words, { env, windowsHide: true, timeout: 180000 }), out = [], errors = [];
    child.stdout.on("data", (some) => out.push(some));
    child.stderr.on("data", (some) => errors.push(some));
    const ends = (code, more = "") => done({ code, printed: `${Buffer.concat(out)}`, said: `${Buffer.concat(out)}${Buffer.concat(errors)}${more}`.replaceAll("\r\n", "\n") });
    child.on("error", (error) => ends(null, String(error)));
    child.on("close", (code) => ends(code));
});
// The simulated classes the plugin has for a project to use
const library = join(here, "..", "..", "..", "unreal", "Purr", "Source", "Purr", "Simulated");
// What Project Settings hand over for a fixture that shoots at the past, and the editor for one whose level attaches Actors or
// whose classes hold themselves
const settings = { ...Object.fromEntries(["rewind", "rewind-waits", "waits-input"].map((name) => [name, ["--max-rewind", "0.5"]])), rows: ["--attached"], "level-parents": ["--attached", "--level-parents"], "top-spin": ["--max-angular-velocity", "1440"], "constraints-asked": ["--constraints"], "avoids-asked": ["--avoidance"], "obstacles-asked": ["--obstacles"], "obstacles-channels": ["--obstacles"], "obstacles-off": ["--obstacles"], "obstacles-doors": ["--obstacles", "--avoidance"], "nav-links-asked": ["--links"], spawner: ["--library-class", "APurrPlayerSpawner"], "should-predict-delay": ["--prediction", "delay"] };
let failed = false;
const fail = (what, said) => {
    failed = true;
    console.log(`FAIL ${what}\n${said}`);
};
// Its first line that differs is what says why
function same(file, got) {
    if (update) writeFileSync(file, got);
    const want = readFileSync(file, "utf8").replaceAll("\r\n", "\n");
    if (want === got) return true;
    const a = want.split("\n"), b = got.split("\n"), i = a.findIndex((line, at) => line !== b[at]);
    fail(file, `  line ${i + 1}\n  expected: ${a[i]}\n  got:      ${b[i] ?? "(nothing)"}`);
    return false;
}

async function lower(name) {
    const source = join(here, name), out = join(work, name);
    rmSync(out, { recursive: true, force: true });
    mkdirSync(join(out, "c"), { recursive: true });
    // A project of its own where it shares .purr files, as their headers are written beside them
    const shares = readdirSync(source).some((file) => file.endsWith(".purr") && file !== "expected.purr" && file !== "rig.purr");
    const project = join(work, "projects", name), module = shares ? join(project, "Source", "Duel") : source;
    if (shares) {
        cpSync(source, module, { recursive: true, filter: (from) => !/(expected\.\w+|rig\.purr|\.purr\.h)$/.test(from) });
        writeFileSync(join(project, "Duel.uproject"), "{}");
        writeFileSync(join(module, "Duel.Build.cs"), "");
    }
    const lowered = await runs(purr, "unreal", shares ? join(project, "Source") : source, "-o", out, "--title", name, "--library", library, ...(settings[name] ?? []), ...(shares ? ["--project", project] : []));
    const headers = shares ? readdirSync(module, { recursive: true }).filter((file) => file.endsWith(".purr.h")) : [];
    const short = (text) => text.replaceAll(`${source.replaceAll("\\", "/")}/`, "").replaceAll(/^.*?\/Source\/Duel\//gm, "").replaceAll(/^.*?tests\/[a-z-]+\/(?=\w+\.(h|cpp)[:(])/gm, "");
    if (headers.some((file) => (update || existsSync(join(source, file)) ? !same(join(source, file), readFileSync(join(module, file), "utf8")) : (fail(name, `  it wrote ${file}`), true)))) return;
    const errors = join(source, "expected.errors");
    if (existsSync(errors)) {
        if (lowered.code !== 1) fail(name, `  purr unreal ended with ${lowered.code}, not 1`);
        if (existsSync(join(out, "game.purr"))) fail(name, "  it wrote game.purr beside its errors");
        if (same(errors, short(lowered.said))) console.log(`ok   ${name}`);
        return;
    }
    if (lowered.code !== 0) return fail(name, lowered.said);
    if (!same(join(source, "expected.purr"), readFileSync(join(out, "game.purr"), "utf8"))) return;
    // A match that others are in takes an edit whose game.fields is as it was (edits.c): a line's number, which any line
    // written above it changes, is none of the game's data
    const numbered = readFileSync(join(out, "game.fields"), "utf8").split("\n").filter((line) => /\.(h|cpp|inl):\d+/.test(line));
    if (numbered.length) fail(name, `  game.fields says where C++ is\n    ${numbered.join("\n    ")}`);
    // What the plugin is told of it beside the Purr
    const told = join(source, "expected.fields");
    if (existsSync(told)) {
        const fields = ["game.fields", "game.asks"].flatMap((file) => short(existsSync(join(out, file)) ? readFileSync(join(out, file), "utf8") : "").split("\n"));
        const missing = readFileSync(told, "utf8").replaceAll("\r\n", "\n").split("\n").filter((line) => line && !fields.includes(line));
        if (missing.length) fail(name, `  neither game.fields nor game.asks has the line\n    ${missing.join("\n    ")}`);
        // One said to be idle that has a Tick would never have it called
        const idle = (lines) => lines.filter((line) => line.startsWith("idle\t")).join(", ");
        if (name === "idle" && idle(fields) !== idle(readFileSync(told, "utf8").split(/\r?\n/))) fail(name, `  said to have no Tick: ${idle(fields)}`);
    }
    if (name === "hero") {
        const fields = readFileSync(join(out, "game.fields"), "utf8");
        if (!fields.includes("local\tAHero\tSetFov\n") || !fields.includes("local\tALocalHud\tSetLabel\n") ||
            fields.includes("command\tAHero\tSetFov")) fail(name, "Missing or networked local console command.");
    }
    // The plugin builds each level OpenLevel names as a scene of the match, by these lines: one a level, however named
    const levels = name === "levels" ? readFileSync(join(out, "game.fields"), "utf8") : "";
    if (name === "levels" && (!levels.includes("level\t1\t/Engine/Maps/Entry\n") || levels.includes("level\t2\t")))
        fail(name, "  game.fields doesn't name the level OpenLevel opens, once");
    // The editor writes a class's prefab, with what its constructor sets. Here each has what its fields declare, where rig.purr has none
    const lines = readFileSync(join(out, "game.fields"), "utf8").split("\n").map((line) => line.split("\t"));
    const classes = lines.filter((words) => words[0] === "class"), lives = lines.filter((words) => words[0] === "life").map((words) => words[1]);
    const theirs = new Map(lines.filter((words) => words[0] === "own").map((words) => [words[1], words[2]])); // A component of a .purr file's, by its name there
    const prefabs = join(out, "classes.purr"), rig = join(source, "rig.purr"), written = existsSync(rig) ? readFileSync(rig, "utf8") : "";
    writeFileSync(prefabs, classes.filter(([, name]) => !written.includes(`prefab Class_${name}\n`) && !written.includes(`prefab Class_${name}\r`)).map(([, name, parts]) => `prefab Class_${name} { ${parts.trim().split(" ").map((part) => theirs.get(part) ?? part).join("; ")};${parts.split(" ").some((part) => lives.includes(part)) ? " UnrealLifeSpan;" : ""} Transform; }\n`).join(""));
    // ...and how far each Input Action's value goes, by the project's assets
    const actions = lines.filter((words) => words[0] === "action" || (words[0] === "asset" && words.length === 3)).map((words) => words.at(-1));
    if (actions.length) writeFileSync(join(out, "actions.purr"), `namespace UnrealActionLimits\n{\n${actions.map((field) => `    const float ${field} = 1.0;\n`).join("")}}\n`);
    const own = shares ? readdirSync(join(out, "shared"), { recursive: true }).filter((file) => file.endsWith(".purr")).map((file) => join(out, "shared", file)) : [];
    const baked = join(source, "rig.purrbake"); // What the editor bakes of a level
    // rig.purr may have what the match's code names too: a data asset's row
    const compiled = await runs(purrc, join(out, "game.purr"), prefabs, ...(existsSync(rig) ? [rig] : []), ...(existsSync(baked) ? [baked] : []), ...(actions.length ? [join(out, "actions.purr")] : []), ...own, "--packages", join(here, "..", "..", "..", "packages"), "-o", join(out, "c"));
    // Nothing plays an animation that has a notify here, which purrc says
    const wrong = compiled.said.split("\n").filter((line) => /(error|warning): /.test(line) && !line.includes("nothing sends 'FFootstep'"));
    const refused = join(source, "refused.errors");
    if (existsSync(refused)) {
        if (compiled.code === 0) return fail(name, "  purrc took it");
        if (same(refused, short(compiled.said))) console.log(`ok   ${name}`);
        return;
    }
    if (compiled.code !== 0 || wrong.length) return fail(name, compiled.said);
    // The Schedule window, the Profiler and the hints say the match by the map beside its Purr
    const scheduled = join(source, "expected.schedule");
    if (existsSync(scheduled)) {
        const { code, printed, said } = await runs(purrc, "--schedule-json", join(out, "game.purr"), prefabs);
        if (code !== 0) return fail(name, said);
        const { systems, hints } = JSON.parse(printed);
        const place = (its) => (its.file ? `${short(its.file)}:${its.line}:${its.column}` : "(purr's own)");
        const text = [...systems.map((its) => `${place(its)}  ${its.name}  ${its.kind}${its.threads ? ` ${its.threads}` : ""}`),
            ...hints.map((its) => `${place(its)}  ${its.id}, of ${its.methods.join(", ")}: ${its.message}`)].join("\n") + "\n";
        if (!same(scheduled, text)) return;
    }
    const untested = join(source, "expected.untested");
    if (existsSync(untested)) {
        const { code, printed, said } = await runs(purrc, "--schedule-json", join(out, "game.purr"), prefabs, "--packages", join(here, "..", "..", "..", "packages"));
        if (code !== 0) return fail(name, said);
        if (!same(untested, JSON.parse(printed).untested.map((its) => `${short(its.file)}:${its.line}  ${its.method}: ${its.message}`).join("\n") + "\n")) return;
    }
    const log = join(source, "expected.log");
    if (existsSync(log) && installed) {
        copyFileSync(rig, join(out, "rig.purr"));
        if (existsSync(baked)) copyFileSync(baked, join(out, "rig.purrbake"));
        rmSync(join(out, "c"), { recursive: true, force: true });
        const played = await runs(resolve(installed), "run", out, "--frames", ["cars", "constraints", "paths", "obstacles-doors", "nav-links"].includes(name) ? "480" : readFileSync(join(out, "game.purr"), "utf8").includes("Box3D.") ? "130" : { waits: "40", timers: "120", lifespans: "40", chunks: "80", animator: "130", "animator-curves": "70", "obstacles-code": "40", "obstacles-asked": "40" }[name] ?? "12");
        if (played.code !== 0) return fail(name, played.said);
        // Each can be a Consensus room, the default, which a match that begins by calling native code can't
        const made = join(out, ".purr", "native-debug", "gen");
        if (!readdirSync(made).some((file) => file.endsWith(".c") && readFileSync(join(made, file), "utf8").includes(".pure_start = true")))
            return fail(name, "  its start calls native code, so a Consensus room refuses it");
        const said = played.said.split("\n").filter((line) => !line.startsWith("purr: ") || line.includes(" rejected: ")); // What's the game's, and what it asked for in vain
        // A tick goes to as many threads as it's quickest on, and a line is said by its Actor's. Whose of a class comes first
        // is by how busy the machine is, so walks, the three rides, planes, paths, avoids, timers, lifespans, made, forces, constraints-kept, damping, nav-links, top-spin, kill-z and overlap-events, whose lines begin with their Actor's number, are held to each one's in order
        // (a crate says its walker's, and is another)
        const crate = (line) => / has a crate /.test(line);
        const whose = (line) => (/^\d/.test(line) ? parseInt(line) : Infinity); // What the engine says is nobody's
        if (["walks", "rides", "rides-attached", "rides-jumps", "planes", "paths", "avoids", "timers", "lifespans", "made", "forces", "constraints-kept", "damping", "nav-links", "top-spin", "kill-z", "overlap-events"].includes(name)) said.sort((a, b) => (!a - !b) || whose(a) - whose(b) || crate(a) - crate(b) || (whose(a) === Infinity ? a.localeCompare(b, "en") : 0));
        // ...and channels, level-parents (its two jars, after the rest), collision-enabled, collision-sizes, joints, constraints, rescale, resize and the two tick-orders by the name or the place each says first
        const of = { channels: /^\w+/, "level-parents": /^jar: .*/, "collision-enabled": /^\w+/, "collision-sizes": /^\w+/, joints: /^\w+/, constraints: /^\w+/, rescale: /^.*/, resize: /^.*/, "tick-order": /^(the dancer)?/, "tick-order-timers": /^the \w+/ }[name];
        if (of) said.sort((a, b) => (!a - !b) || (of.exec(a) ?? [""])[0].localeCompare((of.exec(b) ?? [""])[0], "en"));
        if (name === "should-predict") said.sort((a, b) => (!a - !b) || parseInt(a) - parseInt(b)); // ...and by where its Actor is
        const logged = said.join("\n");
        if (!logged.trim()) return fail(name, `  it logged nothing\n${played.said}`);
        if (!same(log, logged)) return;
    }
    console.log(`ok   ${name}`);
}
// Several at once, as each waits on programs of its own: a quarter of the machine, which others test on too
const [shard, shards] = (process.env.PURR_UNREAL_SHARD || "1/1").split("/").map(Number);
if (!(shard >= 1 && shard <= shards)) throw new Error("PURR_UNREAL_SHARD is <i>/<n>, i from 1 to n");
const left = readdirSync(here, { withFileTypes: true }).filter((entry) => entry.isDirectory() && (!only || only.includes(entry.name))).map((entry) => entry.name).sort().filter((_, i) => i % shards === shard - 1);
await Promise.all(Array.from({ length: Math.max(1, Math.floor(availableParallelism() / 4)) }, async () => {
    while (left.length) await lower(left.shift());
}));
// What a developer copies from the plugin's README first: each block its text names a file for, and the arena
const unreal = join(here, "..", "..", "..", "unreal"), first = join(work, "readme", "Source");
rmSync(join(work, "readme"), { recursive: true, force: true });
mkdirSync(first, { recursive: true });
for (const [, file, code] of readFileSync(join(unreal, "Purr", "README.md"), "utf8").replaceAll("\r\n", "\n").matchAll(/^`(\w+\.(?:h|cpp))`[^\n]*:\n\n```cpp\n(.*?)```/gms)) writeFileSync(join(first, file), code);
for (const [name, source] of [["readme", first], ["arena", join(unreal, "Demo", "Source")]]) {
    const out = join(work, name, "out");
    mkdirSync(join(out, "c"), { recursive: true });
    const lowered = run(purr, "unreal", source, "-o", out, "--title", name, "--library", library);
    if (lowered.code !== 0 || !readFileSync(join(out, "game.purr"), "utf8").includes("\nevent(PlayerJoined ")) fail(name, lowered.said || "  nobody joins it");
    else console.log(`ok   ${name}`);
}
// What Project Settings say of the match, which the plugin hands over
if (!only || only.includes("settings")) {
    const out = join(work, "settings");
    const set = (...words) => run(purr, "unreal", join(here, "hero"), "-o", out, "--title", "Set", ...words);
    const wrote = () => readFileSync(join(out, "game.purr"), "utf8").match(/^settings .*$/m)?.[0];
    const before = failed;
    const plain = set();
    if (plain.code !== 0 || wrote() !== 'settings { title = "Set"; tickRate = 60; maxPlayers = 16; zUp = true; meter = 100; }') fail("settings", `  with none\n  ${wrote()}\n${plain.said}`);
    const all = set("--tick-rate", "30", "--max-players", "64", "--host-migration", "--owners-alone", "--timeout", "12", "--late-joiners", "60", "--max-rewind", "0.25", "--prediction", "rollback", "--prediction-range", "4000", "--no-early-inputs");
    if (all.code !== 0 || wrote() !== 'settings { title = "Set"; tickRate = 30; maxPlayers = 64; zUp = true; meter = 100; hostMigration = true; propagateOwnership = false; timeout = 12; lateJoinLimit = 60; maxRewind = 0.250000; predictionRange = 4000.000000; earlyInputs = false; }') fail("settings", `  with each\n  ${wrote()}\n${all.said}`);
    for (const [flag, member] of [["delay", "Delay"], ["owned", "Owned"]]) {
        const one = set("--prediction", flag, "--prediction-range", "0");
        if (one.code !== 0 || !wrote()?.endsWith(` prediction = Prediction.${member}; }`)) fail("settings", `  predicting ${flag}\n  ${wrote()}\n${one.said}`);
    }
    for (const [flag, says] of [["always", " lateJoiners = LateJoiners.AlwaysChecked;"], ["never", " lateJoiners = LateJoiners.NeverChecked;"], ["20", " meter = 100;"]]) {
        const one = set("--late-joiners", flag);
        if (one.code !== 0 || !wrote()?.endsWith(`${says} }`)) fail("settings", `  late joiners ${flag}\n  ${wrote()}\n${one.said}`);
    }
    for (const [flag, value] of [["--late-joiners", "0"], ["--late-joiners", "3601"], ["--late-joiners", "Always"], ["--tick-rate", "0"], ["--tick-rate", "fast"], ["--max-players", "70000"], ["--timeout", "1"], ["--max-rewind", "-1"], ["--max-rewind", "nan"], ["--prediction", "Owned"], ["--prediction-range", "-1"], ["--prediction-range", "inf"], ["--object-channels", "0,30"], ["--object-channels", "0,,1"]]) {
        const wrong = set(flag, value);
        if (wrong.code !== 2 || !wrong.said.includes(flag) || !wrong.said.includes(value)) fail("settings", `  ${flag} ${value} ended with ${wrong.code}\n${wrong.said}`);
    }
    // The plugin's own classes are the match's where its code uses one or a level does, not where this machine's code names one
    const hud = join(work, "settings-hud"), names = () => readFileSync(join(out, "game.purr"), "utf8").includes("UPurrChunkViewerComponent");
    mkdirSync(hud, { recursive: true });
    writeFileSync(join(hud, "Hud.cpp"), "void AHud::DrawHUD() { Radius = Ship->FindComponentByClass<UPurrChunkViewerComponent>()->Radius.X; }\n");
    for (const [asked, has] of [[[], false], [["--library-class", "UPurrChunkViewerComponent"], true]]) {
        const took = set(hud, "--library", library, ...asked);
        if (took.code !== 0 || names() !== has) fail("settings", `  the viewer's class is ${has ? "missing from" : "in"} the match with ${asked.join(" ") || "none asked for"}\n${took.said}`);
    }
    if (failed === before) console.log("ok   settings");
}
// Where the headers of what a project shares go, and what is said where there's no place for one (compiler/unreal/shared.c)
if (!only || only.includes("headers")) {
    const project = join(work, "projects", "headers"), source = join(project, "Source"), before = failed;
    const put = (path, text) => {
        mkdirSync(dirname(join(project, path)), { recursive: true });
        writeFileSync(join(project, path), text);
    };
    const has = (path, ...texts) => {
        const text = existsSync(join(project, path)) ? readFileSync(join(project, path), "utf8") : null;
        if (text === null || texts.some((one) => !text.includes(one))) fail("headers", `  ${path} ${text === null ? "isn't there" : `has no ${texts.find((one) => !text.includes(one))}`}`);
    };
    const share = (code, ...says) => {
        const r = run(purr, "unreal", "--shared", project);
        if (r.code !== code || (code && !says.length) || says.some((one) => !r.said.includes(one)) || (!says.length && r.said)) fail("headers", `  it ended with ${r.code}, not ${code}\n${r.said}`);
    };
    rmSync(project, { recursive: true, force: true });
    put("Duel.uproject", "{}");
    share(0); // Nothing shared, and no Source
    put("purr.packages", "../headers-package\n");
    put("../headers-package/purr.packages", "package Tools\n");
    put("../headers-package/tools.purr", "namespace Tools;\nstruct Bolt { int turns; }\nBolt Turned(Bolt bolt) { return Bolt { turns = bolt.turns + 1 }; }\n");
    share(0, "the project has no C++", "New C++ Class");
    put("Source/Assets/Assets.Build.cs", "");
    put("Source/Duel/Duel.Build.cs", "");
    mkdirSync(join(source, "Duel", "Public"));
    share(0);
    has("Source/Duel/Public/Tools.purr.h", "struct DUEL_API FToolsBolt", 'meta = (Purr = "Tools.Bolt")', "FToolsBolt Turned(const FToolsBolt& bolt)");
    put("Source/Assets/Private/Boxes/Box.purr", "namespace Boxes;\nstruct Box { Tools.Bolt bolt; }\n");
    share(0);
    has("Source/Assets/Private/Boxes/Boxes.purr.h", '#include "../../../Duel/Public/Tools.purr.h"', "struct ASSETS_API FBoxesBox");
    const made = statSync(join(source, "Duel", "Public", "Tools.purr.h")).mtimeMs;
    share(0);
    if (statSync(join(source, "Duel", "Public", "Tools.purr.h")).mtimeMs !== made) fail("headers", "  it wrote a header again that nothing changed");
    put("Source/Assets/Private/Boxes/Box.purr", "namespace Crates;\nstruct Box { int size; }\n");
    share(0);
    has("Source/Assets/Private/Boxes/Crates.purr.h", "FCratesBox");
    if (existsSync(join(source, "Assets", "Private", "Boxes", "Boxes.purr.h"))) fail("headers", "  it left the header of a namespace that's gone");
    put("Source/Assets/Private/Boxes/Box.purr", "namespace Crates;\nstruct Box { int size }\n");
    share(1, "Box.purr:2:");
    has("Source/Assets/Private/Boxes/Crates.purr.h", "FCratesBox"); // The last that was right
    put("Source/Assets/Private/Boxes/Box.purr", "int Loose() { return 1; }\n");
    share(0);
    if (existsSync(join(source, "Assets", "Private", "Boxes", "Crates.purr.h"))) fail("headers", "  it left the header of a namespace that's gone, beside what is in none");
    put("Source/Assets/Private/Boxes/Box.purr", "namespace Match;\nint Loose() { return 1; }\n");
    share(0);
    has("Source/Assets/Private/Boxes/Match.purr.h", "#error \"namespace Match isn't in C++: C++ has 'Match' for itself. Rename the namespace.\"");
    put("Source/Assets/Private/Boxes/Box.purr", "namespace Crates { int One() { return 1; } }\nnamespace crates { int Two() { return 1; } }\n");
    share(0);
    has("Source/Assets/Private/Boxes/Crates.purr.h", "int32 One()", "// namespace crates isn't in C++: C++ can't have the namespace crates beside Crates, as their files have one name");
    put("Source/Assets/Private/Boxes/Box.purr", "namespace Crates.Small;\nstruct Box { int size; }\nint One(int most = 2) { return 1; }\n");
    share(0);
    has("Source/Assets/Private/Boxes/Crates.Small.purr.h", '#include "Crates.Small.purr.generated.h"', "FCratesSmallBox", 'Category = "Crates|Small"', "namespace Crates::Small\n{",
        'TEXT("Crates::Small::One")', 'meta = (Purr = "Crates.Small")', "class ASSETS_API UCratesSmallFunctions", "return Crates::Small::One(most);");
    put("Source/Assets/Private/Boxes/Box.purr", "namespace Crates;\nstruct Box { int size; }\n");
    put("Source/Assets/Private/Boxes/Crates.purr.h", "// Mine\n");
    share(1, "Crates.purr.h isn't purr's", "rename your file, or Crates");
    rmSync(join(source, "Assets", "Private", "Boxes", "Crates.purr.h"));
    // A component in no namespace has a header of its own, and takes the namespaces' with it
    put("Source/Assets/Private/Boxes/Box.purr", "component Spin { Crates.Box box; Entity<Crates.Lid> lid; }\n");
    put("Source/Assets/Private/Boxes/Crates.purr", "namespace Crates;\nstruct Box { int size; }\ncomponent Lid { bool shut; }\nvoid Shut(mut Lid lid, Lid other) { lid.shut = !other.shut; }\n");
    share(0);
    has("Source/Assets/Private/Boxes/Spin.purr.h", '#include "Crates.purr.h"', '#include "Spin.purr.generated.h"', "class ASSETS_API USpin : public USimulatedComponent", 'DisplayName = "Spin"', 'Purr = "Spin"', "FCratesBox box;");
    has("Source/Assets/Private/Boxes/Crates.purr.h", "class ASSETS_API UCratesLid : public USimulatedComponent", "void Shut(UCratesLid* lid, const UCratesLid* other)");
    put("Source/Assets/Private/Boxes/Box.purr", "component Crates { int size; }\n");
    share(0);
    has("Source/Assets/Private/Boxes/Crates.purr.h", "// UCrates: Crates of Box.purr, line 1, isn't in C++: C++ can't have it beside the namespace Crates.");
    if (existsSync(join(source, "Assets", "Private", "Boxes", "Spin.purr.h"))) fail("headers", "  it left the header of a component that's gone");
    // What runs on what only a level makes, or hears what only C++ sends, is nothing to say here
    put("Source/Assets/Private/Boxes/Box.purr", "component Spin { int turns; }\nevent Struck { int by; }\ncomponent Hit { Entity<Spin> on; int seen; }\n[Tick]\nsystem Look(mut Hit hit, World world) { if (world.Has<Hit>(hit.on)) hit.seen++; }\nevent(Struck struck) Hear(mut Hit hit) { hit.seen += struck.by; }\n");
    share(0);
    // Each keeps its name, with Purr in front where Unreal has a type called that, or the plugin
    rmSync(join(source, "Assets", "Private", "Boxes", "Crates.purr"));
    put("Source/Assets/Private/Boxes/Box.purr", "component Player { int size; }\ncomponent character { int size; }\ncomponent AnimInstance { int size; }\n");
    put("Source/Assets/Private/Boxes/Crates.purr", "namespace Player { struct State { int size; } }\nnamespace Collision { enum Channel { A, B } struct Shape2 { Channel in; } }\n");
    share(0);
    has("Source/Assets/Private/Boxes/Player.purr.h", "// UPurrPlayer: Player of Box.purr, line 1, isn't in C++: C++ can't have it beside the namespace Player.", "struct ASSETS_API FPurrPlayerState", 'Purr = "Player.State"');
    has("Source/Assets/Private/Boxes/character.purr.h", "class ASSETS_API UPurrcharacter : public USimulatedComponent", 'DisplayName = "Character"', 'Purr = "character"');
    has("Source/Assets/Private/Boxes/AnimInstance.purr.h", "class ASSETS_API UPurrPurrAnimInstance :"); // The plugin has a UPurrAnimInstance
    has("Source/Assets/Private/Boxes/Collision.purr.h", "enum class EPurrCollisionChannel : uint8", "struct ASSETS_API FCollisionShape2", "EPurrCollisionChannel in");
    put("Source/Assets/Private/Boxes/Crates.purr", "namespace Duel;\ncomponent Shot { int size; }\nstruct Score { int size; }\nint One() { return 1; }\n");
    put("Source/Assets/Private/Boxes/Box.purr", "component DuelShot { int size; }\n");
    share(1, "Duel.Shot: C++'s name of it, UDuelShot, is DuelShot's too");
    put("Source/Assets/Private/Boxes/Box.purr", "component DuelScore { int size; }\n");
    share(1, "Duel.Score: Unreal takes C++'s name of it, FDuelScore, for that of DuelScore, UDuelScore");
    put("Source/Assets/Private/Boxes/Box.purr", "component DuelFunctions { int size; }\n");
    share(0);
    has("Source/Assets/Private/Boxes/DuelFunctions.purr.h", "C++ calls the Blueprint nodes of the namespace Duel UDuelFunctions, as it would this. Rename it.");
    rmSync(join(source, "Assets", "Private", "Boxes", "Crates.purr"));
    const plugin = join(here, "..", "..", "..", "unreal", "Purr", "Source");
    const types = new Set(readdirSync(plugin, { recursive: true }).filter((file) => file.endsWith(".h")).flatMap((file) => typesOf(readFileSync(join(plugin, file), "utf8"))));
    for (const purrs of ["PlayerID", "Audience", "VisibilityGroup"]) types.delete(purrs); // Purr has those, so no game's type is called so
    if (types.size < 60) fail("headers", `  the plugin has only ${types.size} types of its own`);
    put("Source/Assets/Private/Boxes/Box.purr", [...types].map((name) => `component ${name} { int size; }\n`).join(""));
    share(0);
    for (const name of types) {
        const made = readFileSync(join(source, "Assets", "Private", "Boxes", `${name}.purr.h`), "utf8");
        if (!made.includes(`class ASSETS_API UPurr${name} : public USimulatedComponent`)) fail("headers", `  a component could be called as the plugin's own ${name}: add "${name}" to cpp_plugin in compiler/src/shared_api.c`);
    }
    rmSync(join(source, "Assets"), { recursive: true });
    put("Source/Other.purr", "namespace Other;\nint One() { return 1; }\n");
    share(1, "Source/Other.purr is in no C++ module", "Source/<your game>/Other.purr");
    if (failed === before) console.log("ok   headers");
}
process.exit(failed ? 1 : 0);
