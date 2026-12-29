// What hiding state costs a match's network, many matches at once: the public prediction benchmark's arena, each player
// sent the actors within some tiles of its own (compiler/tests/e2e/visibility_arena_test.c has what is measured).
//   node tools/bench_visibility.mjs [--program <purrc_e2e_visibility_arena>] [--out <results.json>]
//                                   [--against <results.json>] [--only <part of a case's name>] [--jobs <n>]
// Build it first: cmake --build --preset release --target purrc_e2e_visibility_arena. Bytes are the same on every
// machine. Milliseconds are of processes side by side: --jobs 1 on a quiet machine for those.
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const option = (name, otherwise) => {
    const at = process.argv.indexOf(name);
    return at < 0 ? otherwise : process.argv[at + 1];
};
const program = path.resolve(option("--program", path.join(root, "build/release/bin/purrc_e2e_visibility_arena" + (process.platform === "win32" ? ".exe" : ""))));
const only = option("--only", ""), out = option("--out"), against = option("--against");
const jobs = Number(option("--jobs", Math.max(1, Math.min(8, os.cpus().length >> 1))));

// players, actors, sight in tiles (0: everyone is sent everything), round trip in ms, loss in %, seconds
const cases = {
    "all shown": [8, 256, 0, 60, 0, 10],
    "8 of 256": [8, 256, 8, 60, 0, 20],
    "8 of 256, near": [8, 256, 4, 60, 0, 20],
    "8 of 256, far": [8, 256, 14, 60, 0, 10],
    "8 of 256, 20 ms": [8, 256, 8, 20, 0, 20],
    "8 of 256, 170 ms": [8, 256, 8, 170, 0, 20],
    "8 of 256, 2% lost": [8, 256, 8, 60, 2, 20],
    "8 of 256, 170 ms, 5% lost": [8, 256, 8, 170, 5, 20],
    "8 of 1024": [8, 1024, 8, 60, 0, 10],
    "16 of 256": [16, 256, 8, 60, 0, 10],
    "32 of 512": [32, 512, 8, 60, 0, 5],
    "64 of 1024": [64, 1024, 8, 60, 0, 3],
};

function play(name, scenario) {
    return new Promise((resolve, reject) => {
        const child = spawn(program, [], {
            windowsHide: true, env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", PURR_ARENA: scenario.join(" ") },
        });
        let said = "";
        child.stdout.on("data", part => said += part);
        child.stderr.on("data", part => said += part);
        child.on("error", reject);
        child.on("close", code => {
            const line = said.split(/\r?\n/).find(l => l.startsWith("{"));
            if (code !== 0 || !line) reject(new Error(`"${name}" failed (exit ${code}):\n${said}`));
            else resolve(JSON.parse(line));
        });
    });
}

if (!fs.existsSync(program)) {
    console.error(`${program} isn't built. Run: cmake --build --preset release --target purrc_e2e_visibility_arena`);
    process.exit(2);
}
const names = Object.keys(cases).filter(name => name.includes(only));
const results = {}, waiting = [...names].sort((a, b) => cases[b][0] * cases[b][1] - cases[a][0] * cases[a][1]);
let failed = false;
await Promise.all(Array.from({ length: jobs }, async () => {
    for (let name; (name = waiting.shift());) {
        try { results[name] = await play(name, cases[name]); }
        catch (error) { failed = true; console.error(error.message); }
    }
}));

const before = against ? JSON.parse(fs.readFileSync(against, "utf8")) : {};
const columns = [
    ["down", "down", 0], ["up", "up", 0], ["frames", "ticks", 0], ["repairs", "repairs", 0], ["welcomes", "welcome", 0],
    ["taken", "fixes/s", 1], ["again", "again/s", 0], ["lag", "lag", 1], ["lagMost", "most", 0], ["off", "off m", 3],
    ["missing", "missing", 4], ["seen", "seen", 0], ["snapshots", "states", 0], ["serverMs", "srv ms", 1], ["clientMs", "cli ms", 1],
];
const width = 10;
console.log("Bytes a second for one player. ticks, repairs, welcome: what `down` is made of. lag: ticks the confirmed world is\n"
    + "behind the server. off, missing: what was shown against what happened. states: the least a sender of states would send.\n");
console.log("case".padEnd(27) + columns.map(([, title]) => title.padStart(width)).join(""));
for (const name of names) {
    const now = results[name], was = before[name];
    if (!now) continue;
    console.log(name.padEnd(27) + columns.map(([key, , digits]) => now[key].toFixed(digits).padStart(width)).join(""));
    if (was) console.log("  was".padEnd(27) + columns.map(([key, , digits]) => was[key].toFixed(digits).padStart(width)).join("")
        + `   down ${((now.down / was.down - 1) * 100).toFixed(1)}%, up ${((now.up / was.up - 1) * 100).toFixed(1)}%`);
}
if (out) fs.writeFileSync(out, JSON.stringify(results, null, 1) + "\n");
process.exit(failed ? 1 : 0);
