// Reuse a test player's game and host objects. Compare fixed, late-bit
// and arrival-margin clocks with the same game and managed adapter.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { copyFileSync, cpSync, mkdirSync, readFileSync, readdirSync, realpathSync, writeFileSync } from "node:fs";
import { basename, dirname, isAbsolute, join, relative, resolve, sep } from "node:path";
import { leadSession } from "./lead-link.mjs";

const [work, install, destination, kind] = process.argv.slice(2);
const canary = kind === "--canary";
assert.ok(process.platform === "win32" && process.env.PURR_HIDDEN === "1" && !process.env.PURR_EXTERNAL_DIRS &&
    !process.env.PURR_TRIAL_KEY && !process.env.FLY_APP_NAME && work && install && destination &&
    process.argv.length === (canary ? 6 : 5),
    "Pass the standalone test work directory, its installed purr root and a new trial directory [--canary].");
const root = resolve(import.meta.dirname, "../../..");
const project = join(resolve(work), "project-standalone");
const engine = join(project, "Assets/.purr/native-release/engine");
const cache = "project-standalone/Library/PurrPlayer/windows";
const windows = join(resolve(work), cache);
const library = "player/Trial_Data/StreamingAssets/Purr/purr_embed.dll";
const runtime = resolve(install, "mingw");
const baseline = readFileSync(join(windows, "gen/purr_embed.def"), "utf8");
assert.ok(readFileSync(join(work, library)).equals(readFileSync(join(windows, "purr_embed.dll"))),
    "Rebuild the standalone player before comparing its embedding library.");
const objects = readdirSync(engine).filter(file => file.endsWith(".o"));
assert.ok(objects.includes("session.c.o"));
const other = objects.filter(o => o !== "session.c.o").map(o => join(engine, o));
const target = ["--target=x86_64-w64-windows-gnu", "--sysroot=" + join(runtime, "sysroot")];
const clang = (...args) => execFileSync("clang", [...target, ...args],
    { windowsHide: true, cwd: root, timeout: 90000, stdio: "inherit" });

const output = join(realpathSync(dirname(resolve(destination))), basename(resolve(destination)));
const child = relative(realpathSync(join(work, "player")), output);
assert.ok(isAbsolute(child) || child === ".." || child.startsWith(".." + sep),
    "Place the trial outside the original player.");
mkdirSync(output);
for (const mode of ["fixed", "adaptive", "margin"]) {
    const dir = join(output, mode);
    mkdirSync(join(dir, cache), { recursive: true });
    writeFileSync(join(dir, canary ? "lead-canary" : "lead-trial"), mode);
    copyFileSync(join(windows, "player.simulation"), join(dir, cache, "player.simulation"));
    cpSync(join(work, "player"), join(dir, "player"), {
        recursive: true, filter: path => resolve(path) !== resolve(work, library),
    });
    const session = join(dir, "session.c.o");
    const def = join(dir, "purr_embed.def");
    const room = join(dir, "consensus.c.o"); // What says to the relay whether this player is told how early inputs came
    const { flags, symbols } = leadSession(mode, baseline);
    writeFileSync(def, baseline);
    const options = ["-std=c17", "-O3", "-g", "-gcodeview", "-fno-fast-math", "-ffp-contract=off",
        "-ffunction-sections", "-fdata-sections", "-D_CRT_SECURE_NO_WARNINGS", "-Iengine/include", ...flags];
    clang(...options, "-c", canary ? "unity/tests/consensus/canary-session.c" : "engine/src/session.c", "-o", session);
    clang(...options, "-Iplatform/include", "-Iplatform/src", "-c", "platform/src/consensus.c", "-o", room);
    clang("-shared", join(windows, "embed_host.o"), ...other, session, room,
        resolve(install, "lib/native/libpurr_platform.a"), def, ...symbols.map(name => "-Wl,-u," + name),
        "-o", join(dir, library), "-O3", "-g", "-fuse-ld=lld",
        "-lmingw32", "-lmingwex", "-lmoldname", "-lmsvcrt", "-lkernel32", "-luser32", "-lgdi32",
        "-lshell32", "-ladvapi32", "-lws2_32", "-lsecur32", "-lole32", "-nodefaultlibs",
        join(runtime, "libclang_rt.builtins-x86_64.a"));
}
