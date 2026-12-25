#!/usr/bin/env node
// Shared cross-frontend behavioral conformance runner & world-hash comparator.
//
//   node tools/conformance.mjs --list [--frontend <id>] [--root <tree>]
//   node tools/conformance.mjs --check [--root <tree>]
//   node tools/conformance.mjs --run [--frontend <id>] [--scenario <Cxx>] [--ctest-preset <preset>]
//                                    [--purr <path>] [--report <out.json>] [--dry-run] [--root <tree>]
//   node tools/conformance.mjs --compare <report1.json> <report2.json> [...]

import { spawnSync } from "node:child_process";
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { loadFrontends, validateRegistry } from "./frontends.mjs";

const DEFAULT_ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "..");
const CONFORMANCE_PREFIX = "PURR_CONFORMANCE ";

export function parseConformanceLines(output, errors = []) {
    const records = [];
    for (const rawLine of String(output || "").split(/\r?\n/)) {
        const idx = rawLine.indexOf(CONFORMANCE_PREFIX);
        if (idx < 0) continue;
        const jsonPart = rawLine.slice(idx + CONFORMANCE_PREFIX.length).trim();
        try {
            const rec = JSON.parse(jsonPart);
            if (validRecord(rec)) {
                records.push(rec);
            } else errors.push("invalid PURR_CONFORMANCE record: " + jsonPart);
        } catch {
            errors.push("invalid PURR_CONFORMANCE JSON: " + jsonPart);
        }
    }
    return records;
}

function validRecord(r) {
    return r && typeof r.scenario === "string" && r.scenario.trim() &&
        typeof r.frontend === "string" && r.frontend.trim() && typeof r.pass === "boolean" &&
        (r.ticks === undefined || (Number.isSafeInteger(r.ticks) && r.ticks >= 0)) &&
        (r.worldHash === undefined || (typeof r.worldHash === "string" && /^(?:0x)?[0-9a-f]{1,16}$/i.test(r.worldHash)));
}

export function compareReports(records, { requirePairs = true } = {}) {
    const failures = [];
    const byKey = new Map();

    for (const r of records) {
        if (!validRecord(r)) {
            failures.push("invalid conformance record: " + JSON.stringify(r));
            continue;
        }
        if (r.pass === false) {
            failures.push(`${r.frontend}/${r.scenario}: reported pass=false${r.reason ? ` (${r.reason})` : ""}`);
        }
        if (typeof r.worldHash === "string" && r.worldHash.length > 0) {
            const key = `${r.scenario}@${r.ticks ?? "any"}`;
            if (!byKey.has(key)) byKey.set(key, []);
            const worldHash = "0x" + r.worldHash.toLowerCase().replace(/^0x/, "").padStart(16, "0");
            byKey.get(key).push({ frontend: r.frontend, worldHash, ticks: r.ticks });
        }
    }

    if (requirePairs && !byKey.size) failures.push("no runtime worldHash records to compare");
    const comparisons = [];
    for (const [key, entries] of byKey.entries()) {
        const distinct = new Map();
        for (const e of entries) {
            if (!distinct.has(e.worldHash)) distinct.set(e.worldHash, []);
            distinct.get(e.worldHash).push(e.frontend);
        }
        if (distinct.size === 1 && new Set(entries.map(e => e.frontend)).size < 2) {
            if (requirePairs) failures.push(key + ": need hashes from at least two distinct frontends");
            continue;
        }
        const match = distinct.size === 1;
        comparisons.push({ key, match, entries });
        if (!match) {
            const detail = [...distinct.entries()].map(([h, f]) => `${f.join(",")}=${h}`).join(" vs ");
            failures.push(`worldHash mismatch on ${key}: ${detail}`);
        }
    }

    return { ok: failures.length === 0, comparisons, failures };
}

export function checkConformance(root = DEFAULT_ROOT) {
    const base = validateRegistry(root);
    const errors = [...base.errors];
    if (errors.length > 0) return { errors, catalog: base.catalog, registry: base.registry };

    const { catalog, registry } = base;
    // Check pinned hashes across frontends if any scenario pins one
    const pinned = [];
    for (const fe of registry.frontends) {
        for (const c of catalog.conformance) {
            const entry = fe.conformance[c.id];
            if (entry?.worldHash) {
                pinned.push({ scenario: c.id, frontend: fe.id, pass: true, ticks: entry.ticks, worldHash: entry.worldHash });
            }
        }
    }
    if (pinned.length > 0) {
        const cmp = compareReports(pinned, { requirePairs: false });
        errors.push(...cmp.failures);
    }
    return { errors, catalog, registry };
}

function pad(str, len) {
    return str.length >= len ? str : str + " ".repeat(len - str.length);
}

export function formatConformanceMatrix(catalog, registry, filterFrontend) {
    const frontends = filterFrontend
        ? registry.frontends.filter((f) => f.id === filterFrontend)
        : registry.frontends;
    if (frontends.length === 0) throw new Error(`unknown frontend '${filterFrontend}'`);

    const lines = [];
    lines.push("PurrNet Cheetah: Behavioral Conformance (C01-C11)");
    lines.push("");
    const header = [pad("Scenario", 32), ...frontends.map((f) => pad(f.id, 12)), "Behavior"].join("  ");
    lines.push(header);
    lines.push("-".repeat(Math.min(header.length + 36, 120)));
    for (const c of catalog.conformance) {
        const cells = frontends.map((fe) => pad(fe.conformance[c.id]?.status || "missing", 12));
        lines.push([pad(`T${c.tier} ${c.id}`, 32), ...cells, c.title].join("  "));
    }
    return lines.join("\n");
}

const WEB_RUN_COVERED = new Set([
    "web/tests/view_want.mjs",
    "web/tests/wheel_meshes.mjs",
    "web/tests/bench.mjs",
    "web/tests/fetch.mjs",
    "web/tests/lower.mjs",
    "web/tests/app.mjs",
    "web/tests/typescript.mjs",
    "web/tests/arena.mjs",
    "web/tests/physics3d.mjs",
    "web/tests/physics2d.mjs",
    "web/tests/wheels.mjs",
]);

const WEB_NEEDS_PURR = new Set([
    "web/tests/run.mjs",
    "web/tests/lower.mjs",
    "web/tests/app.mjs",
    "web/tests/typescript.mjs",
    "web/tests/arena.mjs",
    "web/tests/physics3d.mjs",
    "web/tests/physics2d.mjs",
    "web/tests/wheels.mjs",
]);

export function resolveInvocations(root, fe, scenarioFilter, opts = {}, seenShared = new Set()) {
    const { ctestPreset, purr, purrc, godot, dotnet, unityEditor, purrnet, work } = opts;
    const scenarios = Object.entries(fe.conformance || {}).filter(([id, entry]) => {
        if (scenarioFilter && id !== scenarioFilter) return false;
        return entry.status === "done" || entry.status === "partial";
    });
    const testRefs = new Set();
    for (const [, entry] of scenarios) {
        for (const t of entry.tests || []) testRefs.add(t);
    }

    const invocations = [];
    // Direct executable Node scripts registered as tests (e.g. web/tests/fetch.mjs, tests/conformance/c05/run_c05.mjs)
    let directScripts = [...testRefs].filter((t) => t.endsWith(".mjs"));
    const ctestNames = [...testRefs].filter((t) => t.startsWith("purr_"));
    // The Unity registry also names projects and C# fixture directories.
    // Route the projects through their actual editor runners.
    if (testRefs.has("unity/Demo")) directScripts.push("unity/tests/demo.mjs");
    if (testRefs.has("unity/tests/transports")) directScripts.push("unity/tests/transports.mjs");
    const projects = ["unity/Physics", "unity/Physics2D"].filter(p => testRefs.has(p));
    directScripts.push(...projects);
    if (fe.id === "unity" && [...testRefs].some(t => t.startsWith("identity-") || t.startsWith("compiler/csharp/tests/"))) {
        for (let i = 1; i <= 8; ++i) ctestNames.push("purr_csharp_" + i);
    }

    // Avoid duplicate web runs: web/tests/run.mjs runs all sub-scripts in WEB_RUN_COVERED.
    // - For full frontend runs (no scenarioFilter) with --purr, keep web/tests/run.mjs and skip sub-scripts.
    // - For targeted --scenario runs, prefer specific sub-scripts over the full umbrella web/tests/run.mjs.
    if (directScripts.includes("web/tests/run.mjs")) {
        const hasSpecific = directScripts.some((s) => WEB_RUN_COVERED.has(s));
        if (scenarioFilter && hasSpecific) {
            directScripts = directScripts.filter((s) => s !== "web/tests/run.mjs");
        } else if (!scenarioFilter && purr) {
            directScripts = directScripts.filter((s) => !WEB_RUN_COVERED.has(s));
        }
    }

    if (ctestPreset && ctestNames.length > 0) {
        const regex = `^(${ctestNames.join("|")})$`;
        invocations.push({
            kind: "ctest",
            label: `${fe.id} ctest (${ctestNames.length} tests)`,
            command: "ctest",
            requiredTests: ctestNames,
            args: ["--preset", ctestPreset, "--no-tests=error", "-V", "--output-on-failure", "-R", regex],
            cwd: root
        });
    } else if (!ctestPreset && ctestNames.length > 0) {
        invocations.push({ kind: "skipped", label: fe.id + " " + ctestNames.join(", "), reason: "requires --ctest-preset <preset>" });
    } else if (ctestPreset && fe.tests?.ctestRegex && !scenarioFilter) {
        invocations.push({
            kind: "ctest",
            label: `${fe.id} ctest (${fe.tests.ctestRegex})`,
            command: "ctest",
            args: ["--preset", ctestPreset, "--no-tests=error", "-V", "--output-on-failure", "-R", fe.tests.ctestRegex],
            cwd: root
        });
    }

    for (const script of directScripts) {
        // Cross-frontend canonical runner: execute once across the whole --run invocation.
        if (script === "tests/conformance/c05/run_c05.mjs") {
            if (seenShared.has(script)) continue;
            seenShared.add(script);
            const args = [join(root, script), "--compare"];
            if (purr) args.push("--purr", resolve(purr));
            if (purrc) args.push("--purrc", resolve(purrc));
            if (godot) args.push("--godot", resolve(godot));
            if (dotnet) args.push("--dotnet");
            invocations.push({
                kind: "node",
                label: `cross-frontend ${script}`,
                command: process.execPath,
                args,
                cwd: root
            });
            continue;
        }

        // Godot C# runtime conformance runner
        if (script === "tests/conformance/godot-csharp/run_godot_csharp.mjs") {
            if (seenShared.has(script)) continue;
            seenShared.add(script);
            const args = [join(root, script)];
            if (purr) args.push("--purr", resolve(purr));
            if (purrc) args.push("--purrc", resolve(purrc));
            if (dotnet) args.push("--dotnet");
            if (scenarioFilter) args.push("--scenario", scenarioFilter);
            invocations.push({
                kind: "node",
                label: `${fe.id} ${script}`,
                command: process.execPath,
                args,
                cwd: root
            });
            continue;
        }

        // Unity editor scripts require explicit editor/work (and purrnet/purr for run.mjs)
        if (projects.includes(script) || (script.startsWith("unity/tests/") && script !== "unity/tests/install.mjs")) {
            const missing = [];
            if (!unityEditor) missing.push("--unity-editor <path>");
            if (!purr) missing.push("--purr <path>");
            if (!purrnet) missing.push("--purrnet <path>");
            if (!work) missing.push("--work <folder>");
            if (missing.length > 0) {
                invocations.push({
                    kind: "skipped",
                    label: `${fe.id} ${script}`,
                    reason: `requires ${missing.join(", ")}`
                });
                continue;
            }
            invocations.push({
                kind: "node",
                label: `${fe.id} ${script}`,
                command: process.execPath,
                args: [
                    join(root, projects.includes(script) ? "unity/tests/run.mjs" : script),
                    ...(projects.includes(script) ? ["--project", join(root, script)] : []),
                    "--editor", resolve(unityEditor),
                    "--purr", resolve(purr),
                    "--purrnet", resolve(purrnet),
                    "--work", resolve(work),
                ],
                cwd: root
            });
            continue;
        }

        if (script === "unity/tests/install.mjs") {
            const missing = [];
            if (!unityEditor) missing.push("--unity-editor <path>");
            if (!work) missing.push("--work <folder>");
            if (missing.length > 0) {
                invocations.push({
                    kind: "skipped",
                    label: `${fe.id} ${script}`,
                    reason: `requires ${missing.join(", ")}`
                });
                continue;
            }
            invocations.push({
                kind: "node",
                label: `${fe.id} ${script}`,
                command: process.execPath,
                args: [join(root, script), "--editor", resolve(unityEditor), "--work", resolve(work)],
                cwd: root
            });
            continue;
        }

        const needsPurr = WEB_NEEDS_PURR.has(script);
        if (needsPurr && !purr) {
            invocations.push({
                kind: "skipped",
                label: `${fe.id} ${script}`,
                reason: "requires --purr <path>"
            });
            continue;
        }
        const args = [join(root, script)];
        if (needsPurr && purr) args.push("--purr", resolve(purr));
        invocations.push({
            kind: "node",
            label: `${fe.id} ${script}`,
            command: process.execPath,
            args,
            cwd: root
        });
    }

    if (invocations.length === 0) {
        invocations.push({
            kind: "skipped",
            label: `${fe.id}${scenarioFilter ? "/" + scenarioFilter : ""}`,
            reason: ctestPreset
                ? "no matching runnable test registered for this filter"
                : "pass --ctest-preset <preset> and/or --purr <path> to execute engine/ctest suites"
        });
    }
    return invocations;
}

// A successful CTest exit can mean a subset matched, or every test skipped.
export function checkCTestResults(output, required = []) {
    const passed = new Set();
    const failures = [];
    for (const [, name, status] of output.matchAll(/^\s*\d+\/\d+ Test\s+#\d+: (\S+)\s+\.*\s*(.*)$/gm)) {
        if (status.startsWith("Passed")) passed.add(name);
        else failures.push(name + " did not pass: " + status.trim());
    }
    if (!passed.size) failures.push("CTest reported no passing tests");
    for (const name of required) {
        if (!passed.has(name)) failures.push("missing passing CTest result for " + name);
    }
    return failures;
}

export function planConformanceRuns(root, registry, opts = {}) {
    const frontends = opts.frontend
        ? registry.frontends.filter((f) => f.id === opts.frontend)
        : registry.frontends;
    const seenShared = new Set();
    const planned = [];
    for (const fe of frontends) {
        planned.push(...resolveInvocations(root, fe, opts.scenario, opts, seenShared));
    }
    return planned;
}

export function formatReportSummary(records, cmp, catalog) {
    if (!records || records.length === 0) return "";
    const frontends = [...new Set(records.map((r) => r.frontend))];
    const catalogOrder = new Map((catalog?.conformance || []).map((c, i) => [c.id, i]));
    const scenarios = [...new Set(records.map((r) => r.scenario))].sort((a, b) => {
        const ia = catalogOrder.has(a) ? catalogOrder.get(a) : 999;
        const ib = catalogOrder.has(b) ? catalogOrder.get(b) : 999;
        return ia !== ib ? ia - ib : a.localeCompare(b);
    });
    const mismatchedScenarios = new Set(
        (cmp?.comparisons || []).filter((c) => !c.match).map((c) => c.key.split("@")[0])
    );

    const grid = new Map();
    for (const r of records) {
        const k = `${r.scenario}\0${r.frontend}`;
        const prev = grid.get(k);
        if (r.pass === false) grid.set(k, "FAIL");
        else if (prev !== "FAIL") grid.set(k, mismatchedScenarios.has(r.scenario) ? "MISMATCH" : "PASS");
    }

    const colW = Math.max(10, ...frontends.map((f) => f.length));
    const scW = Math.max(32, ...scenarios.map((s) => s.length));
    const lines = [];
    lines.push("Conformance Run Summary");
    const header = [pad("Scenario", scW), ...frontends.map((f) => pad(f, colW))].join("  ");
    lines.push(header);
    lines.push("-".repeat(header.length));
    for (const sc of scenarios) {
        const cells = frontends.map((fe) => pad(grid.get(`${sc}\0${fe}`) || "-", colW));
        lines.push([pad(sc, scW), ...cells].join("  "));
    }
    return lines.join("\n");
}

function parseArgs(argv) {
    const opts = { mode: null, root: DEFAULT_ROOT, compareFiles: [], dryRun: false, dotnet: false };
    for (let i = 0; i < argv.length; i++) {
        const a = argv[i];
        if (a === "--list") opts.mode = "list";
        else if (a === "--check") opts.mode = "check";
        else if (a === "--run") opts.mode = "run";
        else if (a === "--compare") {
            opts.mode = "compare";
            while (argv[i + 1] && !argv[i + 1].startsWith("-")) opts.compareFiles.push(argv[++i]);
        } else if (a === "--frontend") opts.frontend = argv[++i];
        else if (a === "--scenario") opts.scenario = argv[++i];
        else if (a === "--ctest-preset") opts.ctestPreset = argv[++i];
        else if (a === "--purr") opts.purr = argv[++i];
        else if (a === "--purrc") opts.purrc = argv[++i];
        else if (a === "--godot") opts.godot = argv[++i];
        else if (a === "--dotnet") opts.dotnet = true;
        else if (a === "--unity-editor") opts.unityEditor = argv[++i];
        else if (a === "--purrnet") opts.purrnet = argv[++i];
        else if (a === "--work") opts.work = argv[++i];
        else if (a === "--report") opts.report = argv[++i];
        else if (a === "--dry-run") opts.dryRun = true;
        else if (a === "--root") opts.root = resolve(argv[++i]);
        else if (a === "--help" || a === "-h") opts.mode = "help";
        else throw new Error(`unknown argument '${a}'`);
    }
    return opts;
}

function main() {
    let opts;
    try {
        opts = parseArgs(process.argv.slice(2));
    } catch (err) {
        console.error(`conformance: ${err.message}`);
        process.exit(2);
    }

    if (!opts.mode || opts.mode === "help") {
        console.log(`Usage:
  node tools/conformance.mjs --list [--frontend <id>] [--root <tree>]
  node tools/conformance.mjs --check [--root <tree>]
  node tools/conformance.mjs --run [--frontend <id>] [--scenario <Cxx>] [--ctest-preset <preset>]
                                   [--purr <path>] [--purrc <path>] [--godot <path>] [--dotnet]
                                   [--unity-editor <path>] [--purrnet <path>] [--work <folder>]
                                   [--report <out.json>] [--dry-run]
  node tools/conformance.mjs --compare <report1.json> <report2.json> [...]`);
        process.exit(0);
    }

    if (opts.mode === "check") {
        const res = checkConformance(opts.root);
        for (const e of res.errors) console.error(`conformance: ${e}`);
        if (res.errors.length > 0) {
            console.error(`conformance: ${res.errors.length} problem(s).`);
            process.exit(1);
        }
        console.log(`Conformance metadata valid (${res.catalog.conformance.length} scenarios across ${res.registry.frontends.length} frontends). No tests executed.`);
        return;
    }

    if (opts.mode === "list") {
        const { catalog, registry } = loadFrontends(opts.root);
        console.log(formatConformanceMatrix(catalog, registry, opts.frontend));
        return;
    }

    if (opts.mode === "compare") {
        if (opts.compareFiles.length === 0) {
            console.error("conformance: --compare requires at least one report JSON file");
            process.exit(2);
        }
        const records = [];
        for (const f of opts.compareFiles) {
            const data = JSON.parse(readFileSync(resolve(f), "utf8"));
            const rows = Array.isArray(data) ? data : data?.records;
            if (!Array.isArray(rows) || !rows.length || data.ok === false || data.dryRun) {
                console.error(`conformance: ${f} is a failed, dry-run or empty report`);
                process.exit(1);
            }
            records.push(...rows);
        }
        const res = compareReports(records);
        let catalog = null;
        try { catalog = loadFrontends(opts.root).catalog; } catch { /* optional */ }
        const summary = formatReportSummary(records.filter(validRecord), res, catalog);
        if (summary) console.log("\n" + summary + "\n");
        for (const cmp of res.comparisons) {
            const list = cmp.entries.map((e) => `${e.frontend}=${e.worldHash}`).join(", ");
            console.log(`[${cmp.match ? "MATCH" : "MISMATCH"}] ${cmp.key}: ${list}`);
        }
        for (const fail of res.failures) console.error(`conformance: ${fail}`);
        if (!res.ok) process.exit(1);
        console.log(`Conformance comparison passed (${records.length} record(s), ${res.comparisons.length} hash group(s)).`);
        return;
    }

    if (opts.mode === "run") {
        const { catalog, registry } = loadFrontends(opts.root);
        if (opts.scenario && !catalog.conformance.some((c) => c.id === opts.scenario)) {
            console.error(`conformance: unknown scenario '${opts.scenario}'`);
            process.exit(2);
        }
        const frontends = opts.frontend
            ? registry.frontends.filter((f) => f.id === opts.frontend)
            : registry.frontends;
        if (frontends.length === 0) {
            console.error(`conformance: unknown frontend '${opts.frontend}'`);
            process.exit(2);
        }

        const records = [];
        const failures = [];
        const executed = [];
        const env = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };
        const invocations = planConformanceRuns(opts.root, registry, opts);

        for (const inv of invocations) {
            if (inv.kind === "skipped") {
                console.log(`[SKIP] ${inv.label}: ${inv.reason}`);
                if (!opts.dryRun) failures.push(inv.label + ": " + inv.reason);
                continue;
            }
            console.log(`[RUN]  ${inv.label}: ${inv.command} ${inv.args.join(" ")}`);
            if (opts.dryRun) continue;
            const proc = spawnSync(inv.command, inv.args, { cwd: inv.cwd, env, encoding: "utf8", maxBuffer: 64 * 1024 * 1024 });
            if (proc.stdout) process.stdout.write(proc.stdout);
            if (proc.stderr) process.stderr.write(proc.stderr);
            executed.push(inv.label);
            const before = failures.length;
            const parsed = parseConformanceLines(proc.stdout, failures);
            records.push(...parsed);
            if (proc.status !== 0) {
                failures.push(`${inv.label} exited with code ${proc.status ?? proc.error?.message}`);
            } else if (inv.kind === "ctest") {
                failures.push(...checkCTestResults(proc.stdout, inv.requiredTests));
            } else if (/^SKIPPED:/m.test(proc.stdout)) {
                failures.push(inv.label + " skipped execution");
            }
            if (failures.length === before && !parsed.some(r => !r.pass)) console.log(`[PASS] ${inv.label}`);
        }

        const cmp = compareReports(records, { requirePairs: false });
        if (!opts.dryRun && !executed.length) failures.push("no tests executed");
        failures.push(...cmp.failures);
        if (!opts.dryRun) {
            const summary = formatReportSummary(records, cmp, catalog);
            if (summary) console.log("\n" + summary + "\n");
            for (const c of cmp.comparisons) {
                const list = c.entries.map((e) => `${e.frontend}=${e.worldHash}`).join(", ");
                console.log(`[${c.match ? "MATCH" : "MISMATCH"}] ${c.key}: ${list}`);
            }
        }
        for (const fail of failures) console.error(`conformance: ${fail}`);
        if (opts.report) {
            const report = { ok: !opts.dryRun && !failures.length, dryRun: opts.dryRun, executed, failures, records, comparisons: cmp.comparisons };
            writeFileSync(resolve(opts.report), JSON.stringify(report, null, 2) + "\n");
        }
        if (failures.length) process.exit(1);
    }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(fileURLToPath(import.meta.url))) {
    main();
}
