// Native ECS timing history.
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { cpus, release } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { isDeepStrictEqual, parseArgs } from "node:util";

const root = fileURLToPath(new URL("../", import.meta.url));
const sizes = [1000, 10000, 100000];
const phases = ["tick", "hash", "snapshot"];
const ranks = [50, 95, 99];
const env = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };

export function summarize(times, samples) {
    if (!Array.isArray(times) || times.length !== samples || times.some(row =>
        !Array.isArray(row) || row.length !== phases.length || row.some(t => !Number.isSafeInteger(t) || t < 0))) {
        throw Error("Incomplete or invalid ECS timing data");
    }
    return Object.fromEntries(phases.map((phase, i) => {
        const sorted = times.map(row => row[i]).sort((a, b) => a - b);
        return [phase, Object.fromEntries(ranks.map(p => ["p" + p, sorted[Math.ceil(p * samples / 100) - 1]]))];
    }));
}

export function compare(current, baseline) {
    if (!isDeepStrictEqual(current.context, baseline.context)) {
        throw Error("Incompatible baseline. Compare the same hardware, compiler, build flags, workload and sample counts.");
    }
    if (baseline.results?.length !== sizes.length) throw Error("Incomplete baseline");
    return current.results.map(({ entities, digest, ns }, i) => {
        const previous = baseline.results[i];
        if (entities !== previous.entities || digest !== previous.digest) {
            throw Error("Different simulation results at " + entities + " entities. Check determinism before comparing speed.");
        }
        const percent = {};
        for (const phase of phases) {
            percent[phase] = {};
            for (const rank of ranks) {
                const key = "p" + rank;
                const before = previous.ns?.[phase]?.[key];
                if (!Number.isSafeInteger(before) || before < 0) throw Error("Invalid baseline timing");
                percent[phase][key] = before === 0 ? null : Number(((ns[phase][key] / before - 1) * 100).toFixed(2));
            }
        }
        return { entities, percent };
    });
}

function measure() {
    const cwd = root;
    const run = (command, ...args) => execFileSync(command, args, { cwd, env, encoding: "utf8", windowsHide: true }).trim();
    const cache = join(root, "build/release/CMakeCache.txt");
    if (!existsSync(cache)) run("cmake", "--preset", "release");
    run("cmake", "--build", "--preset", "release", "--target", "purr_perf_ecs");
    const config = readFileSync(cache, "utf8");
    const setting = name => config.match(new RegExp("^" + name + ":[^=]+=(.*)$", "m"))?.[1];
    if (setting("CMAKE_BUILD_TYPE") !== "RelWithDebInfo" || setting("PURR_SANITIZE") !== "OFF" ||
        setting("PURR_SANITIZE_THREAD") !== "OFF") throw Error("Use an unsanitized native release preset");
    const revision = run("git", "rev-parse", "HEAD");
    const dirty = Boolean(run("git", "status", "--porcelain"));
    const started = new Date().toISOString();
    const exe = join(root, "build/release/bin/purr_perf_ecs" + (process.platform === "win32" ? ".exe" : ""));
    const [header, ...rows] = run(exe).split(/\r?\n/).map(line => JSON.parse(line));
    if (!Number.isSafeInteger(header.samples) || header.samples < 100 || rows.length !== sizes.length) {
        throw Error("Missing ECS measurements");
    }
    const source = createHash("sha256");
    for (const ext of ["c", "purr"]) {
        source.update(readFileSync(join(root, "compiler/tests/e2e/perf_ecs." + ext), "utf8").replaceAll("\r\n", "\n"));
    }
    const cpu = cpus();
    const context = {
        schema: 1, workload: source.digest("hex"), threads: 1,
        platform: process.platform, os: release(), arch: process.arch, cpu: cpu[0]?.model, logicalCpus: cpu.length,
        ...header, flags: [setting("CMAKE_C_FLAGS"), setting("CMAKE_C_FLAGS_RELWITHDEBINFO")],
    };
    const results = rows.map(({ entities, digest, times }, i) => {
        if (entities !== sizes[i] || !/^[0-9a-f]{16}$/.test(digest)) throw Error("Invalid ECS workload result");
        return { entities, digest, ns: summarize(times, header.samples) };
    });
    return { started, revision, dirty, context, results };
}

function main() {
    const { values } = parseArgs({ options: { out: { type: "string" }, baseline: { type: "string" } } });
    const baseline = values.baseline && JSON.parse(readFileSync(values.baseline, "utf8"));
    const result = measure();
    if (baseline) {
        result.baseline = { revision: baseline.revision, started: baseline.started, deltas: compare(result, baseline) };
    }
    const filename = result.started.replaceAll(":", "-") + "-" + result.revision.slice(0, 10) + ".json";
    const output = values.out ? resolve(values.out) : join(root, "build/performance", filename);
    mkdirSync(dirname(output), { recursive: true });
    writeFileSync(output, JSON.stringify(result, null, 2) + "\n", { flag: "wx" });
    console.log("Entities   Phase       p50 / p95 / p99 in ns" + (baseline ? " (change vs baseline)" : ""));
    for (const [i, row] of result.results.entries()) {
        for (const phase of phases) {
            const fields = ranks.map(p => {
                const key = "p" + p;
                const delta = result.baseline?.deltas[i].percent[phase][key];
                return row.ns[phase][key] + (delta == null ? "" : ` (${delta >= 0 ? "+" : ""}${delta}%)`);
            });
            console.log(String(row.entities).padEnd(11) + phase.padEnd(12) + fields.join(" / "));
        }
    }
    console.log(output + (result.dirty ? " (working tree has changes)" : ""));
}

if (resolve(process.argv[1] ?? "") === fileURLToPath(import.meta.url)) main();
