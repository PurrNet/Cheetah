// Measures archetype explosion in purrc: compile time, generated C size, archetype count,
// C-size breakdown by generated section, and per-tick runtime (archetype tags vs [Sparse] tags).
//
// Shape:
//   - 10 data components (C0..C9); C0 carries an Entity field `target` (like C# `public GameObject target;`)
//   - 64 entity kinds (distinct subsets of 2 to 5 components) + Main scene = 65 base archetypes
//   - 24 systems over the data components (with 2 systems per active tag filtering with/without it)
//   - 0 to 3 empty tag components added through the plain Entity field `c.target`
//
// Usage:
//   node tools/bench_archetype_explosion.mjs [options]
//     --presets release,sanitize    Presets to measure (default: release,sanitize)
//     --tags 0,1,2,3                Tag counts to measure (default: 0,1,2,3)
//     --entities-per-kind N[,M...]  Entities spawned per kind (default: 64 -> 4,096 total; 512 -> 32,768)
//     --tag-pct N[,M...]            Percentage(s) of entities tagged on tick 1: 0..25 (default: 10)
//     --ticks N                     Measured ticks per run (default: 200)
//     --warmup N                    Warmup ticks before measuring (default: 20)
//     --threads st|mt|both          Tick threading mode(s) (default: st)
//     --runs N                      Runs per side (default: 1; 15 when --before is set)
//     --before <purrcA>             Interleaved A/B mode: compare purrcA (before) vs --after (after)
//     --after <purrcB>              Second purrc for --before (default: the preset's built purrc)
//     --no-sparse                   Skip [Sparse] tag variants (measure plain archetype variants only)
//     --real <file1.purr,...>       Also measure real .purr game(s) from the tree (no synthetic generator)
//     --breakdown                   Print generated C byte breakdown by section for each case
//     --extra                       Also measure "1 tag on this", "3 tags via typed Entity<C0>", and "3 tags via helper(Entity self)"
//     --clang-runs N                Repeat clang -c N times and report the minimum (default: 1)
//     --keep-dir <path>             Keep generated files in <path> instead of deleting temp dir
//     --purrc-args "<args>"         Extra args to pass to purrc (for prototyping compiler flags)
import { spawnSync } from "node:child_process";
import { basename, dirname, join, resolve } from "node:path";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { performance } from "node:perf_hooks";
import { fileURLToPath } from "node:url";

const repo = dirname(dirname(fileURLToPath(import.meta.url)));

function parseArgs(argv) {
    const out = {
        presets: ["release", "sanitize"],
        tags: [0, 1, 2, 3],
        entitiesPerKindList: [64],
        tagPctList: [10],
        ticks: 200,
        warmup: 20,
        threads: ["st"],
        runs: null,
        before: null,
        after: null,
        noSparse: false,
        realGames: [],
        breakdown: false,
        extra: false,
        keepDir: null,
        purrcArgs: [],
        clang: null,
        clangRuns: 1,
    };
    for (let i = 2; i < argv.length; i++) {
        const a = argv[i];
        if (a === "--presets" && i + 1 < argv.length) out.presets = argv[++i].split(",").filter(Boolean);
        else if (a === "--tags" && i + 1 < argv.length) out.tags = argv[++i].split(",").filter(Boolean).map(Number);
        else if (a === "--entities-per-kind" && i + 1 < argv.length) out.entitiesPerKindList = argv[++i].split(",").filter(Boolean).map(Number);
        else if (a === "--tag-pct" && i + 1 < argv.length) out.tagPctList = argv[++i].split(",").filter(Boolean).map(Number);
        else if (a === "--ticks" && i + 1 < argv.length) out.ticks = Number(argv[++i]);
        else if (a === "--warmup" && i + 1 < argv.length) out.warmup = Number(argv[++i]);
        else if (a === "--threads" && i + 1 < argv.length) {
            const v = argv[++i];
            if (v === "both") out.threads = ["st", "mt"];
            else out.threads = v.split(",").filter(Boolean);
        }
        else if (a === "--runs" && i + 1 < argv.length) out.runs = Math.max(1, Number(argv[++i]));
        else if (a === "--before" && i + 1 < argv.length) out.before = resolve(argv[++i]);
        else if (a === "--after" && i + 1 < argv.length) out.after = resolve(argv[++i]);
        else if (a === "--no-sparse") out.noSparse = true;
        else if (a === "--real" && i + 1 < argv.length) out.realGames.push(...argv[++i].split(",").filter(Boolean).map(p => resolve(repo, p)));
        else if (a === "--breakdown") out.breakdown = true;
        else if (a === "--extra") out.extra = true;
        else if (a === "--keep-dir" && i + 1 < argv.length) out.keepDir = resolve(argv[++i]);
        else if (a === "--purrc-args" && i + 1 < argv.length) out.purrcArgs = argv[++i].split(/\s+/).filter(Boolean);
        else if (a === "--clang" && i + 1 < argv.length) out.clang = argv[++i];
        else if (a === "--clang-runs" && i + 1 < argv.length) out.clangRuns = Math.max(1, Number(argv[++i]));
        else {
            console.error(`Unknown argument: ${a}`);
            process.exit(2);
        }
    }
    if (out.runs === null) out.runs = out.before ? 15 : 1;
    return out;
}

// Deterministic selection of 64 distinct component subsets of sizes 2..5 from C0..C9,
// balanced across all 10 components so every system runs on many archetypes.
function makeKinds() {
    const seen = new Set();
    const kinds = [];
    const bySize = (k) => {
        const list = [];
        const go = (start, cur) => {
            if (cur.length === k) { list.push([...cur]); return; }
            for (let i = start; i < 10; i++) { cur.push(i); go(i + 1, cur); cur.pop(); }
        };
        go(0, []);
        return list;
    };
    const pickBalanced = (list, count) => {
        for (let i = 0; i < count; i++) {
            const idx = Math.floor((i * list.length) / count);
            const item = list[idx];
            const key = item.join(",");
            if (!seen.has(key)) {
                seen.add(key);
                kinds.push(item);
            }
        }
    };
    pickBalanced(bySize(2), 16);
    pickBalanced(bySize(3), 20);
    pickBalanced(bySize(4), 16);
    pickBalanced(bySize(5), 12);
    return kinds;
}

// Generate the .purr game text for a given case.
// mode: "plain" (plain Entity field on C0), "sparse" ([Sparse] tags on plain Entity field),
//       "this" (tags added on `this` in a system), "typed" (Entity<C0> typed reference field on C0)
function generatePurr({ tagCount, mode, entitiesPerKind, tagPct }) {
    const kinds = makeKinds();
    const c0Kinds = [];
    for (let k = 0; k < kinds.length; k++) {
        if (kinds[k].includes(0)) c0Kinds.push(k);
    }
    const targetType = mode === "typed" ? "Entity<C0>" : "Entity";
    const lines = [];
    lines.push("// Synthetic archetype explosion benchmark (10 components, 64 entity kinds, 24 systems)");
    lines.push("scene Main { }");
    lines.push("");

    // C0 carries the reference field in every case (including 0 tags) so entity row layouts stay comparable.
    lines.push(`component C0 { float x; float y; int n; ${targetType} target; }`);
    for (let c = 1; c < 10; c++) {
        lines.push(`component C${c} { float x; float y; int n; }`);
    }
    lines.push("");

    const sparseAttr = mode === "sparse" ? "[Sparse] " : "";
    for (let t = 0; t < tagCount; t++) {
        lines.push(`${sparseAttr}component T${t} { }`);
    }
    if (tagCount > 0) lines.push("");

    // Decide which of the 64 kinds get queued for tagging in each loop iteration so that
    // tagPct% of entities across all 64 kinds receive tags via C0.target (no heap/List needed).
    const taggedCountPerIter = tagPct > 0 ? Math.min(c0Kinds.length, Math.max(1, Math.round((64 * tagPct) / 100))) : 0;
    const taggedKinds = new Set();
    if (tagCount > 0 && mode !== "this" && taggedCountPerIter > 0) {
        const pool = mode === "typed" ? c0Kinds : kinds.map((_, idx) => idx);
        const want = Math.min(pool.length, taggedCountPerIter);
        for (let m = 0; m < want; m++) {
            taggedKinds.add(pool[Math.floor((m * pool.length) / want)]);
        }
    }

    // Spawn all 64 entity kinds in EarlySpawned of Main.
    // Spawn non-C0 kinds first (capturing tagged handles into locals), then C0 kinds carrying those targets.
    lines.push("event(EarlySpawned) Setup(with Main)");
    lines.push("{");
    lines.push(`    for (int i = 0; i < ${entitiesPerKind}; i++) {`);
    const nonC0 = [];
    const withC0 = [];
    for (let k = 0; k < kinds.length; k++) {
        if (kinds[k].includes(0)) withC0.push(k);
        else nonC0.push(k);
    }
    const order = [...nonC0, ...withC0];
    const capturedVars = [];
    // First pass: assign each tagged kind a slot index if it comes before a C0 carrier.
    // For tagged C0 kinds, they can be carried by a later C0 kind (or self-assigned via local from previous).
    const c0Carriers = withC0.slice(); // carriers that can hold `target = ...`
    // Map each carrier k -> local var name it will carry (filled as we emit).
    const emittedTargets = [];
    const assignCarrier = new Map();
    // Reserve the last K C0 kinds as carriers for the captured non-C0 and earlier C0 tagged entities.
    const taggedOrdered = order.filter(k => taggedKinds.has(k));
    // Ensure carriers appear AFTER the target they carry by putting non-tagged C0 kinds at the end.
    const nonTaggedC0 = withC0.filter(k => !taggedKinds.has(k));
    const taggedC0 = withC0.filter(k => taggedKinds.has(k));
    const spawnOrder = [...nonC0, ...taggedC0, ...nonTaggedC0];
    // Carriers are taken from the tail of spawnOrder (all of which have C0; if tagged > nonTaggedC0,
    // earlier tagged C0s are carried by later C0s).
    const availableCarriers = [...taggedC0, ...nonTaggedC0];
    let carrierCursor = availableCarriers.length - 1;
    for (let idx = taggedOrdered.length - 1; idx >= 0 && carrierCursor >= 0; idx--) {
        const tk = taggedOrdered[idx];
        // Pick a carrier that spawns strictly AFTER tk in spawnOrder.
        while (carrierCursor >= 0 && spawnOrder.indexOf(availableCarriers[carrierCursor]) <= spawnOrder.indexOf(tk)) {
            carrierCursor--;
        }
        if (carrierCursor < 0) break;
        const ck = availableCarriers[carrierCursor--];
        const varName = `t${tk}`;
        assignCarrier.set(ck, varName);
        capturedVars.push(tk);
    }
    const capturedSet = new Set(capturedVars);

    for (const k of spawnOrder) {
        const carrierVar = assignCarrier.get(k);
        const comps = kinds[k].map(c => {
            if (c === 0) {
                const targetInit = carrierVar ? `, target = ${carrierVar}` : "";
                return `C0 { x = ${(k + 1).toFixed(1)}, y = 1.0, n = ${k}${targetInit} }`;
            }
            return `C${c} { x = ${(k + c + 1).toFixed(1)}, y = ${(c + 1).toFixed(1)}, n = ${k} }`;
        }).join(", ");
        if (capturedSet.has(k)) {
            lines.push(`        var t${k} = Spawn(${comps});`);
            emittedTargets.push(k);
        } else {
            lines.push(`        Spawn(${comps});`);
        }
    }
    lines.push("    }");
    lines.push("}");
    lines.push("");

    // Tagging system: applies T0..T{tagCount-1} on tick 1 so steady-state ticks 2..N exercise tagged rows.
    if (tagCount > 0) {
        if (mode === "this") {
            lines.push("system ApplyTags(C0 c, Time time)");
            lines.push("{");
            lines.push("    if (time.tick == 1 && c.n % 10 == 0) {");
            for (let t = 0; t < tagCount; t++) {
                lines.push(`        if ((c.n + ${t}) % 2 == 0) this.Add(T${t});`);
            }
            lines.push("    }");
            lines.push("}");
        } else if (mode === "helper") {
            // Mirrors a C# SimulatedIdentity helper method `void TagSelf(int n) { AddComponent<T0>(); ... }`
            // lowered with an implicit plain `Entity self` parameter.
            lines.push("void TagSelf(Entity self, int n)");
            lines.push("{");
            for (let t = 0; t < tagCount; t++) {
                lines.push(`    if ((n + ${t}) % 2 == 0) self.Add(T${t});`);
            }
            lines.push("}");
            lines.push("");
            lines.push("system ApplyTags(C0 c, Time time)");
            lines.push("{");
            lines.push("    if (time.tick == 1 && c.n % 10 == 0) TagSelf(this, c.n);");
            lines.push("}");
        } else {
            lines.push("system ApplyTags(C0 c, Time time)");
            lines.push("{");
            lines.push("    if (time.tick == 1 && c.target != default) {");
            for (let t = 0; t < tagCount; t++) {
                if (tagCount === 1) {
                    lines.push(`        c.target.Add(T${t});`);
                } else {
                    lines.push(`        if ((c.n + ${t}) % ${tagCount} != 0 || c.n % 7 == 0) c.target.Add(T${t});`);
                }
            }
            lines.push("    }");
            lines.push("}");
        }
        lines.push("");
    }

    // 24 simulation systems over the 10 data components.
    // Systems 0..17: unfiltered pairs of data components.
    // Systems 18..23: when tags exist, 2 systems per tag (with Tk / without Tk), rest plain data systems.
    for (let s = 0; s < 24; s++) {
        const a = s % 10;
        const b = (s + 1 + Math.floor(s / 10)) % 10;
        let filter = "";
        if (s >= 18) {
            const idx = s - 18;
            const tagIdx = Math.floor(idx / 2);
            if (tagIdx < tagCount) {
                filter = idx % 2 === 0 ? `, with T${tagIdx}` : `, without T${tagIdx}`;
            }
        }
        lines.push(`system Sys${s}(mut C${a} a, C${b} b${filter})`);
        lines.push("{");
        lines.push(`    a.x += b.y * 0.001 + float(${s + 1}) * 0.0001;`);
        lines.push(`    a.n += (b.n & 1) + 1;`);
        lines.push("}");
    }

    return lines.join("\n") + "\n";
}

function generateHostC(warmup, ticks, hasC0C5) {
    const checksumFn = hasC0C5 ? `
static uint64_t state_checksum(const purr_world *w)
{
    uint64_t acc = 14695981039346656037ULL;
    const uint32_t slots = purr_entity_slots_used(&w->entities);
    for (uint32_t i = 0; i < slots; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e)) continue;
        if (purr_has_C0(w, e)) {
            const C0 v = purr_get_C0(w, e);
            uint32_t xb;
            memcpy(&xb, &v.x, sizeof xb);
            acc = (acc ^ xb ^ (uint32_t)v.n) * 1099511628211ULL;
        }
        if (purr_has_C5(w, e)) {
            const C5 v = purr_get_C5(w, e);
            uint32_t xb;
            memcpy(&xb, &v.x, sizeof xb);
            acc = (acc ^ xb ^ (uint32_t)v.n) * 1099511628211ULL;
        }
    }
    return acc;
}` : `
static uint64_t state_checksum(const purr_world *w)
{
    return purr_world_hash(w);
}`;
    return `#include "game.h"
#include "purr/platform.h"
#include "purr/time.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int cmp_u64(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}
${checksumFn}

int main(int argc, char **argv)
{
    const bool use_mt = argc > 1 && strcmp(argv[1], "mt") == 0;
    const purr_jobs *const jobs = use_mt ? purr_platform_jobs() : NULL;
    purr_world *w = calloc(1, sizeof *w);
    if (!w) return 1;
    purr_world_init(w, 1.0f / 60.0f);
    for (int i = 0; i < ${warmup}; i++) {
        if (jobs) purr_world_tick_on(w, jobs);
        else purr_world_tick(w);
    }
    uint64_t tick_ns[${ticks}];
    uint64_t total_ns[${ticks}];
    uint64_t last_hash = 0;
    for (int i = 0; i < ${ticks}; i++) {
        const uint64_t t0 = purr_time_now_ns();
        if (jobs) purr_world_tick_on(w, jobs);
        else purr_world_tick(w);
        const uint64_t t1 = purr_time_now_ns();
        last_hash = purr_world_hash(w);
        const uint64_t t2 = purr_time_now_ns();
        tick_ns[i] = t1 - t0;
        total_ns[i] = t2 - t0;
    }
    qsort(tick_ns, ${ticks}, sizeof(uint64_t), cmp_u64);
    qsort(total_ns, ${ticks}, sizeof(uint64_t), cmp_u64);
    const uint64_t tick_med = tick_ns[${ticks} / 2];
    const uint64_t tick_min = tick_ns[0];
    const uint64_t tot_med = total_ns[${ticks} / 2];
    const uint64_t tot_min = total_ns[0];
    const uint64_t cksum = state_checksum(w);
    printf("entities=%u threads=%u tick_med_us=%.2f tick_min_us=%.2f total_med_us=%.2f total_min_us=%.2f cksum=%016" PRIx64 " hash=%016" PRIx64 "\\n",
           purr_world_entity_count(w),
           jobs ? jobs->threads : 1u,
           (double)tick_med / 1000.0, (double)tick_min / 1000.0,
           (double)tot_med / 1000.0, (double)tot_min / 1000.0,
           cksum, last_hash);
    purr_world_free(w);
    free(w);
    return 0;
}
`;
}

function findClang(explicitClang) {
    if (explicitClang) return explicitClang;
    const winDefault = "C:\\Program Files\\LLVM\\bin\\clang.exe";
    if (process.platform === "win32" && existsSync(winDefault)) return winDefault;
    return "clang";
}

function runTimed(exe, args, cwd, env) {
    const t0 = performance.now();
    const res = spawnSync(exe, args, { cwd, env, windowsHide: true, encoding: "utf8", maxBuffer: 64 * 1024 * 1024 });
    const ms = performance.now() - t0;
    if (res.status !== 0) {
        throw new Error(`${exe} ${args.join(" ")} failed (exit ${res.status}):\n${res.stdout}\n${res.stderr}`);
    }
    return { ms, stdout: res.stdout, stderr: res.stderr };
}

// Parse game.c into top-level functions/declarations and sum bytes by category.
function analyzeGeneratedC(cText) {
    const archMatches = cText.match(/const purr_columns purr_columns_arch\d+/g);
    const archetypes = archMatches ? archMatches.length : 0;

    const lines = cText.split("\n");
    const buckets = new Map();
    const add = (cat, bytes, count = 0) => {
        const cur = buckets.get(cat) || { bytes: 0, count: 0 };
        cur.bytes += bytes;
        cur.count += count;
        buckets.set(cat, cur);
    };

    const categorize = (sig) => {
        if (sig.includes("purr_task_")) return "purr_task_<sys> (chunk dispatch)";
        if (sig.includes("purr_own_") || sig.includes("purr_done_")) return "purr_own/done_<sys> (pieces setup)";
        if (sig.includes("purr_rows_")) return "purr_rows_<sys> (deduped row loops)";
        if (sig.includes("purr_tasks_")) return "purr_tasks_<sys> (task count)";
        if (sig.includes("purr_load_some_")) return "purr_load_some_<C> (partial loads)";
        if (/purr_(load|store|has|get|set|gather|scatter|world_set|world_edit)_/.test(sig)) return "comp_access (load/store/has/get/set)";
        if (sig.includes("purr_world_") || sig.includes("purr_local_")) return "world_lifecycle (copy/hash/pack/delta/placed)";
        if (/purr_(unload|destroy|apply_|cmd_)/.test(sig)) return "apply_and_cmd (unload/destroy/apply/cmd)";
        if (sig.includes("purr_move") || sig.includes("purr_map")) return "moves (purr_move/purr_map)";
        if (sig.includes("purr_columns_") || sig.includes("purr_sizes_")) return "columns_meta";
        if (sig.includes("purr_near_same") || sig.includes("purr_game_")) return "purr_game_* (api/near_same)";
        return "other";
    };

    const topRe = /^(static |PURR_HELPER |PURR_ROWS |const |void |bool |uint\d+_t |int\d+_t |purr_|typedef |struct |C\d+ |T\d+ |Main |State |Time )/;
    let i = 0;
    while (i < lines.length) {
        const line = lines[i];
        const trimmed = line.trim();
        if (trimmed === "" || trimmed.startsWith("//") || trimmed.startsWith("#")) {
            add("comments_and_blank", Buffer.byteLength(line, "utf8") + 1, 0);
            i++;
            continue;
        }
        if (topRe.test(line)) {
            const sig = trimmed;
            const start = i;
            let j = i;
            let depth = 0;
            let opened = false;
            while (j < lines.length) {
                const l = lines[j];
                for (let k = 0; k < l.length; k++) {
                    if (l[k] === "{") { depth++; opened = true; }
                    else if (l[k] === "}") depth--;
                }
                if (opened && depth === 0) break;
                if (!opened && l.trimEnd().endsWith(";")) break;
                j++;
            }
            let bytes = 0;
            for (let m = start; m <= j && m < lines.length; m++) bytes += Buffer.byteLength(lines[m], "utf8") + 1;
            add(categorize(sig), bytes, 1);
            i = j + 1;
            continue;
        }
        add("other", Buffer.byteLength(line, "utf8") + 1, 0);
        i++;
    }

    return { archetypes, buckets };
}

function presetConfig(preset) {
    const buildDir = join(repo, "build", preset);
    const exeExt = process.platform === "win32" ? ".exe" : "";
    const libName = process.platform === "win32" ? "purr.lib" : "libpurr.a";
    const platLibName = process.platform === "win32" ? "purr_platform.lib" : "libpurr_platform.a";
    const purrc = join(buildDir, "bin", `purrc${exeExt}`);
    const purrLib = join(buildDir, "engine", libName);
    const platLib = join(buildDir, "platform", platLibName);
    const binDir = join(buildDir, "bin");
    if (!existsSync(purrc) || !existsSync(purrLib) || !existsSync(platLib)) {
        throw new Error(`Missing built ${preset} artifacts (${purrc}, ${purrLib}, ${platLib}). Build them first with:\n  cmake --preset ${preset} && cmake --build --preset ${preset} --target purrc purr purr_platform`);
    }

    const commonCompile = [
        "-O2", "-DNDEBUG", "-std=c17", "-g",
        "-Wall", "-Wextra", "-Wpedantic", "-Werror",
        "-fno-fast-math", "-ffp-contract=off",
        "-ffunction-sections", "-fdata-sections",
        `-I${join(repo, "engine", "include")}`,
        `-I${join(repo, "platform", "include")}`,
    ];
    const commonLink = ["-O2", "-DNDEBUG", "-g"];

    if (process.platform === "win32") {
        commonCompile.push("-D_CRT_SECURE_NO_WARNINGS", "-D_DLL", "-D_MT", "-Xclang", "--dependent-lib=msvcrt", "-Xclang", "-gcodeview");
        commonLink.push("-D_DLL", "-D_MT", "-Xclang", "--dependent-lib=msvcrt", "-Xclang", "-gcodeview", "-Xlinker", "/subsystem:console", "-fuse-ld=lld-link");
    }

    if (preset === "sanitize") {
        const san = process.platform === "win32" ? "address" : "address,undefined";
        commonCompile.push("-DPURR_HEAP_CHECKS=1", "-DPURR_PARENT_CHECKS=1", `-fsanitize=${san}`, "-fno-omit-frame-pointer", "-fno-sanitize-recover=all");
        commonLink.push(`-fsanitize=${san}`);
        if (process.platform === "win32") {
            commonLink.push("-Xlinker", "/OPT:NOICF", "-Xlinker", "/STACK:8388608");
        }
    }

    const linkLibs = process.platform === "win32"
        ? [platLib, purrLib, "-lws2_32", "-lsecur32", "-lkernel32", "-luser32", "-lgdi32", "-lwinspool", "-lshell32", "-lole32", "-loleaut32", "-luuid", "-lcomdlg32", "-ladvapi32", "-loldnames"]
        : [platLib, purrLib, "-lm", "-lpthread", "-ldl"];

    return { preset, buildDir, purrc, purrLib, platLib, binDir, commonCompile, commonLink, linkLibs, exeExt };
}

function makeEnv(cfg) {
    return {
        ...process.env,
        PURR_HIDDEN: "1",
        PURR_EXTERNAL_DIRS: "",
        ASAN_OPTIONS: "detect_leaks=0",
        PATH: `${cfg.binDir}${process.platform === "win32" ? ";" : ":"}${process.env.PATH || ""}`,
    };
}

function buildBinary(clang, cfg, purrcPath, purrSource, dir, opts, hasC0C5) {
    mkdirSync(dir, { recursive: true });
    const purrPath = join(dir, "game.purr");
    const cPath = join(dir, "game.c");
    const hPath = join(dir, "game.h");
    const idPath = join(dir, "game_identity.c");
    const packPath = join(dir, "game_pack.c");
    const hostPath = join(dir, "host.c");
    const exePath = join(dir, `bench${cfg.exeExt}`);

    writeFileSync(purrPath, purrSource);
    writeFileSync(hostPath, generateHostC(opts.warmup, opts.ticks, hasC0C5));

    const env = makeEnv(cfg);
    const purrcRes = runTimed(purrcPath, [purrPath, "-o", dir, "--name", "game", "--pack-c", ...opts.purrcArgs], dir, env);
    const cBytes = statSync(cPath).size;
    const hBytes = statSync(hPath).size;
    const cText = readFileSync(cPath, "utf8");
    const analysis = analyzeGeneratedC(cText);

    const gameObj = join(dir, "game.c.obj");
    const compileFlags = [...cfg.commonCompile, `-I${dir}`];
    let clangMinMs = Infinity;
    for (let r = 0; r < opts.clangRuns; r++) {
        const res = runTimed(clang, [...compileFlags, "-c", cPath, "-o", gameObj], dir, env);
        if (res.ms < clangMinMs) clangMinMs = res.ms;
    }

    const idObj = join(dir, "game_identity.c.obj");
    const packObj = join(dir, "game_pack.c.obj");
    const hostObj = join(dir, "host.c.obj");
    runTimed(clang, [...compileFlags, "-c", idPath, "-o", idObj], dir, env);
    runTimed(clang, [...compileFlags, "-c", packPath, "-o", packObj], dir, env);
    runTimed(clang, [...compileFlags, "-c", hostPath, "-o", hostObj], dir, env);
    runTimed(clang, [...cfg.commonLink, gameObj, idObj, packObj, hostObj, ...cfg.linkLibs, "-o", exePath], dir, env);

    return {
        dir,
        exePath,
        archetypes: analysis.archetypes,
        cBytes,
        hBytes,
        purrcMs: purrcRes.ms,
        clangSec: clangMinMs / 1000,
        buckets: analysis.buckets,
    };
}

function runExeOnce(exePath, dir, env, threadMode) {
    const runRes = runTimed(exePath, [threadMode], dir, env);
    const m = runRes.stdout.trim().match(/entities=(\d+) threads=(\d+) tick_med_us=([\d.]+) tick_min_us=([\d.]+) total_med_us=([\d.]+) total_min_us=([\d.]+) cksum=([0-9a-f]+) hash=([0-9a-f]+)/);
    if (!m) throw new Error(`Unexpected host output:\n${runRes.stdout}`);
    return {
        entities: Number(m[1]),
        threads: Number(m[2]),
        tickMedUs: Number(m[3]),
        tickMinUs: Number(m[4]),
        totalMedUs: Number(m[5]),
        totalMinUs: Number(m[6]),
        cksum: m[7],
        hash: m[8],
    };
}

function percentile(sorted, p) {
    if (sorted.length === 0) return NaN;
    if (sorted.length === 1) return sorted[0];
    const idx = (p / 100) * (sorted.length - 1);
    const lo = Math.floor(idx);
    const hi = Math.ceil(idx);
    if (lo === hi) return sorted[lo];
    return sorted[lo] + (sorted[hi] - sorted[lo]) * (idx - lo);
}

function summarizeSamples(samples) {
    const sorted = [...samples].sort((a, b) => a - b);
    return {
        p10: percentile(sorted, 10),
        med: percentile(sorted, 50),
        p90: percentile(sorted, 90),
        min: sorted[0],
        max: sorted[sorted.length - 1],
    };
}

// Evaluate whether B differs from A beyond measurement noise using both distribution separation
// (p10/p90 overlap + paired sign consistency across interleaved A/B pairs).
function classifyDelta(aSamples, bSamples, aStats, bStats) {
    const n = Math.min(aSamples.length, bSamples.length);
    let bSlower = 0;
    let bFaster = 0;
    for (let i = 0; i < n; i++) {
        if (bSamples[i] > aSamples[i]) bSlower++;
        else if (bSamples[i] < aSamples[i]) bFaster++;
    }
    const pct = aStats.med > 0 ? ((bStats.med - aStats.med) / aStats.med) * 100 : 0;
    const disjoint = (bStats.p10 > aStats.p90 && pct > 0) || (aStats.p10 > bStats.p90 && pct < 0);
    // Two-sided binomial p < 0.01 for n=15 is >=13 or <=2; p < 0.035 is >=12 or <=3.
    const signThresh = n >= 15 ? Math.ceil(n * 0.8) : Math.ceil(n * 0.85);
    const aligned = (pct > 0 && bSlower >= signThresh) || (pct < 0 && bFaster >= signThresh);
    const beyond = disjoint || (aligned && Math.abs(pct) >= 1.5);
    const dir = pct > 0 ? "SLOWER" : pct < 0 ? "faster" : "same";
    return {
        pct,
        bSlower,
        bFaster,
        n,
        beyond,
        verdict: beyond ? `${dir} (beyond noise, ${bSlower}/${n} slower)` : `within noise (${bSlower}/${n} slower)`,
    };
}

function runInterleavedCompare(clang, cfg, caseSpec, purrSource, hasC0C5, opts, workRoot) {
    const env = makeEnv(cfg);
    const dirA = join(workRoot, `${cfg.preset}_${caseSpec.id}_A`);
    const dirB = join(workRoot, `${cfg.preset}_${caseSpec.id}_B`);
    const purrcA = opts.before;
    const purrcB = opts.after || cfg.purrc;

    const binA = buildBinary(clang, cfg, purrcA, purrSource, dirA, opts, hasC0C5);
    const binB = buildBinary(clang, cfg, purrcB, purrSource, dirB, opts, hasC0C5);

    const threadResults = [];
    for (const tm of opts.threads) {
        const aTick = [], bTick = [];
        const aTot = [], bTot = [];
        let refHash = null, refCksum = null, entities = 0, threads = 1;

        for (let r = 0; r < opts.runs; r++) {
            const ra = runExeOnce(binA.exePath, binA.dir, env, tm);
            const rb = runExeOnce(binB.exePath, binB.dir, env, tm);
            if (ra.hash !== rb.hash || ra.cksum !== rb.cksum || ra.entities !== rb.entities) {
                throw new Error(`HASH/STATE MISMATCH in ${caseSpec.label} (${tm}) run ${r}: A=(ent=${ra.entities}, cksum=${ra.cksum}, hash=${ra.hash}) vs B=(ent=${rb.entities}, cksum=${rb.cksum}, hash=${rb.hash})`);
            }
            if (refHash === null) {
                refHash = ra.hash;
                refCksum = ra.cksum;
                entities = ra.entities;
                threads = ra.threads;
            } else if (ra.hash !== refHash) {
                throw new Error(`Non-deterministic hash across runs in ${caseSpec.label} (${tm}): ${refHash} vs ${ra.hash}`);
            }
            aTick.push(ra.tickMedUs);
            bTick.push(rb.tickMedUs);
            aTot.push(ra.totalMedUs);
            bTot.push(rb.totalMedUs);
        }

        const aTickStats = summarizeSamples(aTick);
        const bTickStats = summarizeSamples(bTick);
        const aTotStats = summarizeSamples(aTot);
        const bTotStats = summarizeSamples(bTot);
        const tickDiff = classifyDelta(aTick, bTick, aTickStats, bTickStats);
        const totDiff = classifyDelta(aTot, bTot, aTotStats, bTotStats);

        threadResults.push({
            mode: tm,
            threads,
            entities,
            hash: refHash,
            cksum: refCksum,
            aTickStats,
            bTickStats,
            aTotStats,
            bTotStats,
            tickDiff,
            totDiff,
        });
    }

    if (threadResults.length === 2 && threadResults[0].hash !== threadResults[1].hash) {
        throw new Error(`ST vs MT HASH MISMATCH in ${caseSpec.label}: ST=${threadResults[0].hash} vs MT=${threadResults[1].hash}`);
    }

    return { caseSpec, binA, binB, threadResults };
}

function buildCases(opts) {
    const cases = [];
    for (const epk of opts.entitiesPerKindList) {
        const totalEnt = epk * 64;
        for (const pct of opts.tagPctList) {
            for (const t of opts.tags) {
                if (t === 0 && pct !== opts.tagPctList[0]) continue; // 0 tags is identical for all tagPct
                const suffix = `${totalEnt}e_${pct}p`;
                if (t === 0) {
                    cases.push({
                        id: `0_none_${totalEnt}e`,
                        label: `0 tags (${totalEnt}e)`,
                        tags: 0,
                        mode: "plain",
                        entitiesPerKind: epk,
                        tagPct: 0,
                        realPath: null,
                    });
                } else {
                    cases.push({
                        id: `${t}_arch_${suffix}`,
                        label: `${t}t arch (${totalEnt}e, ${pct}%)`,
                        tags: t,
                        mode: "plain",
                        entitiesPerKind: epk,
                        tagPct: pct,
                        realPath: null,
                    });
                    if (!opts.noSparse) {
                        cases.push({
                            id: `${t}_sparse_${suffix}`,
                            label: `${t}t sparse (${totalEnt}e, ${pct}%)`,
                            tags: t,
                            mode: "sparse",
                            entitiesPerKind: epk,
                            tagPct: pct,
                            realPath: null,
                        });
                    }
                }
            }
            if (opts.extra && pct === opts.tagPctList[0]) {
                cases.push({ id: `1_this_${totalEnt}e`, label: `1t this (${totalEnt}e)`, tags: 1, mode: "this", entitiesPerKind: epk, tagPct: pct, realPath: null });
                cases.push({ id: `3_typed_${totalEnt}e`, label: `3t Entity<C0> (${totalEnt}e)`, tags: 3, mode: "typed", entitiesPerKind: epk, tagPct: pct, realPath: null });
                cases.push({ id: `3_helper_${totalEnt}e`, label: `3t helper (${totalEnt}e)`, tags: 3, mode: "helper", entitiesPerKind: epk, tagPct: pct, realPath: null });
            }
        }
    }
    for (const rp of opts.realGames) {
        const nm = basename(rp, ".purr");
        cases.push({
            id: `real_${nm}`,
            label: `real:${nm}`,
            realPath: rp,
        });
    }
    return cases;
}

function fmtStat(s) {
    return `${s.med.toFixed(1)} [${s.p10.toFixed(1)}..${s.p90.toFixed(1)}]`;
}

function main() {
    const opts = parseArgs(process.argv);
    const clang = findClang(opts.clang);
    const cases = buildCases(opts);
    const workRoot = opts.keepDir || mkdtempSync(join(tmpdir(), "purr-bench-arch-"));
    if (opts.keepDir) mkdirSync(workRoot, { recursive: true });

    const compareMode = Boolean(opts.before);
    console.log(`Archetype explosion benchmark: ${opts.ticks} ticks (${opts.warmup} warmup), runs=${opts.runs}, threads=${opts.threads.join(",")}`);
    if (compareMode) {
        console.log(`  Before (A): ${opts.before}`);
        console.log(`  After  (B): ${opts.after || "<preset purrc>"}`);
    }
    if (opts.purrcArgs.length) console.log(`  Extra purrc args: ${opts.purrcArgs.join(" ")}`);
    console.log("");

    try {
        for (const preset of opts.presets) {
            const cfg = presetConfig(preset);
            console.log(`=== Preset: ${preset} ===`);
            if (compareMode) {
                console.log(
                    "Case".padEnd(28) +
                    "Thr".padEnd(7) +
                    "Arch".padStart(5) +
                    "C MB (A->B)".padStart(14) +
                    "clang s(A->B)".padStart(15) +
                    "  Tick A med[p10..p90]".padEnd(26) +
                    "  Tick B med[p10..p90]".padEnd(26) +
                    "  Delta%".padStart(9) +
                    "  Verdict"
                );
                console.log("-".repeat(158));
                for (const c of cases) {
                    const purrSource = c.realPath ? readFileSync(c.realPath, "utf8") : generatePurr({
                        tagCount: c.tags,
                        mode: c.mode,
                        entitiesPerKind: c.entitiesPerKind,
                        tagPct: c.tagPct,
                    });
                    const res = runInterleavedCompare(clang, cfg, c, purrSource, !c.realPath, opts, workRoot);
                    const cMB = `${(res.binA.cBytes / 1048576).toFixed(2)}->${(res.binB.cBytes / 1048576).toFixed(2)}`;
                    const clS = `${res.binA.clangSec.toFixed(2)}->${res.binB.clangSec.toFixed(2)}`;
                    for (const tr of res.threadResults) {
                        const pctStr = `${tr.tickDiff.pct >= 0 ? "+" : ""}${tr.tickDiff.pct.toFixed(1)}%`;
                        console.log(
                            c.label.padEnd(28) +
                            `${tr.mode}(${tr.threads})`.padEnd(7) +
                            String(res.binB.archetypes).padStart(5) +
                            cMB.padStart(14) +
                            clS.padStart(15) +
                            `  ${fmtStat(tr.aTickStats)}`.padEnd(26) +
                            `  ${fmtStat(tr.bTickStats)}`.padEnd(26) +
                            pctStr.padStart(9) +
                            `  ${tr.tickDiff.verdict}`
                        );
                        const totPct = `${tr.totDiff.pct >= 0 ? "+" : ""}${tr.totDiff.pct.toFixed(1)}%`;
                        console.log(
                            "  [tick+hash]".padEnd(28) +
                            "".padEnd(7) +
                            "".padStart(5) +
                            "".padStart(14) +
                            "".padStart(15) +
                            `  ${fmtStat(tr.aTotStats)}`.padEnd(26) +
                            `  ${fmtStat(tr.bTotStats)}`.padEnd(26) +
                            totPct.padStart(9) +
                            `  ${tr.totDiff.verdict}  hash=${tr.hash}`
                        );
                    }
                }
            } else {
                const env = makeEnv(cfg);
                console.log(
                    "Case".padEnd(32) +
                    "Arches".padStart(7) +
                    "C (MB)".padStart(9) +
                    "purrc(ms)".padStart(11) +
                    "clang(s)".padStart(10) +
                    "tick med(us)".padStart(15) +
                    "tick+hash(us)".padStart(16) +
                    "  cksum            hash"
                );
                console.log("-".repeat(134));
                for (const c of cases) {
                    const purrSource = c.realPath ? readFileSync(c.realPath, "utf8") : generatePurr({
                        tagCount: c.tags,
                        mode: c.mode,
                        entitiesPerKind: c.entitiesPerKind,
                        tagPct: c.tagPct,
                    });
                    const dir = join(workRoot, `${cfg.preset}_${c.id}`);
                    const bin = buildBinary(clang, cfg, cfg.purrc, purrSource, dir, opts, !c.realPath);
                    for (const tm of opts.threads) {
                        const r = runExeOnce(bin.exePath, bin.dir, env, tm);
                        console.log(
                            `${c.label}${opts.threads.length > 1 ? ` [${tm}]` : ""}`.padEnd(32) +
                            String(bin.archetypes).padStart(7) +
                            (bin.cBytes / (1024 * 1024)).toFixed(2).padStart(9) +
                            bin.purrcMs.toFixed(0).padStart(11) +
                            bin.clangSec.toFixed(2).padStart(10) +
                            `${r.tickMedUs.toFixed(1)} (${r.tickMinUs.toFixed(1)})`.padStart(15) +
                            `${r.totalMedUs.toFixed(1)} (${r.totalMinUs.toFixed(1)})`.padStart(16) +
                            `  ${r.cksum} ${r.hash}`
                        );
                    }
                    if (opts.breakdown) {
                        const sorted = [...bin.buckets.entries()].sort((a, b) => b[1].bytes - a[1].bytes);
                        console.log(`  [C breakdown for ${c.label}: ${(bin.cBytes / 1024).toFixed(1)} KiB total]`);
                        for (const [cat, info] of sorted) {
                            const pct = (100 * info.bytes / bin.cBytes).toFixed(1);
                            console.log(`    ${cat.padEnd(46)} ${(info.bytes / 1024).toFixed(1).padStart(9)} KiB (${pct.padStart(5)}%)  n=${info.count}`);
                        }
                    }
                }
            }
            console.log("");
        }
    } finally {
        if (!opts.keepDir) {
            rmSync(workRoot, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
        } else {
            console.log(`Kept generated files in ${workRoot}`);
        }
    }
}

main();
