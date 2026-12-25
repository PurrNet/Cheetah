// How long `purr unity` takes on a real Unity project, a step at a time: from nothing (cold), after a line written in a
// simulated class, and after a scene saved. With several purrs their builds alternate, so what else the machine does
// falls on each of them alike.
//
// Give it a copy of a project whose scripts Unity has compiled once (Library/Purr/csharp): it edits the lowered C# and
// the scene and puts them back, and each purr builds into a folder of its own, Library/Purr-<label>.
//
// Usage:
//   node tools/bench_unity_project.mjs <project> --purr [<label>=]<path/to/purr> [--purr ...] [--rounds 5] [--cold 1]
//       [--file Player.cs] [--scene Assets/Level.unity] [--jobs N]
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { performance } from "node:perf_hooks";

function usage(problem) {
    console.error(`${problem}\nusage: node tools/bench_unity_project.mjs <a copy of a project> --purr [label=]<purr> [--purr ...] ` +
        `[--rounds 5] [--cold 1] [--file Player.cs] [--scene Assets/Level.unity] [--jobs N]`);
    process.exit(2);
}

const purrs = [], options = { rounds: 5, cold: 1 };
for (let i = 2; i < process.argv.length; i++) {
    const arg = process.argv[i], value = () => process.argv[++i] ?? usage(`${arg} needs a value`);
    if (arg === "--purr") {
        const [, label, path] = /^(?:([\w-]+)=)?(.+)$/.exec(value());
        purrs.push({ label: label ?? `purr${purrs.length + 1}`, path: resolve(path), builds: new Map() });
    } else if (arg === "--rounds" || arg === "--cold") options[arg.slice(2)] = Number(value());
    else if (arg === "--file" || arg === "--scene" || arg === "--jobs") options[arg.slice(2)] = value();
    else if (arg.startsWith("--") || options.project) usage(`what is ${arg}?`);
    else options.project = resolve(arg);
}
if (!options.project) usage("which project?");
if (!purrs.length) usage("--purr says which purr to time");
for (const p of purrs) if (!existsSync(p.path)) usage(`${p.path} isn't there`);
const lowered = join(options.project, "Library/Purr/csharp");
if (!existsSync(lowered)) usage(`${lowered} isn't there: open the project in Unity once, which lowers its C#`);

const env = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", PURRC_TIMES: "1" };
if (options.jobs) env.PURR_JOBS = options.jobs;

const folderOf = p => `Library/Purr-${p.label}`;

function build(p, kind) {
    mkdirSync(join(options.project, folderOf(p)), { recursive: true });
    const from = performance.now();
    const run = spawnSync(p.path, ["unity", "Assets", "-o", folderOf(p), "--assets", "Assets", "--dev", "--batch"],
        { cwd: options.project, env, encoding: "utf8", windowsHide: true, maxBuffer: 1 << 30 });
    const steps = new Map([["the build", performance.now() - from]]);
    const said = `${run.stdout}${run.stderr}`;
    if (run.status !== 0) throw new Error(`${p.label}, ${kind}: the build failed\n${said.slice(-3000)}`);
    for (const [, name, ms] of said.matchAll(/^purr time: (.+?)\s+([\d.]+) ms/gm)) steps.set(name.trim(), (steps.get(name.trim()) ?? 0) + Number(ms));
    steps.set("files compiled", (said.match(/purr: compiled /g) ?? []).length);
    if (!p.builds.has(kind)) p.builds.set(kind, []);
    p.builds.get(kind).push(steps);
}

// A line of Purr that a line of C# in a method's body became, and the assembly's two files it is in
function findLine() {
    for (const file of readdirSync(lowered).filter(f => f.endsWith(".purr")).map(f => join(lowered, f))) {
        if (!existsSync(`${file}.map`)) continue;
        const text = readFileSync(file, "utf8"), map = readFileSync(`${file}.map`, "utf8"), lines = text.split("\n");
        const entries = map.split("\n").filter(Boolean).map(l => l.split("\t"));
        for (const [line, source] of entries) {
            const n = Number(line) - 1;
            if (!source || (options.file && !source.endsWith(`/${options.file}`)) || !/^ {8}(?!return|local|\[)\S.*;\s*$/.test(lines[n])) continue;
            let head = n;
            while (head > 0 && !/^ {4}\S/.test(lines[head])) head--;
            if (/^ {4}\{/.test(lines[head]) && /\)\s*$/.test(lines[head - 1])) return { file, text, map, lines, entries, n };
        }
    }
    return usage(`no method of ${options.file ?? "the project's"} is in ${lowered}`);
}

// ...and another before it, as a line added to the C# comes out: what follows is a line further down in both
function addLine(at, round) {
    const [, source, sourceLine, column] = at.entries.find(e => Number(e[0]) === at.n + 1);
    const added = `        int purrBench${round} = ${round + 1}; if (purrBench${round} == 0) return;`;
    writeFileSync(at.file, [...at.lines.slice(0, at.n), added, ...at.lines.slice(at.n)].join("\n"));
    const moved = at.entries.map(([line, path, from, c]) =>
        [Number(line) > at.n ? Number(line) + 1 : line, path, path === source && Number(from) >= Number(sourceLine) ? Number(from) + 1 : from, c]);
    const place = moved.findIndex(e => Number(e[0]) > at.n + 1);
    moved.splice(place, 0, [at.n + 1, source, sourceLine, column]);
    writeFileSync(`${at.file}.map`, `${moved.map(e => e.join("\t")).join("\n")}\n`);
}

const line = findLine();
const scene = options.scene && join(options.project, options.scene), saved = scene && readFileSync(scene, "utf8");
const putBack = () => {
    writeFileSync(line.file, line.text);
    writeFileSync(`${line.file}.map`, line.map);
    if (scene) writeFileSync(scene, saved);
};
const all = (kind, turned) => { for (const p of turned ? [...purrs].reverse() : purrs) build(p, kind); };
try {
    for (let i = 0; i < Math.max(1, options.cold); i++) {
        for (const p of purrs) rmSync(join(options.project, folderOf(p)), { recursive: true, force: true });
        all("cold", i % 2);
    }
    for (let i = 0; i < options.rounds; i++) {
        addLine(line, i);
        all("a line written", i % 2);
        putBack();
        all("a line written", !(i % 2));
        if (!scene) continue;
        writeFileSync(scene, saved.replace(/m_LocalPosition: \{x: (-?[\d.]+)/, (_, x) => `m_LocalPosition: {x: ${Number(x) + 0.25 * (i + 1)}`));
        all("a scene saved", i % 2);
        putBack();
        all("a scene saved", !(i % 2));
    }
} finally {
    putBack();
}

const median = values => {
    const sorted = [...values].sort((a, b) => a - b), half = sorted.length >> 1;
    return sorted.length % 2 ? sorted[half] : (sorted[half - 1] + sorted[half]) / 2;
};
for (const kind of new Set(purrs.flatMap(p => [...p.builds.keys()]))) {
    console.log(`\n${`${kind}, ms: median [least] of ${purrs[0].builds.get(kind).length}`.padEnd(52)}${purrs.map(p => p.label.padStart(18)).join("")}`);
    for (const step of new Set(purrs.flatMap(p => p.builds.get(kind).flatMap(b => [...b.keys()])))) {
        const taken = purrs.map(p => p.builds.get(kind).map(b => b.get(step) ?? 0));
        if (step !== "files compiled" && taken.every(t => median(t) < 5)) continue;
        console.log(`  ${step.padEnd(50)}${taken.map(t => `${median(t).toFixed(0)} [${Math.min(...t).toFixed(0)}]`.padStart(18)).join("")}`);
    }
}
