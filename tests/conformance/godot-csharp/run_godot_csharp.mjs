#!/usr/bin/env node
// Runtime behavioral conformance runner for Godot 4 .NET (C#) (`godot-csharp`):
// lowers real Godot C# scenarios via `purr-cs --host godot`, compiles each into a native embed DLL
// via `purr unity`, executes each through `purr_godot_csharp_embed_host` (purr/embed.h + purr/embed_view.h),
// and emits PURR_CONFORMANCE JSON lines for C01-C04, C07-C09, and C11.
//
// Usage:
//   node tests/conformance/godot-csharp/run_godot_csharp.mjs
//        [--purr <path>] [--purrc <path>] [--host <embed_host>] [--purr-cs <dll>]
//        [--scenario <C01_lifecycle|...>] [--dotnet] [--keep-temp]

import { spawn, spawnSync } from "node:child_process";
import { copyFileSync, existsSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { createPurrLay } from "../../../platform/tests/purrlay_local.mjs";

const HERE = dirname(fileURLToPath(import.meta.url));
const ROOT = resolve(HERE, "..", "..", "..");
const QUIET_ENV = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };

const SCENARIOS = [
    { id: "C01_lifecycle", code: "C01", csDir: join(HERE, "cases", "c01_lifecycle") },
    { id: "C02_commands_ownership", code: "C02", csDir: join(HERE, "cases", "c02_commands_ownership") },
    { id: "C03_events_local_verified", code: "C03", csDir: join(HERE, "cases", "c03_events_local_verified") },
    { id: "C04_refs_queries_inheritance", code: "C04", csDir: join(HERE, "cases", "c04_refs_queries_inheritance") },
    {
        id: "C07_arena_multiplayer",
        code: "C07",
        csDir: join(ROOT, "godot", "DemoCSharp"),
        scenePurr: join(HERE, "cases", "c07_arena", "scene.purr"),
        pkg: "box3d",
        multiplayer: true,
    },
    {
        id: "C08_physics_3d",
        code: "C08",
        csDir: join(HERE, "cases", "c08_physics3d"),
        scenePurr: join(HERE, "cases", "c08_physics3d", "scene.purr"),
        pkg: "box3d",
    },
    {
        id: "C09_physics_2d",
        code: "C09",
        csDir: join(HERE, "cases", "c09_physics2d"),
        scenePurr: join(HERE, "cases", "c09_physics2d", "scene.purr"),
        pkg: "box2d",
    },
    { id: "C11_frame_perf", code: "C11", csDir: join(HERE, "cases", "c11_frame_perf") },
];

function parseArgs(argv) {
    const opts = { purr: null, purrc: null, host: null, purrCs: null, scenario: null, dotnet: false, keepTemp: false };
    for (let i = 0; i < argv.length; i++) {
        const a = argv[i];
        if (a === "--purr") opts.purr = resolve(argv[++i]);
        else if (a === "--purrc") opts.purrc = resolve(argv[++i]);
        else if (a === "--host") opts.host = resolve(argv[++i]);
        else if (a === "--purr-cs") opts.purrCs = resolve(argv[++i]);
        else if (a === "--scenario") opts.scenario = argv[++i];
        else if (a === "--dotnet") opts.dotnet = true;
        else if (a === "--keep-temp") opts.keepTemp = true;
        else throw new Error(`unknown argument '${a}'`);
    }
    return opts;
}

function findExe(name, candidates) {
    const exe = process.platform === "win32" ? `${name}.exe` : name;
    for (const base of candidates) {
        if (!base) continue;
        const p = base.endsWith(exe) || base.endsWith(".dll") ? base : join(base, exe);
        if (existsSync(p)) return p;
    }
    return null;
}

function isCompletePurrInstall(prefix) {
    const exe = process.platform === "win32" ? "purr.exe" : "purr";
    const bin = join(prefix, "bin", exe);
    if (!existsSync(bin) || !existsSync(join(prefix, "include", "purr"))) return false;
    if (process.platform === "win32" && !existsSync(join(prefix, "mingw"))) return false;
    return true;
}

function findPurr(opt) {
    if (opt && existsSync(opt)) return opt;
    const exe = process.platform === "win32" ? "purr.exe" : "purr";
    const prefixes = [
        process.env.PURR_TEST_INSTALLATION,
        join(ROOT, "build", "purr-install"),
        join(ROOT, "build", "dist", "purr"),
    ].filter(Boolean);
    for (const p of prefixes) {
        if (isCompletePurrInstall(p)) return join(p, "bin", exe);
    }
    return null;
}

function findHost(opt) {
    if (opt && existsSync(opt)) return opt;
    return findExe("purr_godot_csharp_embed_host", [
        join(ROOT, "build", "sanitize", "bin"),
        join(ROOT, "build", "release", "bin"),
        join(ROOT, "build", "debug", "bin"),
    ]);
}

function findPurrCs(opt, workDir) {
    if (opt && existsSync(opt)) return opt;
    const candidates = [
        join(ROOT, "build", "sanitize", "compiler", "tests", "csharp", "purr-cs.dll"),
        join(ROOT, "build", "release", "compiler", "tests", "csharp", "purr-cs.dll"),
        join(ROOT, "compiler", "csharp", "Cli", "bin", "Release", "net8.0", "purr-cs.dll"),
        join(ROOT, "compiler", "csharp", "Cli", "bin", "Debug", "net8.0", "purr-cs.dll"),
    ];
    for (const c of candidates) if (existsSync(c)) return c;
    const outDir = join(workDir, "purr-cs-bin");
    const built = spawnSync(
        "dotnet",
        ["build", join(ROOT, "compiler", "csharp", "Cli"), "-c", "Release", "-o", outDir, "--nologo", "-v", "q"],
        { cwd: ROOT, env: QUIET_ENV, encoding: "utf8" }
    );
    if (built.status !== 0) {
        throw new Error(`dotnet build purr-cs failed:\n${built.stdout}\n${built.stderr}`);
    }
    return join(outDir, "purr-cs.dll");
}

function buildEmbedDll(purrCsDll, purrBin, workDir, sc) {
    const srcDir = join(workDir, sc.code, "src");
    const outDir = join(workDir, sc.code, "dll");
    mkdirSync(srcDir, { recursive: true });
    mkdirSync(outDir, { recursive: true });

    const gamePurr = join(srcDir, "game.purr");
    const lower = spawnSync("dotnet", [purrCsDll, "--host", "godot", sc.csDir, "-o", gamePurr], {
        cwd: ROOT,
        env: QUIET_ENV,
        encoding: "utf8",
    });
    if (lower.status !== 0 || !existsSync(gamePurr)) {
        return { ok: false, reason: `purr-cs failed on ${sc.id}:\n${lower.stdout}\n${lower.stderr}` };
    }
    if (sc.scenePurr) {
        copyFileSync(sc.scenePurr, join(srcDir, "scene.purr"));
    }
    if (sc.pkg) {
        writeFileSync(join(srcDir, "purr.packages"), `${sc.pkg}\n`, "utf8");
    }

    const built = spawnSync(purrBin, ["unity", srcDir, "-o", outDir], {
        cwd: ROOT,
        env: QUIET_ENV,
        encoding: "utf8",
        timeout: 180000,
    });
    if (built.status !== 0) {
        return { ok: false, reason: `purr unity build failed on ${sc.id}:\n${built.stdout}\n${built.stderr}` };
    }
    return { ok: true, dllDir: outDir };
}

async function runMultiplayerC07(hostExe, dllDir) {
    const purrlay = await createPurrLay();
    try {
        const hostOut = [];
        const joinOut = [];
        const hostProc = spawn(
            hostExe,
            ["--scenario", "C07_host", "--library-dir", dllDir, "--relay", purrlay.url],
            { cwd: ROOT, env: QUIET_ENV, stdio: ["ignore", "pipe", "pipe"] }
        );

        let roomResolve, roomReject;
        const roomPromise = new Promise((res, rej) => {
            roomResolve = res;
            roomReject = rej;
        });
        let roomFound = false;

        hostProc.stdout.setEncoding("utf8");
        hostProc.stderr.setEncoding("utf8");
        hostProc.stdout.on("data", (chunk) => {
            hostOut.push(chunk);
            if (!roomFound) {
                const m = /ROOM\s+(\S+)/.exec(hostOut.join(""));
                if (m) {
                    roomFound = true;
                    roomResolve(m[1]);
                }
            }
        });
        hostProc.stderr.on("data", (chunk) => hostOut.push(chunk));

        const hostDone = new Promise((res) => hostProc.on("exit", (code) => {
            if (!roomFound) roomReject(new Error(`host exited early (${code}): ${hostOut.join("")}`));
            res(code ?? 1);
        }));

        const roomCode = await Promise.race([
            roomPromise,
            new Promise((_, rej) => setTimeout(() => rej(new Error(`timed out waiting for host room code:\n${hostOut.join("")}`)), 20000)),
        ]);
        const room = purrlay.rooms.get(roomCode);

        const joinProc = spawn(
            hostExe,
            ["--scenario", "C07_join", "--library-dir", dllDir, "--relay", purrlay.url, "--room", roomCode],
            { cwd: ROOT, env: QUIET_ENV, stdio: ["ignore", "pipe", "pipe"] }
        );
        joinProc.stdout.setEncoding("utf8");
        joinProc.stderr.setEncoding("utf8");
        joinProc.stdout.on("data", (c) => joinOut.push(c));
        joinProc.stderr.on("data", (c) => joinOut.push(c));
        const joinDone = new Promise((res) => joinProc.on("exit", (code) => res(code ?? 1)));

        const [hostCode, joinCode] = await Promise.all([hostDone, joinDone]);
        const bytesOk = Boolean(room && room.bytesIn > 0 && room.bytesOut > 0);
        const migrated = Boolean(room && room.generation >= 1);
        const pass = hostCode === 0 && joinCode === 0 && bytesOk;
        const detail = pass
            ? `${room.bytesIn}B in / ${room.bytesOut}B out (migrated=${migrated})`
            : `host=${hostCode} join=${joinCode} bytesOk=${bytesOk}\n--- host ---\n${hostOut.join("")}\n--- join ---\n${joinOut.join("")}`;
        return { pass, detail };
    } finally {
        purrlay.close();
    }
}

async function main() {
    const opts = parseArgs(process.argv.slice(2));
    const purrBin = findPurr(opts.purr);
    const hostExe = findHost(opts.host);

    if (!purrBin) {
        console.log("SKIPPED: no installed checkout purr found (pass --purr <path> or install to build/purr-install)");
        process.exit(0);
    }
    if (!hostExe) {
        console.log("SKIPPED: purr_godot_csharp_embed_host not built (cmake --build --preset release --target purr_godot_csharp_embed_host)");
        process.exit(0);
    }

    const selected = opts.scenario
        ? SCENARIOS.filter((s) => s.id === opts.scenario || s.code === opts.scenario)
        : SCENARIOS;
    if (selected.length === 0) {
        console.error(`godot-csharp conformance: unknown scenario '${opts.scenario}'`);
        process.exit(2);
    }

    const workDir = mkdtempSync(join(tmpdir(), "purr-godot-cs-conf-"));
    let failed = 0;

    try {
        const purrCsDll = findPurrCs(opts.purrCs, workDir);
        console.log(`=== Godot C# Behavioral Conformance (${selected.length} scenario(s)) ===`);
        console.log(`Tools: purr=${purrBin}, purr-cs=${purrCsDll}, host=${hostExe}`);

        for (const sc of selected) {
            const built = buildEmbedDll(purrCsDll, purrBin, workDir, sc);
            if (!built.ok) {
                failed++;
                console.error(`[FAIL] ${sc.id}: ${built.reason}`);
                console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: sc.id, frontend: "godot-csharp", pass: false, reason: built.reason.split("\n")[0] })}`);
                continue;
            }

            if (sc.multiplayer) {
                try {
                    const res = await runMultiplayerC07(hostExe, built.dllDir);
                    if (res.pass) {
                        console.log(`[PASS] ${sc.id} (${res.detail})`);
                        console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: sc.id, frontend: "godot-csharp", pass: true })}`);
                    } else {
                        failed++;
                        console.error(`[FAIL] ${sc.id}: ${res.detail}`);
                        console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: sc.id, frontend: "godot-csharp", pass: false, reason: "2-peer multiplayer failed" })}`);
                    }
                } catch (err) {
                    failed++;
                    console.error(`[FAIL] ${sc.id}: ${err.message}`);
                    console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: sc.id, frontend: "godot-csharp", pass: false, reason: err.message })}`);
                }
                continue;
            }

            const run = spawnSync(hostExe, ["--scenario", sc.code, "--library-dir", built.dllDir], {
                cwd: ROOT,
                env: QUIET_ENV,
                encoding: "utf8",
                timeout: 120000,
            });
            if (run.stdout) process.stdout.write(run.stdout);
            if (run.stderr) process.stderr.write(run.stderr);
            if (run.status === 0) {
                console.log(`[PASS] ${sc.id}`);
            } else {
                failed++;
                console.error(`[FAIL] ${sc.id} exited with code ${run.status ?? run.error?.message}`);
                console.log(`PURR_CONFORMANCE ${JSON.stringify({ scenario: sc.id, frontend: "godot-csharp", pass: false, reason: `exited with code ${run.status}` })}`);
            }
        }
    } finally {
        if (!opts.keepTemp) rmSync(workDir, { recursive: true, force: true });
    }

    if (failed > 0) {
        console.error(`godot-csharp conformance: ${failed} scenario(s) failed.`);
        process.exit(1);
    }
    console.log(`godot-csharp conformance: all ${selected.length} scenario(s) passed.`);
}

main().catch((err) => {
    console.error(err.stack ?? err);
    process.exit(1);
});
