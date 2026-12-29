#!/usr/bin/env node
// Single source of truth checker, parity/todo dashboard, and scaffolder for PurrNet Cheetah frontends
//
//   node tools/frontends.mjs --check [--root <tree>]
//   node tools/frontends.mjs --status [frontend] [--root <tree>]
//   node tools/frontends.mjs --todos [frontend] [--root <tree>]
//   node tools/frontends.mjs --scaffold <id> --name <Name> --lang <Lang> --prefix <PXX> [--root <tree>]

import { existsSync, mkdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const DEFAULT_ROOT = resolve(dirname(fileURLToPath(import.meta.url)), "..");

export function loadFrontends(root = DEFAULT_ROOT) {
    const versionPath = join(root, "VERSION");
    const catalogPath = join(root, "frontends", "catalog.json");
    const registryPath = join(root, "frontends", "registry.json");
    const baseVersion = readFileSync(versionPath, "utf8").trim().split(/\r?\n/)[0].trim();
    const catalog = JSON.parse(readFileSync(catalogPath, "utf8"));
    const registry = JSON.parse(readFileSync(registryPath, "utf8"));
    return { baseVersion, catalog, registry, catalogPath, registryPath };
}

export function readVersionFile(root, vf) {
    const full = join(root, vf.path);
    if (!existsSync(full)) return { ok: false, error: `${vf.path} does not exist` };
    const text = readFileSync(full, "utf8");
    if (vf.format === "json-version") {
        const key = vf.key ?? "version"; // Unreal's .uplugin has it as VersionName
        const version = JSON.parse(text)[key];
        if (typeof version !== "string") return { ok: false, error: `${vf.path} has no string "${key}"` };
        return { ok: true, version };
    }
    if (vf.format === "json-dep") {
        const data = JSON.parse(text);
        const v = data.dependencies?.[vf.dependency];
        if (typeof v !== "string") {
            return { ok: false, error: `${vf.path} has no string dependencies["${vf.dependency}"]` };
        }
        return { ok: true, version: v };
    }
    if (vf.format === "ini-version") {
        const match = text.match(/^version\s*=\s*"([^"]*)"/m);
        if (!match) return { ok: false, error: `${vf.path} has no version="..."` };
        return { ok: true, version: match[1] };
    }
    return { ok: false, error: `${vf.path} has unsupported version format '${vf.format}'` };
}

export function updateVersionText(text, vf, version) {
    if (vf.format === "json-version") {
        const key = vf.key ?? "version";
        const next = text.replace(new RegExp(`("${key}"\\s*:\\s*")[^"]*(")`), `$1${version}$2`);
        if (next === text && !new RegExp(`"${key}"\\s*:\\s*"${escapeRegExp(version)}"`).test(text)) {
            return { ok: false, error: `${vf.path} has no "${key}" to write` };
        }
        return { ok: true, text: next };
    }
    if (vf.format === "json-dep") {
        const key = escapeRegExp(vf.dependency);
        const re = new RegExp(`("${key}"\\s*:\\s*")[^"]*(")`);
        const next = text.replace(re, `$1${version}$2`);
        if (next === text && !new RegExp(`"${key}"\\s*:\\s*"${escapeRegExp(version)}"`).test(text)) {
            return { ok: false, error: `${vf.path} has no "${vf.dependency}" dependency to write` };
        }
        return { ok: true, text: next };
    }
    if (vf.format === "ini-version") {
        const next = text.replace(/^(version\s*=\s*")[^"]*(")/m, `$1${version}$2`);
        if (next === text && !new RegExp(`^version\\s*=\\s*"${escapeRegExp(version)}"`, "m").test(text)) {
            return { ok: false, error: `${vf.path} has no version="..." to write` };
        }
        return { ok: true, text: next };
    }
    return { ok: false, error: `${vf.path} has unsupported version format '${vf.format}'` };
}

function escapeRegExp(s) {
    return s.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
}

function looksLikePath(ref) {
    return typeof ref === "string" && (ref.includes("/") || ref.includes("."));
}

// A setting has one default in every engine: purrc's own (compiler/src/builtins.c), which an engine whose settings page
// shows it writes again. Unity and the web leave a setting out that the game doesn't set, and have purrc's by it.
const SHOWN_DEFAULTS = [
    { setting: "maxPlayers", path: "godot/addons/purr/build/purr_lower.gd", pattern: /^const DEFAULT_MAX_PLAYERS := (\d+)\r?$/m },
    { setting: "maxPlayers", path: "unreal/Purr/Source/Purr/Public/PurrSettings.h", pattern: /^\tint32 MaxPlayers = (\d+);\r?$/m },
    { setting: "maxPlayers", path: "compiler/unreal/command.c", pattern: /\.max_players = (\d+)/ },
    { setting: "timeout", path: "godot/addons/purr/build/purr_lower.gd", pattern: /^const DEFAULT_TIMEOUT := (\d+)\r?$/m },
    { setting: "timeout", path: "unreal/Purr/Source/Purr/Public/PurrSettings.h", pattern: /^\tint32 Timeout = (\d+);\r?$/m },
    { setting: "timeout", path: "compiler/unreal/command.c", pattern: /\.timeout = (\d+)/ },
    { setting: "timeout", path: "unity/dev.purrnet.cheetah/Runtime/PurrRunner.Timeout.cs", pattern: /DefaultTimeout = (\d+)/ },
    { setting: "lateJoinLimit", path: "godot/addons/purr/build/purr_lower.gd", pattern: /^const DEFAULT_LATE_JOIN_LIMIT := (\d+)\r?$/m },
    { setting: "lateJoinLimit", path: "godot/addons/purr/runtime/purr_runner.gd", pattern: /^var late_join_limit := (\d+):\r?$/m },
    { setting: "lateJoinLimit", path: "unreal/Purr/Source/Purr/Public/PurrSettings.h", pattern: /^\tint32 LateJoinLimit = (\d+);\r?$/m },
    { setting: "lateJoinLimit", path: "compiler/unreal/command.c", pattern: /\.late_join_limit = (\d+)/ },
    { setting: "lateJoinLimit", path: "unity/dev.purrnet.cheetah/Runtime/PurrRunner.LateJoin.cs", pattern: /DefaultLateJoinLimit = (\d+)/ },
    { setting: "lateJoinLimit", path: "web/packages/cheetah/src/simulation.ts", pattern: /LATE_JOIN_LIMIT = (\d+)/ },
    { setting: "tickRate", path: "unreal/Purr/Source/Purr/Public/PurrSettings.h", pattern: /^\tint32 TickRate = (\d+);\r?$/m },
    { setting: "tickRate", path: "compiler/unreal/command.c", pattern: /\.tick_rate = (\d+)/ },
    { setting: "earlyInputs", path: "godot/addons/purr/build/purr_lower.gd", pattern: /^var early_inputs := (\w+)\r?$/m },
    { setting: "earlyInputs", path: "unreal/Purr/Source/Purr/Public/PurrSettings.h", pattern: /^\tbool bEarlyInputs = (\w+);\r?$/m },
    { setting: "earlyInputs", path: "unity/dev.purrnet.cheetah/Editor/PurrMatchSettings.cs", pattern: /bool earlyInputs = (\w+);/ },
];

export function checkSettingDefaults(root = DEFAULT_ROOT) {
    const table = join(root, "compiler/src/builtins.c");
    if (!existsSync(table)) return []; // A tree of the tests' own, with no compiler in it
    const text = readFileSync(table, "utf8");
    const errors = [];
    for (const { setting, path, pattern } of SHOWN_DEFAULTS) {
        const said = new RegExp(`\\{"${setting}", TY_\\w+, "([^"]*)"`).exec(text)?.[1];
        const shown = existsSync(join(root, path)) ? pattern.exec(readFileSync(join(root, path), "utf8"))?.[1] : undefined;
        if (said === undefined) errors.push(`compiler/src/builtins.c: no default found for the setting '${setting}'`);
        else if (shown === undefined) errors.push(`${path}: no default found for '${setting}' (update SHOWN_DEFAULTS in tools/frontends.mjs)`);
        else if (shown !== said) errors.push(`${path}: '${setting}' is ${shown} unless set, and ${said} in compiler/src/builtins.c: every engine has the same default`);
    }
    return errors;
}

export function validateRegistry(root = DEFAULT_ROOT) {
    const errors = [];
    const warnings = [];
    let loaded;
    try {
        loaded = loadFrontends(root);
    } catch (err) {
        return { errors: [`failed to load frontend metadata: ${err.message}`], warnings };
    }
    errors.push(...checkSettingDefaults(root));
    const { baseVersion, catalog, registry } = loaded;
    const validStatuses = new Set(catalog.statuses || []);
    const tierIds = new Set((catalog.tiers || []).map((t) => t.id));

    const featureIds = new Set();
    const featureById = new Map();
    for (const f of catalog.features || []) {
        if (!f.id || typeof f.id !== "string") errors.push("catalog.json: feature missing string id");
        if (featureIds.has(f.id)) errors.push(`catalog.json: duplicate feature id '${f.id}'`);
        if (!tierIds.has(f.tier)) errors.push(`catalog.json: feature '${f.id}' references unknown tier ${f.tier}`);
        featureIds.add(f.id);
        featureById.set(f.id, f);
    }

    const conformanceIds = new Set();
    for (const c of catalog.conformance || []) {
        if (!c.id || typeof c.id !== "string") errors.push("catalog.json: conformance item missing string id");
        if (conformanceIds.has(c.id)) errors.push(`catalog.json: duplicate conformance id '${c.id}'`);
        if (!tierIds.has(c.tier)) errors.push(`catalog.json: conformance '${c.id}' references unknown tier ${c.tier}`);
        conformanceIds.add(c.id);
    }

    const seenIds = new Set();
    const seenPrefixes = new Map();

    for (const fe of registry.frontends || []) {
        const tag = `frontend '${fe.id || "<missing>"}'`;
        if (!fe.id || !/^[a-z][a-z0-9-]*$/.test(fe.id)) {
            errors.push(`${tag}: id must match /^[a-z][a-z0-9-]*$/`);
            continue;
        }
        if (seenIds.has(fe.id)) errors.push(`${tag}: duplicate frontend id`);
        seenIds.add(fe.id);

        if (!fe.name || !fe.language) errors.push(`${tag}: name and language are required`);
        if (!fe.root || !existsSync(join(root, fe.root))) errors.push(`${tag}: root '${fe.root}' does not exist`);
        if (fe.docsDir) {
            const full = join(root, fe.docsDir);
            if (!existsSync(full) || !statSync(full).isDirectory()) {
                errors.push(`${tag}: docsDir '${fe.docsDir}' does not exist`);
            }
        }

        if (!Array.isArray(fe.diagnosticPrefixes) || fe.diagnosticPrefixes.length === 0) {
            errors.push(`${tag}: diagnosticPrefixes must name at least one unique prefix (e.g. PCS, PGD, PTS)`);
        } else {
            for (const p of fe.diagnosticPrefixes) {
                if (!/^P[A-Z0-9]{2,4}$/.test(p)) {
                    errors.push(`${tag}: diagnostic prefix '${p}' must match /^P[A-Z0-9]{2,4}$/`);
                }
                if (seenPrefixes.has(p)) {
                    errors.push(`${tag}: diagnostic prefix '${p}' collides with frontend '${seenPrefixes.get(p)}'`);
                } else {
                    seenPrefixes.set(p, fe.id);
                }
            }
        }

        for (const vf of fe.versionFiles || []) {
            const res = readVersionFile(root, vf);
            if (!res.ok) {
                errors.push(`${tag}: ${res.error}`);
            } else if (res.version !== baseVersion) {
                errors.push(
                    `${tag}: VERSION says ${baseVersion} and ${vf.path} (${vf.label || vf.format}) says ${res.version}`
                );
            }
        }

        if (fe.purrJson) {
            const pjPath = join(root, fe.purrJson);
            if (!existsSync(pjPath)) {
                errors.push(`${tag}: purrJson '${fe.purrJson}' does not exist`);
            } else {
                try {
                    const pj = JSON.parse(readFileSync(pjPath, "utf8"));
                    if (typeof pj.source !== "string" || !pj.source.includes("{version}")) {
                        errors.push(`${tag}: ${fe.purrJson} must define "source" containing "{version}"`);
                    }
                    if (!Array.isArray(pj.archives)) {
                        errors.push(`${tag}: ${fe.purrJson} must define an "archives" array`);
                    }
                } catch (err) {
                    errors.push(`${tag}: ${fe.purrJson} is not valid JSON (${err.message})`);
                }
            }
        }

        if (fe.nativeLibraries) {
            const gdext = fe.nativeLibraries.gdextension;
            if (gdext && !existsSync(join(root, gdext))) {
                errors.push(`${tag}: nativeLibraries.gdextension '${gdext}' does not exist`);
            }
            for (const from of Object.keys(fe.nativeLibraries.copies ?? {})) {
                if (!existsSync(join(root, from))) errors.push(`${tag}: nativeLibraries.copies '${from}' does not exist`);
            }
        }

        // Feature completeness & proof checks
        const feFeatures = fe.features || {};
        for (const fid of featureIds) {
            if (!(fid in feFeatures)) {
                errors.push(`${tag}: missing feature entry '${fid}' from catalog.json`);
            }
        }
        const surfaceStatus = feFeatures["surface-spec"]?.status;
        for (const [fid, entry] of Object.entries(feFeatures)) {
            if (!featureIds.has(fid)) {
                errors.push(`${tag}: unknown feature '${fid}' (add it to catalog.json or remove it)`);
                continue;
            }
            const meta = featureById.get(fid);
            if (!entry || typeof entry !== "object" || !validStatuses.has(entry.status)) {
                errors.push(`${tag}: feature '${fid}' has invalid status '${entry?.status}'`);
                continue;
            }
            if (entry.status === "done") {
                if (meta.tier > 0 && surfaceStatus !== "done") {
                    errors.push(
                        `${tag}: feature '${fid}' (Tier ${meta.tier}) cannot be 'done' while Tier 0 'surface-spec' is '${surfaceStatus}'`
                    );
                }
                if (!Array.isArray(entry.tests) || entry.tests.length === 0) {
                    errors.push(`${tag}: feature '${fid}' is 'done' without any tests listed`);
                }
            }
            if (entry.status === "partial" && !entry.reason) {
                errors.push(`${tag}: feature '${fid}' is 'partial' and must state what remains in 'reason'`);
            }
            if ((entry.status === "n/a" || entry.status === "deferred") && !entry.reason) {
                errors.push(`${tag}: feature '${fid}' is '${entry.status}' and must explain why in 'reason'`);
            }
            if (entry.status === "proposed" && !entry.reason) {
                errors.push(`${tag}: feature '${fid}' is 'proposed' and must say what is proposed in 'reason'`);
            }
            for (const testRef of entry.tests || []) {
                if (looksLikePath(testRef) && !existsSync(join(root, testRef))) {
                    errors.push(`${tag}: feature '${fid}' references missing test path '${testRef}'`);
                }
            }
        }

        // Conformance completeness & proof checks
        const feConf = fe.conformance || {};
        for (const cid of conformanceIds) {
            if (!(cid in feConf)) {
                errors.push(`${tag}: missing conformance entry '${cid}' from catalog.json`);
            }
        }
        for (const [cid, entry] of Object.entries(feConf)) {
            if (!conformanceIds.has(cid)) {
                errors.push(`${tag}: unknown conformance scenario '${cid}'`);
                continue;
            }
            if (!entry || typeof entry !== "object" || !validStatuses.has(entry.status)) {
                errors.push(`${tag}: conformance '${cid}' has invalid status '${entry?.status}'`);
                continue;
            }
            if (entry.status === "done" && (!Array.isArray(entry.tests) || entry.tests.length === 0)) {
                errors.push(`${tag}: conformance '${cid}' is 'done' without any tests listed`);
            }
            if ((entry.status === "partial" || entry.status === "n/a" || entry.status === "deferred") && !entry.reason) {
                errors.push(`${tag}: conformance '${cid}' is '${entry.status}' and must explain why in 'reason'`);
            }
            for (const testRef of entry.tests || []) {
                if (looksLikePath(testRef) && !existsSync(join(root, testRef))) {
                    errors.push(`${tag}: conformance '${cid}' references missing test path '${testRef}'`);
                }
            }
        }
    }

    return { errors, warnings, catalog, registry, baseVersion };
}

function pad(str, len) {
    return str.length >= len ? str : str + " ".repeat(len - str.length);
}

export function formatStatus(catalog, registry, filterId) {
    const frontends = filterId
        ? registry.frontends.filter((f) => f.id === filterId)
        : registry.frontends;
    if (frontends.length === 0) throw new Error(`unknown frontend '${filterId}'`);

    const lines = [];
    lines.push("PurrNet Cheetah: Frontend Parity Matrix");
    lines.push("");

    // Summary by Tier
    const tierColW = 36;
    const labels = frontends.map((f) => `${f.name} (${f.language})`);
    const colW = Math.max(16, ...labels.map((s) => s.length));
    const header = [pad("Tier", tierColW), ...labels.map((s) => pad(s, colW))].join("  ");
    lines.push(header);
    lines.push("-".repeat(header.length));

    for (const tier of catalog.tiers) {
        const tierFeatures = catalog.features.filter((f) => f.tier === tier.id);
        const cells = frontends.map((fe) => {
            let done = 0;
            let applicable = 0;
            for (const f of tierFeatures) {
                const st = fe.features[f.id]?.status;
                if (st === "n/a") continue;
                applicable++;
                if (st === "done") done++;
            }
            const pct = applicable === 0 ? 100 : Math.round((done / applicable) * 100);
            return pad(`${done}/${applicable} (${pct}%)`, colW);
        });
        lines.push([pad(`T${tier.id} ${tier.name}`, tierColW), ...cells].join("  "));
    }

    // Conformance summary row
    const confCells = frontends.map((fe) => {
        let done = 0;
        let applicable = 0;
        for (const c of catalog.conformance) {
            const st = fe.conformance[c.id]?.status;
            if (st === "n/a") continue;
            applicable++;
            if (st === "done") done++;
        }
        const pct = applicable === 0 ? 100 : Math.round((done / applicable) * 100);
        return pad(`${done}/${applicable} (${pct}%)`, colW);
    });
    lines.push("-".repeat(header.length));
    lines.push([pad("Conformance (C01-C11)", tierColW), ...confCells].join("  "));
    lines.push("");

    // Detailed feature matrix
    const fHeader = [pad("Feature", 34), ...frontends.map((f) => pad(f.id, 12))].join("  ");
    lines.push(fHeader);
    lines.push("-".repeat(fHeader.length));
    for (const f of catalog.features) {
        const cells = frontends.map((fe) => pad(fe.features[f.id]?.status || "missing", 12));
        lines.push([pad(`T${f.tier} ${f.id}`, 34), ...cells].join("  "));
    }
    return lines.join("\n");
}

export function formatTodos(catalog, registry, filterId) {
    const frontends = filterId
        ? registry.frontends.filter((f) => f.id === filterId)
        : registry.frontends;
    if (frontends.length === 0) throw new Error(`unknown frontend '${filterId}'`);

    const lines = [];
    for (const fe of frontends) {
        lines.push(`=== ${fe.name} (${fe.id}, ${fe.language}) ===`);
        const pendingFeatures = [];
        for (const f of catalog.features) {
            const entry = fe.features[f.id];
            if (!entry || entry.status === "todo" || entry.status === "partial" || entry.status === "proposed") {
                pendingFeatures.push({ f, entry });
            }
        }
        if (pendingFeatures.length === 0) {
            lines.push("  Features: all applicable features are done!");
        } else {
            lines.push("  Features (in Tier order):");
            for (const { f, entry } of pendingFeatures) {
                const detail = entry?.reason ? `: ${entry.reason}` : "";
                lines.push(`    [T${f.tier}][${entry?.status || "missing"}] ${f.id}: ${f.title}${detail}`);
            }
        }

        const pendingConf = [];
        for (const c of catalog.conformance) {
            const entry = fe.conformance[c.id];
            if (!entry || entry.status === "todo" || entry.status === "partial" || entry.status === "proposed") {
                pendingConf.push({ c, entry });
            }
        }
        if (pendingConf.length === 0) {
            lines.push("  Conformance: all applicable C01-C11 scenarios are done!");
        } else {
            lines.push("  Conformance gaps:");
            for (const { c, entry } of pendingConf) {
                const detail = entry?.reason ? `: ${entry.reason}` : "";
                lines.push(`    [T${c.tier}][${entry?.status || "missing"}] ${c.id}: ${c.title}${detail}`);
            }
        }
        lines.push("");
    }
    return lines.join("\n").trimEnd();
}

export function scaffoldFrontend(root, { id, name, language, prefix, rootDir }) {
    if (!id || !/^[a-z][a-z0-9-]*$/.test(id)) throw new Error(`invalid frontend id '${id}'`);
    if (!name) throw new Error("--name is required");
    if (!language) throw new Error("--lang is required");
    if (!prefix || !/^P[A-Z0-9]{2,4}$/.test(prefix)) {
        throw new Error(`--prefix '${prefix}' must match /^P[A-Z0-9]{2,4}$/ (e.g. PUE)`);
    }

    const { catalog, registry, registryPath } = loadFrontends(root);
    if (registry.frontends.some((f) => f.id === id)) throw new Error(`frontend '${id}' already exists in registry.json`);
    for (const fe of registry.frontends) {
        if ((fe.diagnosticPrefixes || []).includes(prefix)) {
            throw new Error(`diagnostic prefix '${prefix}' is already owned by '${fe.id}'`);
        }
    }

    const feRoot = rootDir || id;
    const surfaceDoc = `${feRoot}/surface.md`;

    const features = {};
    for (const f of catalog.features) {
        features[f.id] = f.id === "surface-spec"
            ? { status: "proposed", reason: "Draft surface.md and agree on it before Tier 1-4." }
            : { status: "todo", reason: "Not started yet." };
    }
    const conformance = {};
    for (const c of catalog.conformance) {
        conformance[c.id] = { status: "todo", reason: "Not started yet." };
    }

    const entry = {
        id,
        name,
        language,
        root: feRoot,
        diagnosticPrefixes: [prefix],
        versionFiles: [],
        release: { enabled: false, repo: `PurrNet/Cheetah-${name.replace(/\s+/g, "")}`, reason: "Not wired yet." },
        tests: { ctestLabels: [id], ctestRegex: `^purr_${id.replace(/-/g, "_")}_`, runners: [] },
        features,
        conformance
    };

    registry.frontends.push(entry);
    mkdirSync(join(root, feRoot), { recursive: true });

    const surfacePath = join(root, surfaceDoc);
    if (!existsSync(surfacePath)) {
        writeFileSync(
            surfacePath,
            `# ${name} developer surface (Proposed)\nSide-by-side ${language} code showing what a developer writes before Tier 1-4 is built.\n\n## What you write (Proposed)\n\n\`\`\`\n// TODO: show canonical simulated class, fields, local field, tick method, command, event,\n// local & verified handler, view, spawn/destroy, findAll, inheritance, and physics.\n\`\`\`\n\n## Engine limits & N/A calls\n- TODO: list language or engine limits (e.g. custom annotations, scene editor, value types).\n\n## Refused (${prefix}0001 on)\n- \`${prefix}0001\`: TODO.\n\n## Open picks for the owner\n1. TODO: present concrete code options.\n`
        );
    }

    writeFileSync(registryPath, JSON.stringify(registry, null, 2) + "\n");
    return { entry, surfacePath, registryPath };
}

function parseArgs(argv) {
    const opts = { mode: null, target: null, root: DEFAULT_ROOT, json: false };
    for (let i = 0; i < argv.length; i++) {
        const a = argv[i];
        if (a === "--check") opts.mode = "check";
        else if (a === "--status") {
            opts.mode = "status";
            if (argv[i + 1] && !argv[i + 1].startsWith("-")) opts.target = argv[++i];
        } else if (a === "--todos") {
            opts.mode = "todos";
            if (argv[i + 1] && !argv[i + 1].startsWith("-")) opts.target = argv[++i];
        } else if (a === "--scaffold") {
            opts.mode = "scaffold";
            opts.id = argv[++i];
        } else if (a === "--name") opts.name = argv[++i];
        else if (a === "--lang") opts.language = argv[++i];
        else if (a === "--prefix") opts.prefix = argv[++i];
        else if (a === "--root-dir") opts.rootDir = argv[++i];
        else if (a === "--root") opts.root = resolve(argv[++i]);
        else if (a === "--json") opts.json = true;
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
        console.error(`frontends: ${err.message}`);
        process.exit(2);
    }

    if (!opts.mode || opts.mode === "help") {
        console.log(`Usage:
  node tools/frontends.mjs --check [--root <tree>]
  node tools/frontends.mjs --status [frontend] [--root <tree>]
  node tools/frontends.mjs --todos [frontend] [--root <tree>]
  node tools/frontends.mjs --scaffold <id> --name <Name> --lang <Lang> --prefix <PXX> [--root <tree>]`);
        process.exit(0);
    }

    if (opts.mode === "check") {
        const res = validateRegistry(opts.root);
        for (const w of res.warnings) console.warn(`warning: ${w}`);
        for (const e of res.errors) console.error(`frontends: ${e}`);
        if (res.errors.length > 0) {
            console.error(`frontends: ${res.errors.length} problem(s).`);
            process.exit(1);
        }
        const names = res.registry.frontends.map((f) => f.id).join(", ");
        console.log(`Frontends check passed (${res.registry.frontends.length} frontends: ${names}; ${res.catalog.features.length} features, ${res.catalog.conformance.length} conformance scenarios).`);
        return;
    }

    const { catalog, registry } = loadFrontends(opts.root);
    if (opts.mode === "status") {
        if (opts.json) {
            console.log(JSON.stringify({ catalog, registry }, null, 2));
        } else {
            console.log(formatStatus(catalog, registry, opts.target));
        }
        return;
    }

    if (opts.mode === "todos") {
        console.log(formatTodos(catalog, registry, opts.target));
        return;
    }

    if (opts.mode === "scaffold") {
        try {
            const out = scaffoldFrontend(opts.root, opts);
            console.log(`Scaffolded frontend '${out.entry.id}' in ${out.registryPath}`);
            console.log(`Next step (Tier 0): fill in ${out.surfacePath} and agree on it before Tier 1-4.`);
        } catch (err) {
            console.error(`frontends: ${err.message}`);
            process.exit(1);
        }
    }
}

if (process.argv[1] && resolve(process.argv[1]) === resolve(fileURLToPath(import.meta.url))) {
    main();
}
