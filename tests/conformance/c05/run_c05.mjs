#!/usr/bin/env node
// Canonical cross-frontend runner for C05_determinism_math (tests/conformance/c05/).
//
// Usage:
//   node tests/conformance/c05/run_c05.mjs [--purr <path>] [--purrc <path>] [--godot <path>]
//                                          [--dotnet] [--compare] [--report <out.json>]
//                                          [--ticks 120] [--seed 12345] [--keep-temp]
//
// Always sets PURR_HIDDEN=1 and PURR_EXTERNAL_DIRS="" for child processes.

import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { findDefaultGodot, lowerCSharp, lowerWebTypeScript, lowerGodotGDScript, lowerUnreal } from "../lower.mjs";
import { compareReports, parseConformanceLines } from "../../../tools/conformance.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = resolve(HERE, "..", "..", "..");
const SCENARIO = "C05_determinism_math";
const ORBITER_SCENARIO = "C05_determinism_math:orbiter_state";
const RANDOM_PROBE_SCENARIO = "C05_determinism_math:random_probe_state";
const DEFAULT_TICKS = 120;
const DEFAULT_SEED = 12345;
const QUIET_ENV = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };

const REQUIRED_FILES = [
    "README.md",
    "reference.purr",
    "C05.cs",
    "C05RandomProbe.cs",
    "C05Godot.cs",
    "C05GodotRandomProbe.cs",
    "c05.gd",
    "c05_random_probe.gd",
    "c05.ts",
    "C05.h",
    "run_c05.mjs",
];

// Read-only probes appended ONLY to a temporary copy when checking bit-exact C05Orbiter and
// C05RandomProbe state across frontends whose raw engine worldHash differs (e.g. Godot's
// GodotSource/GodotBuilt and FillMain spawner, Unreal's A<Name> classes and ASimulatedActor).
function makeStateProbes(targetTicks) {
    return `
// Temporary read-only C05 state digest probes (never part of the raw worldHash run).
system C05_StateProbe(C05Orbiter orbiter, Transform transform)
{
    if (orbiter.ticks < 1 || orbiter.ticks > ${targetTicks}) return;
    int px = Math.AsInt(transform.localPosition.x);
    int py = Math.AsInt(transform.localPosition.y);
    int pz = Math.AsInt(transform.localPosition.z);
    int vx = Math.AsInt(orbiter.velocity.x);
    int vy = Math.AsInt(orbiter.velocity.y);
    int vz = Math.AsInt(orbiter.velocity.z);
    int ph = Math.AsInt(orbiter.phase);
    int en = Math.AsInt(orbiter.energy);
    Debug.Log($"C05_ORBITER_BITS {px} {py} {pz} {vx} {vy} {vz} {ph} {en} {orbiter.rng} {orbiter.ticks}");
}

system C05_RandomStateProbe(C05RandomProbe probe)
{
    if (probe.rolls < 1 || probe.rolls > ${targetTicks}) return;
    int sm = Math.AsInt(probe.sum);
    int lr = Math.AsInt(probe.lastRoll);
    Debug.Log($"C05_RANDOM_BITS {sm} {lr} {probe.rolls}");
}
`;
}

const UNREAL_LEVEL = `
event(EarlySpawned) C05Orbiter_Setup(with Main)
{
    Spawn(ASimulatedActor, AC05Orbiter, Transform { localPosition = float3(1.5, 0.25, -0.75) });
    Spawn(ASimulatedActor, AC05RandomProbe, Transform);
}
`;

// Compute 64-bit FNV-1a hex digest from signed 32-bit integer words (matching tests/test_crossplatform.c).
function fnv1a64Words(words) {
    let h = 0xcbf29ce484222325n;
    const prime = 0x100000001b3n;
    const mask = 0xffffffffffffffffn;
    for (const w of words) {
        const u = BigInt(w >>> 0);
        for (let i = 0; i < 4; i++) {
            const byte = (u >> BigInt(8 * i)) & 0xffn;
            h = ((h ^ byte) * prime) & mask;
        }
    }
    return `0x${h.toString(16).padStart(16, "0")}`;
}

// Parse a PURRTIME v3 streamed recording (platform/include/purr/recording.h) and return the
// exact 64-bit engine purr_world_hash(w) recorded at each tick.
export function parseRecordingWorldHashes(buf) {
    if (buf.length < 72 || buf.subarray(0, 8).toString("ascii") !== "PURRTIME") {
        throw new Error("not a PURRTIME recording");
    }
    let off = 8;
    const readU32 = () => {
        if (off + 4 > buf.length) throw new Error("unexpected EOF in recording header");
        const v = buf.readUInt32LE(off);
        off += 4;
        return v;
    };
    const readU64 = () => {
        if (off + 8 > buf.length) throw new Error("unexpected EOF in recording");
        const v = buf.readBigUInt64LE(off);
        off += 8;
        return v;
    };

    const version = readU32();
    const layoutHash = readU64();
    off += 32; // simulation SHA-256
    const tickRate = readU32();
    const player = readU32();
    const startTick = readU32();
    const packed = readU32();
    const layoutSize = readU32();
    off += layoutSize;

    // Two world blobs: packed form + optional raw layout form (platform/include/purr/recording.h:52-71)
    for (let form = 0; form < 2; form++) {
        const size = readU32();
        off += size;
    }

    const byTick = new Map();
    if (version === 3) {
        while (off + 4 <= buf.length) {
            const recSize = readU32();
            if (recSize === 0) break;
            if (off + recSize > buf.length) break;
            if (recSize >= 16) {
                const tick = buf.readUInt32LE(off);
                // record[0..3]=tick, record[4..7]=frame_size, record[8..15]=worldHash
                const hash = buf.readBigUInt64LE(off + 8);
                byTick.set(tick, `0x${hash.toString(16).padStart(16, "0")}`);
            }
            off += recSize;
        }
    } else {
        throw new Error(`unsupported PURRTIME version ${version} (expected 3)`);
    }

    return { version, layoutHash: `0x${layoutHash.toString(16).padStart(16, "0")}`, tickRate, player, startTick, packed, byTick };
}

function parseArgs(argv) {
    const opts = {
        purr: null,
        purrc: null,
        godot: null,
        dotnet: false,
        compare: false,
        report: null,
        ticks: DEFAULT_TICKS,
        seed: DEFAULT_SEED,
        keepTemp: false,
        help: false,
    };
    for (let i = 0; i < argv.length; i++) {
        const a = argv[i];
        if (a === "--purr") opts.purr = resolve(argv[++i]);
        else if (a === "--purrc") opts.purrc = resolve(argv[++i]);
        else if (a === "--godot") opts.godot = resolve(argv[++i]);
        else if (a === "--dotnet") opts.dotnet = true;
        else if (a === "--compare") opts.compare = true;
        else if (a === "--report") opts.report = resolve(argv[++i]);
        else if (a === "--ticks") opts.ticks = Number(argv[++i]);
        else if (a === "--seed") opts.seed = Number(argv[++i]);
        else if (a === "--keep-temp") opts.keepTemp = true;
        else if (a === "--help" || a === "-h") opts.help = true;
        else throw new Error(`unknown argument '${a}'`);
    }
    if (!Number.isSafeInteger(opts.ticks) || opts.ticks < 1) throw new Error("--ticks must be a positive integer");
    if (!Number.isSafeInteger(opts.seed) || opts.seed < 0) throw new Error("--seed must be a nonnegative integer");
    return opts;
}

function findCheckoutBinary(baseName) {
    const exe = process.platform === "win32" ? `${baseName}.exe` : baseName;
    if (baseName === "purr") {
        const prefixes = [
            process.env.PURR_TEST_INSTALLATION,
            join(ROOT, "build", "purr-install"),
            join(ROOT, "build", "dist", "purr"),
        ].filter(Boolean);
        for (const p of prefixes) {
            const bin = join(p, "bin", exe);
            if (existsSync(bin) && existsSync(join(p, "include", "purr"))
                && (process.platform !== "win32" || existsSync(join(p, "mingw")))) return bin;
        }
        return null;
    }
    const candidates = [
        join(ROOT, "build", "sanitize", "bin", exe),
        join(ROOT, "build", "release", "bin", exe),
    ];
    for (const c of candidates) {
        if (existsSync(c)) return c;
    }
    return null;
}

function checkFixtures() {
    const errors = [];
    for (const f of REQUIRED_FILES) {
        const p = join(HERE, f);
        if (!existsSync(p)) errors.push(`missing required fixture file: ${f}`);
    }
    if (errors.length > 0) return errors;

    const texts = {
        reference: readFileSync(join(HERE, "reference.purr"), "utf8"),
        unity: readFileSync(join(HERE, "C05.cs"), "utf8"),
        "godot-csharp": readFileSync(join(HERE, "C05Godot.cs"), "utf8"),
        godot: readFileSync(join(HERE, "c05.gd"), "utf8"),
        web: readFileSync(join(HERE, "c05.ts"), "utf8"),
        unreal: readFileSync(join(HERE, "C05.h"), "utf8"),
    };
    const unityRandomSrc = readFileSync(join(HERE, "C05RandomProbe.cs"), "utf8");
    const godotCSharpRandomSrc = readFileSync(join(HERE, "C05GodotRandomProbe.cs"), "utf8");
    const godotRandomSrc = readFileSync(join(HERE, "c05_random_probe.gd"), "utf8");

    // Every frontend must declare C05Orbiter with identical fields in identical order and constants.
    const requiredFields = ["velocity", "phase", "energy", "rng", "ticks"];
    for (const [id, src] of Object.entries(texts)) {
        if (!src.includes("C05Orbiter")) errors.push(`${id}: missing C05Orbiter declaration`);
        let prevIdx = -1;
        for (const field of requiredFields) {
            const m = new RegExp(`\\b${field}\\b`).exec(src.slice(Math.max(0, prevIdx)));
            if (!m) {
                errors.push(`${id}: missing field '${field}' in expected declaration order`);
            } else {
                prevIdx = Math.max(0, prevIdx) + m.index + field.length;
            }
        }
        if (!src.includes("12345") || !src.includes("1103515245")) {
            errors.push(`${id}: missing canonical LCG constants (1103515245, 12345)`);
        }
    }

    // Every frontend and the reference must declare C05RandomProbe
    // with identical fields (sum, lastRoll, rolls) and match Random.
    const randomSources = {
        reference: texts.reference,
        unity: unityRandomSrc,
        "godot-csharp": godotCSharpRandomSrc,
        web: texts.web,
        godot: godotRandomSrc,
        unreal: texts.unreal,
    };
    const randomFields = ["sum", "lastRoll", "rolls"];
    for (const [id, src] of Object.entries(randomSources)) {
        if (!src.includes("C05RandomProbe")) {
            errors.push(`${id}: missing C05RandomProbe declaration`);
        }
        let prevIdx = -1;
        for (const field of randomFields) {
            const m = new RegExp(`\\b${field}\\b`).exec(src.slice(Math.max(0, prevIdx)));
            if (!m) {
                errors.push(`${id}: C05RandomProbe missing field '${field}' in expected declaration order`);
            } else {
                prevIdx = Math.max(0, prevIdx) + m.index + field.length;
            }
        }
    }
    if (!texts.reference.includes("Random.NextFloat()")) errors.push("reference: missing Random.NextFloat()");
    if (!unityRandomSrc.includes("UnityEngine.Random.value")) errors.push("unity: missing UnityEngine.Random.value in C05RandomProbe.cs");
    if (!godotCSharpRandomSrc.includes("GD.Randf()")) errors.push("godot-csharp: missing GD.Randf() in C05GodotRandomProbe.cs");
    if (!texts.web.includes("Math.random()")) errors.push("web: missing Math.random()");
    if (!godotRandomSrc.includes("randf()")) errors.push("godot: missing randf() in c05_random_probe.gd");
    if (!texts.unreal.includes("Match::FRand()")) errors.push("unreal: missing Match::FRand()");

    return errors;
}

function checkLowering(result, godot = false, prefix = "") {
    if (result.status !== "ok") return result;
    const { purr } = result;
    const checks = [
        `component ${prefix}C05Orbiter`, `component ${prefix}C05RandomProbe`,
        `system ${prefix}C05Orbiter_Tick`, `system ${prefix}C05RandomProbe_Tick`, "Random.NextFloat()",
    ];
    if (!godot) checks.push("event(EarlySpawned) C05Orbiter_Setup");
    for (const needle of checks) {
        if (!purr.includes(needle)) return { status: "failed", reason: `lowered Purr missing expected '${needle}'` };
    }
    if (!godot) return result;
    return {
        ...result,
        randProbe: "SUPPORTED",
        injectsGodotComponents: purr.includes("component GodotSource") || purr.includes("GodotBuilt"),
    };
}

function checkWithPurrc(purrcBin, purrPath, label) {
    const res = spawnSync(purrcBin, ["--schedule", purrPath], {
        env: QUIET_ENV,
        encoding: "utf8",
        timeout: 60000,
    });
    const combined = `${res.stdout || ""}\n${res.stderr || ""}`;
    if (res.status !== 0) {
        return { ok: false, reason: `purrc --schedule failed on ${label}:\n${combined}` };
    }
    return { ok: true };
}

function runWithPurr(purrBin, purrSource, workDir, frontendId, ticks, seed) {
    // 1) Raw unmodified run to extract official engine purr_world_hash(w) at tick <ticks>.
    const rawDir = join(workDir, `run-${frontendId}-raw`);
    mkdirSync(rawDir, { recursive: true });
    writeFileSync(join(rawDir, "game.purr"), purrSource, "utf8");
    const recPath = join(workDir, `run-${frontendId}.recording`);

    // purr run takes a few initial frames before tick 1 starts; add margin so tick `ticks` is always recorded.
    const runFrames = ticks + 16;
    const rawRun = spawnSync(
        purrBin,
        ["run", rawDir, "--frames", String(runFrames), "--seed", String(seed), "--record-match", recPath],
        { cwd: workDir, env: QUIET_ENV, encoding: "utf8", timeout: 180000 }
    );
    if (rawRun.status !== 0) {
        return { ok: false, reason: `purr run failed for ${frontendId} (code ${rawRun.status}):\n${rawRun.stdout}\n${rawRun.stderr}` };
    }
    if (!existsSync(recPath)) {
        return { ok: false, reason: `purr run did not write recording for ${frontendId}` };
    }
    const parsedRec = parseRecordingWorldHashes(readFileSync(recPath));
    const engineWorldHash = parsedRec.byTick.get(ticks);
    if (!engineWorldHash) {
        const seen = [...parsedRec.byTick.keys()];
        return {
            ok: false,
            reason: `recording for ${frontendId} had no hash at tick ${ticks} (saw ticks ${seen[0]}..${seen[seen.length - 1]})`,
        };
    }

    // 2) Probe run (temp copy with read-only C05_StateProbe & C05_RandomStateProbe) to capture
    // bit-exact C05Orbiter and C05RandomProbe fields.
    // Note for Godot: PurrLower names its scene spawner `FillMain`, whereas reference/unity/web
    // name their explicit setup handler `C05Orbiter_Setup`. Because per-entity Random.NextFloat()
    // mixes the entity's causal key (which hashes the spawning EarlySpawned handler's C name),
    // aligning ONLY the spawner name in the temporary probe copy (while leaving Godot's lowered
    // C05Orbiter, C05RandomProbe, C05Orbiter_Tick, and C05RandomProbe_Tick untouched, and never
    // touching the raw worldHash run above) verifies bit-identical Random.NextFloat() parity.
    // Unreal's classes are named A<Name>, and a roll's site hashes the system's name: the prefix alone is taken off.
    const probeDir = join(workDir, `run-${frontendId}-probe`);
    mkdirSync(probeDir, { recursive: true });
    const probeBase = frontendId === "godot"
        ? purrSource.replace("event(EarlySpawned) FillMain(", "event(EarlySpawned) C05Orbiter_Setup(")
        : frontendId === "unreal" ? purrSource.replaceAll(/\bAC05/g, "C05") : purrSource;
    writeFileSync(join(probeDir, "game.purr"), `${probeBase}\n${makeStateProbes(ticks)}`, "utf8");

    const probeRun = spawnSync(
        purrBin,
        ["run", probeDir, "--frames", String(runFrames), "--seed", String(seed)],
        { cwd: workDir, env: QUIET_ENV, encoding: "utf8", timeout: 180000, maxBuffer: 64 * 1024 * 1024 }
    );
    if (probeRun.status !== 0) {
        return { ok: false, reason: `purr probe run failed for ${frontendId} (code ${probeRun.status}):\n${probeRun.stdout}\n${probeRun.stderr}` };
    }
    const probeOut = `${probeRun.stdout || ""}\n${probeRun.stderr || ""}`;
    const orbiter = [], random = [];
    for (const [, kind, values] of probeOut.matchAll(/C05_(ORBITER|RANDOM)_BITS((?:[ \t]+-?\d+)+)/g)) {
        const words = values.trim().split(/\s+/).map(Number);
        const samples = kind === "ORBITER" ? orbiter : random;
        if (words.length !== (kind === "ORBITER" ? 10 : 3) || words.at(-1) !== samples.length + 1) {
            return { ok: false, reason: `${frontendId}: invalid ${kind} sample at tick ${samples.length + 1}: ${values}` };
        }
        samples.push(fnv1a64Words(words));
    }
    if (orbiter.length !== ticks || random.length !== ticks) {
        return { ok: false, reason: `${frontendId}: expected ${ticks} probe samples, got orbiter=${orbiter.length}, random=${random.length}` };
    }
    const hashes = [];
    for (let tick = 1; tick <= ticks; ++tick) {
        const hash = parsedRec.byTick.get(tick);
        if (!hash) return { ok: false, reason: `${frontendId}: missing world hash at tick ${tick}` };
        hashes.push(hash);
    }
    return { ok: true, engineWorldHash, orbiterStateHash: orbiter.at(-1), randomProbeStateHash: random.at(-1),
        layoutHash: parsedRec.layoutHash, trajectories: { world: hashes, orbiter, random } };
}

export function compareTrajectory(frontend, reference, hashes) {
    const index = reference.findIndex((hash, i) => hash !== hashes[i]);
    if (index >= 0) return `${frontend}: first hash mismatch at tick ${index + 1}, reference=${reference[index]}, actual=${hashes[index]}`;
    if (reference.length !== hashes.length) return `${frontend}: expected ${reference.length} ticks, got ${hashes.length}`;
    return null;
}

async function main() {
    let opts;
    try {
        opts = parseArgs(process.argv.slice(2));
    } catch (err) {
        console.error(`c05: ${err.message}`);
        process.exit(2);
    }

    if (opts.help) {
        console.log(`Usage:
  node tests/conformance/c05/run_c05.mjs [--purr <path>] [--purrc <path>] [--godot <path>]
                                         [--dotnet] [--compare] [--report <out.json>]
                                         [--ticks 120] [--seed 12345] [--keep-temp]`);
        process.exit(0);
    }

    const purrBin = opts.purr ?? findCheckoutBinary("purr");
    const purrcBin = opts.purrc ?? findCheckoutBinary("purrc");
    const godotBin = opts.godot ?? findDefaultGodot();

    console.log(`=== ${SCENARIO} (ticks=${opts.ticks}, seed=${opts.seed}) ===`);
    console.log(`Tools: purr=${purrBin ?? "none"}, purrc=${purrcBin ?? "none"}, godot=${godotBin ?? "none"}, dotnet=${opts.dotnet ? "enabled" : "auto"}`);

    // 1. Validate fixtures exist and preserve identical schema & constants.
    const fixtureErrors = checkFixtures();
    if (fixtureErrors.length > 0) {
        for (const e of fixtureErrors) console.error(`[FAIL] fixture: ${e}`);
        process.exit(1);
    }
    console.log(`[PASS] fixtures verified (${REQUIRED_FILES.length} files, identical C05Orbiter & C05RandomProbe schemas & constants)`);

    const workDir = mkdtempSync(join(tmpdir(), "purr-c05-"));
    let failed = 0;
    const loweredByFrontend = new Map();
    const details = {};

    try {
        // Reference .purr is always available.
        const refPath = join(HERE, "reference.purr");
        loweredByFrontend.set("reference", {
            purrPath: refPath,
            purr: readFileSync(refPath, "utf8"),
            fullSchema: true,
        });

        // 2. Lower Unity C#.
        const unityRes = checkLowering(lowerCSharp(workDir, [join(HERE, "C05.cs"), join(HERE, "C05RandomProbe.cs")], false, opts.dotnet));
        details.unity = { lowering: unityRes.status, reason: unityRes.reason };
        if (unityRes.status === "ok") {
            console.log("[PASS] unity: C05.cs lowered cleanly via purr-cs");
            loweredByFrontend.set("unity", { purrPath: unityRes.purrPath, purr: unityRes.purr, fullSchema: true });
        } else if (unityRes.status === "skipped") {
            console.log(`[SKIP] unity: ${unityRes.reason}`);
        } else {
            failed++;
            console.error(`[FAIL] unity: ${unityRes.reason}`);
        }

        // 2b. Lower Godot C#.
        const godotCsRes = checkLowering(lowerCSharp(workDir, [join(HERE, "C05Godot.cs"), join(HERE, "C05GodotRandomProbe.cs")], true, opts.dotnet));
        details["godot-csharp"] = { lowering: godotCsRes.status, reason: godotCsRes.reason };
        if (godotCsRes.status === "ok") {
            console.log("[PASS] godot-csharp: C05Godot.cs lowered cleanly via purr-cs --host godot");
            loweredByFrontend.set("godot-csharp", { purrPath: godotCsRes.purrPath, purr: godotCsRes.purr, fullSchema: true });
        } else if (godotCsRes.status === "skipped") {
            console.log(`[SKIP] godot-csharp: ${godotCsRes.reason}`);
        } else {
            failed++;
            console.error(`[FAIL] godot-csharp: ${godotCsRes.reason}`);
        }

        // 3. Lower Web TypeScript.
        const webRes = checkLowering(await lowerWebTypeScript(workDir, join(HERE, "c05.ts"), "c05"));
        details.web = { lowering: webRes.status, reason: webRes.reason };
        if (webRes.status === "ok") {
            console.log("[PASS] web: c05.ts lowered cleanly via @purrnet/vite Frontend");
            loweredByFrontend.set("web", { purrPath: webRes.purrPath, purr: webRes.purr, fullSchema: true });
        } else if (webRes.status === "skipped") {
            console.log(`[SKIP] web: ${webRes.reason}`);
        } else {
            failed++;
            console.error(`[FAIL] web: ${webRes.reason}`);
        }

        // 4. Lower Godot GDScript.
        const godotRes = checkLowering(lowerGodotGDScript(workDir, godotBin,
            [join(HERE, "c05.gd"), join(HERE, "c05_random_probe.gd")], "c05", [
                { name: "C05Orbiter", position: [1.5, 0.25, -0.75] },
                { name: "C05RandomProbe", position: [0, 0, 0] },
            ]), true);
        details.godot = {
            lowering: godotRes.status,
            reason: godotRes.reason,
            randProbe: godotRes.randProbe,
            injectsGodotComponents: godotRes.injectsGodotComponents,
        };
        if (godotRes.status === "ok") {
            console.log(`[PASS] godot: c05.gd + c05_random_probe.gd lowered cleanly via PurrLower (randf probe: ${godotRes.randProbe || "none"})`);
            loweredByFrontend.set("godot", {
                purrPath: godotRes.purrPath,
                purr: godotRes.purr,
                fullSchema: !godotRes.injectsGodotComponents && godotRes.randProbe === "SUPPORTED",
                randProbe: godotRes.randProbe,
            });
        } else if (godotRes.status === "skipped") {
            console.log(`[SKIP] godot: ${godotRes.reason}`);
        } else {
            failed++;
            console.error(`[FAIL] godot: ${godotRes.reason}`);
        }

        // 4b. Lower Unreal C++, and place its two Actors as the editor writes a level's.
        const unrealLowered = lowerUnreal(workDir, purrBin, [join(HERE, "C05.h")], "c05");
        if (unrealLowered.status === "ok") {
            unrealLowered.purr += UNREAL_LEVEL;
            writeFileSync(unrealLowered.purrPath, unrealLowered.purr, "utf8");
        }
        const unrealRes = checkLowering(unrealLowered, false, "A");
        details.unreal = { lowering: unrealRes.status, reason: unrealRes.reason };
        if (unrealRes.status === "ok") {
            console.log("[PASS] unreal: C05.h lowered cleanly via purr unreal");
            loweredByFrontend.set("unreal", { purrPath: unrealRes.purrPath, purr: unrealRes.purr, fullSchema: false });
        } else if (unrealRes.status === "skipped") {
            console.log(`[SKIP] unreal: ${unrealRes.reason}`);
        } else {
            failed++;
            console.error(`[FAIL] unreal: ${unrealRes.reason}`);
        }

        // 5. Optional purrc schedule/type validation on every lowered .purr.
        if (purrcBin) {
            for (const [fe, info] of loweredByFrontend.entries()) {
                const chk = checkWithPurrc(purrcBin, info.purrPath, fe);
                if (chk.ok) {
                    console.log(`[PASS] purrc --schedule (${fe})`);
                } else {
                    failed++;
                    console.error(`[FAIL] ${chk.reason}`);
                }
            }
        } else {
            console.log("[SKIP] purrc: pass --purrc <path> (or build checkout purrc) to compile-check lowered .purr files");
        }

        // 6. Optional headless execution via purr run to capture official worldHash & C05Orbiter bit digest.
        const emittedLines = [];
        let reference;
        if (purrBin) {
            for (const [fe, info] of loweredByFrontend.entries()) {
                const exec = runWithPurr(purrBin, info.purr, workDir, fe, opts.ticks, opts.seed);
                if (!exec.ok) {
                    failed++;
                    console.error(`[FAIL] ${exec.reason}`);
                    const failRec = { scenario: SCENARIO, frontend: fe, pass: false, ticks: opts.ticks, reason: exec.reason };
                    const line = `PURR_CONFORMANCE ${JSON.stringify(failRec)}`;
                    emittedLines.push(line);
                    console.log(line);
                    continue;
                }
                const { trajectories, ...result } = exec;
                details[fe] = { ...(details[fe] || {}), ...result };
                if (fe === "reference") reference = trajectories;
                else if (reference) for (const [name, hashes] of Object.entries(trajectories)) {
                    if (name === "world" && !info.fullSchema) continue;
                    const mismatch = compareTrajectory(fe + "/" + name, reference[name], hashes);
                    if (mismatch) {
                        failed++;
                        console.error("[FAIL] " + mismatch);
                        details[fe].mismatch = mismatch;
                    } else console.log(`[PASS] ${fe}: all ${hashes.length} ${name} hashes match reference`);
                }

                // Full scenario record: raw engine worldHash is directly comparable across reference, unity, web.
                const mainRec = {
                    scenario: SCENARIO,
                    frontend: fe,
                    pass: !details[fe].mismatch,
                    ...(details[fe].mismatch ? { reason: details[fe].mismatch } : {}),
                    ticks: opts.ticks,
                    ...(info.fullSchema ? { worldHash: exec.engineWorldHash } : {}),
                    metrics: {
                        engineWorldHash: exec.engineWorldHash,
                        orbiterStateHash: exec.orbiterStateHash,
                        randomProbeStateHash: exec.randomProbeStateHash,
                        ...(info.randProbe ? { godotRandomProbe: info.randProbe } : {}),
                    },
                };
                const mainLine = `PURR_CONFORMANCE ${JSON.stringify(mainRec)}`;
                emittedLines.push(mainLine);
                console.log(mainLine);

                // Shared C05Orbiter bit-exact state digest across ALL frontends (including Godot).
                const orbiterRec = {
                    scenario: ORBITER_SCENARIO,
                    frontend: fe,
                    pass: true,
                    ticks: opts.ticks,
                    worldHash: exec.orbiterStateHash,
                };
                const orbiterLine = `PURR_CONFORMANCE ${JSON.stringify(orbiterRec)}`;
                emittedLines.push(orbiterLine);
                console.log(orbiterLine);

                // Shared C05RandomProbe bit-exact state digest across ALL frontends (including Godot).
                const randomRec = {
                    scenario: RANDOM_PROBE_SCENARIO,
                    frontend: fe,
                    pass: true,
                    ticks: opts.ticks,
                    worldHash: exec.randomProbeStateHash,
                };
                const randomLine = `PURR_CONFORMANCE ${JSON.stringify(randomRec)}`;
                emittedLines.push(randomLine);
                console.log(randomLine);
            }
        } else {
            console.log("[SKIP] purr run: pass --purr <path> (or build checkout purr) to execute 120 ticks and compare worldHash");
        }

        // 7. Compare all emitted PURR_CONFORMANCE lines via tools/conformance.mjs's compareReports.
        const records = parseConformanceLines(emittedLines.join("\n"));
        const cmp = compareReports(records, { requirePairs: opts.compare });
        for (const group of cmp.comparisons) {
            const list = group.entries.map((e) => `${e.frontend}=${e.worldHash}`).join(", ");
            console.log(`[${group.match ? "MATCH" : "MISMATCH"}] ${group.key}: ${list}`);
        }
        for (const failMsg of cmp.failures) {
            failed++;
            console.error(`[FAIL] compareReports: ${failMsg}`);
        }

        if (opts.compare) {
            for (const fe of ["reference", "unity", "godot-csharp", "web", "godot", "unreal"]) {
                if (!records.some(r => r.frontend === fe && r.scenario === SCENARIO && r.pass)) {
                    failed++;
                    console.error(`[FAIL] --compare requires runtime results from ${fe}. Check the tool paths and lowering messages above.`);
                }
            }
        }

        if (opts.report) {
            writeFileSync(
                opts.report,
                JSON.stringify({ ok: failed === 0, scenario: SCENARIO, ticks: opts.ticks, seed: opts.seed, records, comparisons: cmp.comparisons, details }, null, 2) + "\n",
                "utf8"
            );
            console.log(`Wrote report: ${opts.report}`);
        }

        if (opts.keepTemp) {
            console.log(`Kept temp artifacts in: ${workDir}`);
        }
    } finally {
        if (!opts.keepTemp) {
            rmSync(workDir, { recursive: true, force: true });
        }
    }

    if (failed > 0) {
        console.error(`${SCENARIO}: ${failed} failure(s).`);
        process.exit(1);
    }
    console.log(`${SCENARIO}: ${opts.compare ? "runtime comparison passed" : "smoke check passed"}.`);
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(fileURLToPath(import.meta.url))) {
    await main();
}
