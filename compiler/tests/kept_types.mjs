// Every type in every place a game can keep it, with nothing else in the game that uses the type: the C purrc writes
// compiles with no warning, or purrc refuses the type there in its own words. What a type brings with it (a table, a
// heap, a collector) is written by more than one part of the code generator, and a part that asks another question
// than the rest shows only in a game that has the type and nothing around it: a `[Local] Coroutine` with no coroutine
// of the match's had C that named a field its world didn't have. No developer can do anything about a C error.
//   node compiler/tests/kept_types.mjs <purrc> <clang> [--only <part of "type in place">]
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "../..");
const [purrc, clang] = process.argv.slice(2).map(p => path.resolve(p));
const at = process.argv.indexOf("--only"), only = at < 0 ? "" : process.argv[at + 1];
if (!purrc || !clang) {
    console.error("usage: node compiler/tests/kept_types.mjs <purrc> <clang> [--only <part of \"type in place\">]");
    process.exit(2);
}

const types = ["int", "long", "double", "bool", "char", "string", "float3", "int2", "quaternion", "float4x4", "Entity", "LocalEntity",
    "PlayerID", "Color", "Rect", "Random", "Task", "Task<string>", "Task<List<int>>", "LocalTask", "LocalTask<int>", "Kind", "Data",
    "int?", "Data?", "List<string>", "List<Task>", "List<LocalTask>", "List<List<int>>", "Map<string, string>", "Map<int, Task>",
    "Set<string>", "Set<Entity>", "Grid2<int>", "Prefab", "Visibility", "VisibilityGroup", "int[4]", "string[2]", "Task[2]", "LocalTask[2]",
    "Asset<Mesh<Vertex3>>", "Mesh<Vertex3>"];
const spawned = "event(EarlySpawned) Go(with Main) { Spawn(Has { }); }\n";
const places = {
    "a component": t => `component Has { ${t} value; }\n${spawned}`,
    "a component's local field": t => `component Has { int n; local ${t} value; }\n${spawned}`,
    "a singleton": t => `singleton Has { ${t} value; }\n`,
    "a singleton's local field": t => `singleton Has { int n; local ${t} value; }\n`,
    "a local singleton": t => `local singleton Has { ${t} value; }\n`,
    "a struct": t => `struct In { ${t} value; }\ncomponent Has { In value; }\n${spawned}`,
    "an event": t => `event Has { ${t} value; }\n`,
    "a local event": t => `local event Has { ${t} value; }\n`,
    "an input": t => `input Has { ${t} value; }\n`,
    "a scene": t => `scene Other { ${t} value; }\n`,
    "a function's result": t => `component Has { int n; }\n${t} Make() { return default; }\nsystem Run(mut Has has) { var made = Make(); has.n++; }\n`,
    "a parameter": t => `component Has { int n; }\nvoid Take(${t} value) { }\nsystem Run(mut Has has) { ${t} made = default; Take(made); has.n++; }\n`,
    "a task's result": t => `async ${t} Make() { await Wait.Ticks(1); return default; }\nevent(EarlySpawned) Go(with Main) { Make(); }\n`,
    "a task never started": t => `async ${t} Make() { await Wait.Ticks(1); return default; }\n`,
};
const before = "struct Data { int n; string text; List<int> list; }\nenum Kind { One, Two }\nscene Main { }\n";

const run = (program, args) => new Promise(resolve => {
    const child = spawn(program, args, { windowsHide: true });
    let said = "";
    child.stdout.on("data", d => said += d);
    child.stderr.on("data", d => said += d);
    child.on("error", e => resolve({ code: -1, said: String(e) }));
    child.on("close", code => resolve({ code, said }));
});

const scratch = fs.mkdtempSync(path.join(os.tmpdir(), "purr-kept-types-"));
const games = types.flatMap(t => Object.keys(places).map(place => ({ name: `${t} in ${place}`, text: before + places[place](t) })))
    .filter(g => g.name.includes(only));
let next = 0, compiled = 0, refused = 0, failed = 0;
async function worker() {
    while (next < games.length) {
        const number = next++, { name, text } = games[number], out = path.join(scratch, String(number)), source = path.join(out, "game.purr");
        fs.mkdirSync(out);
        fs.writeFileSync(source, text);
        const made = await run(purrc, [source, "-o", out, "--name", "game", "--embed"]);
        let wrong = null;
        if (made.code) {
            // Refused, at a line of the game's: anything else is purrc stopping
            if (made.code === 1 && /game\.purr:\d+:\d+: error: /.test(made.said)) refused++;
            else wrong = `purrc ended with ${made.code}\n${made.said}`;
        } else {
            const checked = await run(clang, ["-std=c17", "-fsyntax-only", "-Wall", "-Wextra", "-Wpedantic", "-Werror", "-D_CRT_SECURE_NO_WARNINGS",
                "-ferror-limit=3", `-I${path.join(root, "engine/include")}`, `-I${out}`, path.join(out, "game.c")]);
            if (checked.code) wrong = checked.said;
            else compiled++;
        }
        if (wrong !== null) {
            failed++;
            console.log(`FAILED ${name}\n${text}${wrong.trim().split("\n").slice(0, 10).join("\n")}\n`);
        }
        fs.rmSync(out, { recursive: true, force: true });
    }
}
try {
    await Promise.all(Array.from({ length: Math.min(8, os.cpus().length) }, worker));
} finally {
    fs.rmSync(scratch, { recursive: true, force: true });
}
console.log(`${games.length} games: ${compiled} compile, ${refused} refused by purrc, ${failed} failed`);
// (A change of the language's that had purrc refuse them all would leave nothing tested)
process.exit(failed || (!only && compiled < games.length / 2) ? 1 : 0);
