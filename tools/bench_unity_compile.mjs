// Measures incremental compile latency of the Unity edit/Play hot-reload pipeline:
//   1. `purr unity` on a minimal 1-script Unity project: cold, unchanged, 1-line body edit, layout edit.
//   2. (Optional, with --unity-data <Editor/Data>) Roslyn `csc.dll` + the shipped PurrAnalyzer on a 1-script
//      and a 101-script assembly (1 simulated + 100 plain), cold vs warm `-shared -debug-`.
//
// Usage:
//   node tools/bench_unity_compile.mjs --purr <path/to/purr> [--rounds 7] [--unity-data <Editor/Data>] [--native-helper]
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { performance } from "node:perf_hooks";
import { fileURLToPath } from "node:url";

const repo = dirname(dirname(fileURLToPath(import.meta.url)));

function parseArgs(argv) {
    const out = { purr: null, rounds: 7, unityData: null, nativeHelper: false };
    for (let i = 2; i < argv.length; i++) {
        if (argv[i] === "--purr" && i + 1 < argv.length) out.purr = resolve(argv[++i]);
        else if (argv[i] === "--rounds" && i + 1 < argv.length) out.rounds = Math.max(1, Number(argv[++i]) || 7);
        else if (argv[i] === "--unity-data" && i + 1 < argv.length) out.unityData = resolve(argv[++i]);
        else if (argv[i] === "--native-helper") out.nativeHelper = true;
        else {
            console.error(`usage: node tools/bench_unity_compile.mjs --purr <purr> [--rounds N] [--unity-data <Editor/Data>] [--native-helper]`);
            process.exit(2);
        }
    }
    if (!out.purr || !existsSync(out.purr)) {
        console.error(`--purr is required and must point to an installed purr executable`);
        process.exit(2);
    }
    return out;
}

function stats(values) {
    const sorted = [...values].sort((a, b) => a - b);
    const mid = sorted.length >> 1;
    const median = sorted.length % 2 ? sorted[mid] : (sorted[mid - 1] + sorted[mid]) / 2;
    return { min: sorted[0], median, max: sorted[sorted.length - 1] };
}

function fmt(s) {
    return `median ${s.median.toFixed(1)} ms (min ${s.min.toFixed(1)}, max ${s.max.toFixed(1)})`;
}

function runTimed(exe, args, cwd, env) {
    const t0 = performance.now();
    const res = spawnSync(exe, args, { cwd, env, windowsHide: true, encoding: "utf8" });
    const ms = performance.now() - t0;
    if (res.status !== 0) {
        throw new Error(`${exe} ${args.join(" ")} failed (exit ${res.status}):\n${res.stdout}\n${res.stderr}`);
    }
    return { ms, stdout: res.stdout, stderr: res.stderr };
}

function benchPurrUnity(purr, rounds, root, nativeHelper) {
    const project = join(root, "tiny-unity");
    mkdirSync(join(project, "Assets"), { recursive: true });
    mkdirSync(join(project, "ProjectSettings"), { recursive: true });
    writeFileSync(join(project, "ProjectSettings", "ProjectVersion.txt"), "m_EditorVersion: 6000.0.0f1\n");
    const gameFile = join(project, "Assets", "Game.purr");
    const writeGame = (step, extraField = "") =>
        writeFileSync(gameFile, `scene Main { }\nsingleton Counter { int value;${extraField} }\nsystem Tick(mut Counter c) { c.value += ${step}; }\n`);

    const env = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };
    const args = ["unity", "Assets", "-o", "Library/Purr", "--assets", "Assets"];
    const outDir = join(project, "Library", "Purr");
    const libExt = process.platform === "win32" ? ".dll" : process.platform === "darwin" ? ".dylib" : ".so";

    if (nativeHelper) {
        // Change just the shared callee. Count affected game objects separately from the build identity.
        args.push("--dev", "--batch");
        const build = step => {
            writeFileSync(gameFile, `scene Main { }
float Height(float x, float scale) { return x * scale + ${step}.0; }
[Native] void Scale(mut List<float> xs, float factor) {
    for (int i = 0; i < xs.count; i++) xs[i] = Height(xs[i], factor);
}
[Native] float Sample(float x) { return Height(x, 2.0); }
`);
            return runTimed(purr, args, project, env).ms;
        };
        build(1);
        build(2);
        const objects = readdirSync(outDir).filter(f => /^game.*\.o$/.test(f) && f !== "game_identity.o");
        const stamps = () => objects.map(f => statSync(join(outDir, f), { bigint: true }).mtimeNs);
        const times = [], changed = [];
        for (let i = 0; i < rounds; i++) {
            const before = stamps();
            times.push(build(3 + i));
            const rebuilt = stamps().filter((stamp, j) => stamp !== before[j]).length;
            if (!rebuilt) throw new Error("No generated game object changed after editing Height");
            changed.push(rebuilt);
        }
        console.log(`[purr unity] Native helper edit (${rounds} rounds) ${fmt(stats(times))}`);
        console.log(`  game objects rebuilt out of ${objects.length} (excluding identity) ${changed.join(", ")}`);
        return;
    }

    writeGame(1);
    const cold = runTimed(purr, args, project, env).ms;
    // Settle the second build that writes components.json if needed, then time unchanged
    runTimed(purr, args, project, env);

    const unchanged = [];
    for (let i = 0; i < rounds; i++) {
        const r = runTimed(purr, args, project, env);
        if (!r.stdout.includes("nothing changed")) throw new Error(`expected unchanged build:\n${r.stdout}`);
        unchanged.push(r.ms);
    }

    const embedPath = join(outDir, `purr_embed${libExt}`);
    const mapPath = join(outDir, "unity.json");
    const embedBefore = statSync(embedPath, { bigint: true }).mtimeNs;
    const mapBefore = statSync(mapPath, { bigint: true }).mtimeNs;

    // Warm one body edit so PCH is guaranteed ready, then measure N body edits
    writeGame(2);
    runTimed(purr, args, project, env);
    const bodyEdits = [];
    for (let i = 0; i < rounds; i++) {
        writeGame(10 + i);
        bodyEdits.push(runTimed(purr, args, project, env).ms);
    }
    const embedUnchanged = statSync(embedPath, { bigint: true }).mtimeNs === embedBefore;
    const mapUnchanged = statSync(mapPath, { bigint: true }).mtimeNs === mapBefore;

    const dlls = readdirSync(outDir).filter(f => /^game-\d+\./.test(f) && f.endsWith(libExt));
    const dllSize = dlls.length ? statSync(join(outDir, dlls.at(-1))).size : 0;
    const pdbName = dlls.length ? dlls.at(-1).replace(/\.dll$/i, ".pdb") : "";
    const pdbSize = pdbName && existsSync(join(outDir, pdbName)) ? statSync(join(outDir, pdbName)).size : 0;

    const layoutEdits = [];
    for (let i = 0; i < rounds; i++) {
        writeGame(100 + i, ` int f${i};`);
        layoutEdits.push(runTimed(purr, args, project, env).ms);
    }

    console.log(`[purr unity] 1-script Unity project (${rounds} rounds each):`);
    console.log(`  cold build:       ${cold.toFixed(1)} ms`);
    console.log(`  unchanged: ${fmt(stats(unchanged))}`);
    console.log(`  1-line body edit: ${fmt(stats(bodyEdits))} (purr_embed reused=${embedUnchanged}, unity.json untouched=${mapUnchanged})`);
    console.log(`  layout edit:      ${fmt(stats(layoutEdits))}`);
    if (dllSize) {
        const pdbText = pdbSize ? `, PDB ${(pdbSize / 1024).toFixed(0)} KiB` : "";
        console.log(`  output size:      game${libExt} ${(dllSize / 1024).toFixed(0)} KiB${pdbText}`);
    }
}

function findUnder(dir, name) {
    if (!existsSync(dir)) return null;
    for (const entry of readdirSync(dir, { withFileTypes: true })) {
        const full = join(dir, entry.name);
        if (entry.isFile() && entry.name.toLowerCase() === name.toLowerCase()) return full;
        if (entry.isDirectory()) {
            const hit = findUnder(full, name);
            if (hit) return hit;
        }
    }
    return null;
}

function benchCSharpAnalyzer(unityData, rounds, root) {
    const dotnet = join(unityData, "NetCoreRuntime", process.platform === "win32" ? "dotnet.exe" : "dotnet");
    const csc = findUnder(join(unityData, "DotNetSdk"), "csc.dll") ?? findUnder(join(unityData, "DotNetSdkRoslyn"), "csc.dll");
    const analyzer = join(repo, "unity", "dev.purrnet.cheetah", "Runtime", "Api", "Analyzer", "PurrNet.Cheetah.CSharp.Analyzer.dll");
    const refDir = join(unityData, "NetStandard", "ref", "2.1.0");
    if (!existsSync(dotnet) || !csc || !existsSync(analyzer) || !existsSync(refDir)) {
        throw new Error(`missing Unity .NET/Roslyn files under ${unityData} (dotnet=${dotnet}, csc=${csc})`);
    }
    const work = join(root, "csc-bench");
    // (where a compile of Unity's keeps what it lowered, not this machine's)
    const env = { ...process.env, PURR_LOWERED: join(work, "lowered") };
    mkdirSync(join(work, "Library", "Purr", "csharp"), { recursive: true });
    mkdirSync(join(work, "out"), { recursive: true });

    // Compile a minimal API stub DLL containing the PurrNet.Cheetah markers + UnityEngine.MonoBehaviour
    const refs = readdirSync(refDir).filter(f => f.endsWith(".dll")).map(f => `-r:"${join(refDir, f)}"`);
    const apiSrc = join(work, "ApiStub.cs");
    const apiDll = join(work, "out", "ApiStub.dll");
    writeFileSync(apiSrc, `
namespace UnityEngine { public class Object {} public class Component : Object {} public class Behaviour : Component {} public class MonoBehaviour : Behaviour {} }
namespace PurrNet.Cheetah {
    public interface IComponent {}
    public class SimulatedIdentity : UnityEngine.MonoBehaviour {}
    [System.AttributeUsage(System.AttributeTargets.Method)] public sealed class SimulateAttribute : System.Attribute {}
}
`);
    const apiRsp = join(work, "api.rsp");
    writeFileSync(apiRsp, [...refs, "-nostdlib", "-noconfig", "-t:library", `-out:"${apiDll}"`, `"${apiSrc}"`].join("\n") + "\n");
    runTimed(dotnet, ["exec", csc, `@${apiRsp}`], work, env);

    const addFile = join(work, "Game.UnityAdditionalFile.txt");
    writeFileSync(addFile, work + "\n");

    const pipe = `purr-bench-${process.pid}`;
    for (const plainCount of [0, 100]) {
        const dir = join(work, `case-${plainCount}`);
        mkdirSync(dir, { recursive: true });
        const simFile = join(dir, "Sim.cs");
        const sources = [simFile];
        for (let i = 0; i < plainCount; i++) {
            const p = join(dir, `Plain${i}.cs`);
            writeFileSync(p, `public class Plain${i} { public int Compute(int x) { int s = x; for (int k = 0; k < 8; k++) s = (s * 31) ^ (k + ${i}); return s; } }\n`);
            sources.push(p);
        }
        const writeSim = (v) => writeFileSync(simFile, `using PurrNet.Cheetah;\npublic class Mover : SimulatedIdentity { public int x; [Simulate] void Tick() { x += ${v}; } }\n`);
        const baseLines = [
            ...refs, `-r:"${apiDll}"`, "-nostdlib", "-noconfig", "-t:library", "-define:UNITY_EDITOR",
            `-a:"${analyzer}"`, `-additionalfile:"${addFile}"`,
            `-out:"${join(work, "out", `Game${plainCount}.dll`)}"`,
            ...sources.map(s => `"${s}"`),
        ];
        const coldRsp = join(work, `cold-${plainCount}.rsp`);
        const fastRsp = join(work, `fast-${plainCount}.rsp`);
        writeFileSync(coldRsp, [...baseLines, "-debug:portable"].join("\n") + "\n");
        writeFileSync(fastRsp, [...baseLines, "-debug-"].join("\n") + "\n");

        const coldTimes = [];
        for (let i = 0; i < Math.min(rounds, 5); i++) {
            writeSim(i + 1);
            coldTimes.push(runTimed(dotnet, ["exec", csc, `@${coldRsp}`], work, env).ms);
        }
        // Warm VBCSCompiler once
        writeSim(100);
        runTimed(dotnet, ["exec", csc, `-shared:${pipe}`, `@${fastRsp}`], work, env);
        const warmTimes = [];
        for (let i = 0; i < rounds; i++) {
            writeSim(200 + i);
            warmTimes.push(runTimed(dotnet, ["exec", csc, `-shared:${pipe}`, `@${fastRsp}`], work, env).ms);
        }
        console.log(`[csc + PurrAnalyzer] ${plainCount + 1} scripts (1 simulated + ${plainCount} plain):`);
        console.log(`  cold csc (-debug:portable):    ${fmt(stats(coldTimes))}`);
        console.log(`  warm -shared -debug-:          ${fmt(stats(warmTimes))}`);
    }
    // Shut down our temporary VBCSCompiler pipe cleanly
    const vbcs = findUnder(join(unityData, "DotNetSdk"), "VBCSCompiler.dll") ?? findUnder(join(unityData, "DotNetSdkRoslyn"), "VBCSCompiler.dll");
    if (vbcs) spawnSync(dotnet, ["exec", vbcs, `-shutdown`, `-pipename:${pipe}`], { windowsHide: true });
}

const opts = parseArgs(process.argv);
const root = mkdtempSync(join(tmpdir(), "purr-bench-unity-"));
try {
    benchPurrUnity(opts.purr, opts.rounds, root, opts.nativeHelper);
    if (opts.unityData) benchCSharpAnalyzer(opts.unityData, opts.rounds, root);
} finally {
    rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
