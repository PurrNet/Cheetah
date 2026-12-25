// What a frame's input costs, before and after a change: the platform's poll with what views and
// a tick's sample make of it, the player's camera, and the page's devices written for the program. Takes seconds.
//
//   node tools/bench_input.mjs [--before <commit>] [--clang <clang>] [--work <dir>]
//     --before  measures that commit's files too, and prints both
//     --work    where the program is built (default: build/bench-input)
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { stripTypeScriptTypes } from "node:module";
import { dirname, join, resolve } from "node:path";
import { performance } from "node:perf_hooks";
import { fileURLToPath, pathToFileURL } from "node:url";

const repo = dirname(dirname(fileURLToPath(import.meta.url)));
const args = process.argv.slice(2);
const opt = (name, fallback) => (args.includes(name) ? args[args.indexOf(name) + 1] : fallback);
const work = resolve(opt("--work", join(repo, "build", "bench-input")));
const clang = opt("--clang", "clang");
const PAGE = "web/packages/cheetah/src/input.ts", LAYOUT = "web/packages/cheetah/src/embed.g.ts";

const driver = `
#include <stdio.h>
#include <string.h>
#include "embedded.h"
#include "purr/embed.h"
#include "purr/platform.h"
#include "purr/time.h"
#include "purr/views.h"
#if __has_include("purr/player_camera.h")
#include "purr/player_camera.h"
#endif

enum { FRAMES = 200000, TIMES = 9 };
static purr_devices devices;
static purr_views views;
static volatile uint32_t kept;

// Frames of a player who holds a key and moves the mouse, or does nothing; a tick samples every other one
static double frames(const bool plays)
{
    double best = 1e9;
    for (int time = 0; time < TIMES; time++) {
        purr_embed_input in = {.gamepad = plays};
        const uint64_t from = purr_time_now_ns();
        for (uint32_t i = 0; i < FRAMES; i++) {
            in.keys[2] = plays && i % 64u < 40u ? 64u : 0u;
            in.mouse_x = plays ? (float)(i % 800u) : 0.0f;
            purr_platform_embed_frame(&in, purr_f2(800.0f, 600.0f));
            purr_platform_poll(&devices);
            purr_views_begin(&views, &devices);
            if (i % 2u) purr_devices_consume(&devices);
            kept += views.devices.keyboard.w.pressed;
        }
        const double ns = (double)(purr_time_now_ns() - from) / FRAMES;
        if (ns < best) best = ns;
    }
    return best;
}

int main(void)
{
    const double plays = frames(true), idle = frames(false);
    printf("%.1f %.1f", plays, idle);
#if __has_include("purr/player_camera.h")
    purr_camera_sent sent = {0};
    double best = 1e9;
    for (int time = 0; time < TIMES; time++) {
        const uint64_t from = purr_time_now_ns();
        for (uint32_t i = 0; i < FRAMES; i++) {
            const double at = (double)i;
            purr_camera_send(&sent, &(purr_camera_now){at, 2.0, -at, 10.0, at * 0.5, 0.0, 60.0f, 1.7f, 0.1f, 500.0f, 5.0f, false});
            kept += (uint32_t)sent.angles[1];
        }
        const double ns = (double)(purr_time_now_ns() - from) / FRAMES;
        if (ns < best) best = ns;
    }
    printf(" %.1f", best);
#endif
    return 0;
}
`;

const run = (command, list, options = {}) => {
    const done = spawnSync(command, list, { encoding: "utf8", maxBuffer: 1 << 28, windowsHide: true, ...options });
    if (done.status !== 0) {
        console.error(`bench_input: ${command} ${list[0]} failed\n${done.error?.message ?? ""}${done.stdout}${done.stderr}`);
        process.exit(1);
    }
    return done.stdout;
};

// The files of a commit, or the tree's own
function treeOf(commit) {
    if (!commit) return repo;
    const to = join(work, "before");
    rmSync(to, { recursive: true, force: true });
    mkdirSync(to, { recursive: true });
    const files = run("git", ["archive", "--format=tar", commit, "engine", "platform/include", "platform/src", "web/packages/cheetah/src"], { cwd: repo, encoding: "buffer" });
    run("tar", ["-xf", "-"], { cwd: to, input: files });
    return to;
}

function native(tree, name) {
    const source = join(work, "bench_input.c"), program = join(work, `${name}${process.platform === "win32" ? ".exe" : ""}`);
    writeFileSync(source, driver);
    const engine = ["devices.c", "views.c", "player_camera.c", "math.c", "time.c"].map((f) => join(tree, "engine/src", f));
    // The poll needs little of what else the platform's file has, which stays unresolved
    const loose = process.platform === "win32" ? "-Wl,/force:unresolved,/ignore:4088" : process.platform === "darwin" ? "-Wl,-undefined,dynamic_lookup" : "-Wl,--unresolved-symbols=ignore-all";
    run(clang, ["-std=c17", "-O2", "-ffp-contract=off", "-w", "-D_CRT_SECURE_NO_WARNINGS", ...["engine/include", "platform/include", "platform/src"].map((f) => `-I${join(tree, f)}`),
        source, join(tree, "platform/src/platform.c"), ...engine.filter((file) => existsSync(file)), loose, "-o", program]);
    return run(program, []).trim().split(" ").map(Number);
}

async function page(tree, name) {
    const module = join(work, `${name}.mjs`), plain = (file) => stripTypeScriptTypes(readFileSync(join(tree, file), "utf8"), { mode: "transform" });
    if (existsSync(join(tree, LAYOUT))) writeFileSync(join(work, `${name}-embed.mjs`), plain(LAYOUT));
    writeFileSync(module, plain(PAGE).replace("./embed.g.js", `./${name}-embed.mjs`));
    const { PageDevices } = await import(pathToFileURL(module).href);
    const heard = new Map(), pad = { connected: true, mapping: "standard", axes: [0, 0, 0, 0], buttons: Array.from({ length: 17 }, () => ({ pressed: false, value: 0 })) };
    Object.defineProperty(globalThis, "navigator", { value: { getGamepads: () => [pad], maxTouchPoints: 0 }, configurable: true });
    const target = {
        innerWidth: 800, innerHeight: 600, document: { pointerLockElement: null }, navigator: globalThis.navigator,
        addEventListener: (event, to) => heard.set(event, to), removeEventListener() { }, matchMedia: () => ({ matches: false }),
    };
    const devices = new PageDevices(target), program = new Uint8Array(4096), buffer = program.buffer;
    // One read into bytes of the page's goes into the program's memory after, as Purr.host does it
    const frame = devices.read ? () => program.set(devices.read(() => { }), 1024) : () => devices.write(buffer, 1024, () => { });
    heard.get("keydown")?.({ code: "KeyW", key: "w", repeat: false, target: null, preventDefault() { } });
    let best = Infinity;
    for (let time = 0; time < 12; time++) {
        const from = performance.now();
        for (let i = 0; i < 50000; i++) frame();
        best = Math.min(best, (performance.now() - from) * 1e6 / 50000);
    }
    return best;
}

mkdirSync(work, { recursive: true });
const rows = [];
for (const [name, commit] of [["before", opt("--before", "")], ["now", ""]]) {
    if (name === "before" && !commit) continue;
    const tree = treeOf(commit);
    const [plays, idle, camera] = native(tree, name);
    rows.push([name, plays, idle, camera, await page(tree, name)]);
}
const cell = (value) => (value === undefined ? "-" : typeof value === "number" ? `${value.toFixed(1)} ns` : value).padStart(14);
console.log(["", "poll, playing", "poll, idle", "the camera", "page's devices"].map(cell).join(""));
for (const row of rows) console.log(row.map(cell).join(""));
