// `purr unity --android`: what purr writes and links for a Unity Android player's game (build.c, purr_unity_android
// and link_android), with no NDK and no Android compiler. The controlled compiler/linker of build_overlap_test.mjs
// stands for clang, a folder with the files purr looks for stands for Google's NDK (ANDROID_NDK_HOME), and the
// installation has a platform layer's library for each of Android's CPUs: so each CPU's link line is checked, with
// the functions of purr/embed.h it keeps for Unity's package to call, without linking a library an Android device
// could load. That a real link's library has them is seen only where there's an NDK.
import { spawn, spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, utimesSync, writeFileSync } from "node:fs";
import { delimiter, dirname, join, relative, resolve, sep } from "node:path";
import assert from "node:assert/strict";

const [purr, compiler, work, header] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const installation = join(root, "installation"), bin = join(installation, "bin");
const tools = join(root, "tools", "bin"), events = join(root, "events"), links = join(root, "links.txt");
const empty = join(root, "nothing"); // A home with no Android SDK in it
for (const folder of [bin, tools, events, empty]) mkdirSync(folder, { recursive: true });
const suffix = process.platform === "win32" ? ".exe" : "";
cpSync(purr, join(bin, `purr${suffix}`));
cpSync(compiler, join(tools, `clang${suffix}`));
for (const original of new Set([dirname(purr), dirname(compiler)])) {
    for (const name of readdirSync(original).filter(name => name.endsWith(".dll"))) {
        cpSync(join(original, name), join(bin, name));
        cpSync(join(original, name), join(tools, name));
    }
}
const saved = new Date("2021-01-01T00:00:00Z");
function put(path, text, time = saved) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
    utimesSync(path, time, time);
}
const abis = [["arm64-v8a", "aarch64"], ["x86_64", "x86_64"]]; // As Android names its CPUs, and as clang does
put(join(installation, "include", "purr", "run.h"), "// fixture\n");
put(join(installation, "include", "purr", "embed.h"), "// fixture\n");
put(join(installation, "mingw", "libclang_rt.builtins-x86_64.a"), "fixture");
put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\n");
put(join(installation, "src", "engine", "engine.c"), "// engine source\n");
const platform = abi => join(installation, "lib", "android", abi, "libpurr_platform.a");
for (const [abi] of abis) put(platform(abi), "!<arch>\n");
// The NDK's toolchain for this machine: Android 10's C library and the compiler's runtime, for each CPU
const host = process.platform === "win32" ? "windows-x86_64" : process.platform === "darwin" ? "darwin-x86_64" : "linux-x86_64";
const ndk = join(root, "ndk"), prebuilt = join(ndk, "toolchains", "llvm", "prebuilt", host);
const builtins = arch => join(prebuilt, "lib", `libclang_rt.builtins-${arch}-android.a`);
for (const [, arch] of abis) {
    put(join(prebuilt, "sysroot", "usr", "lib", `${arch}-linux-android`, "29", "libc.so"), "fixture");
    put(builtins(arch), "fixture");
}
const env = { ...process.env, PURR_HIDDEN: "1", PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_LINKS: links,
    LLVM_ROOT: dirname(tools), PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}`, ANDROID_NDK_HOME: ndk };
// Nothing of this machine's own Android tools, and no leave to download Google's
for (const name of ["PURRC_TIMES", "ANDROID_NDK_ROOT", "ANDROID_HOME", "ANDROID_SDK_ROOT", "PURR_ACCEPT_ANDROID_LICENSE", "PURR_INTERACTIVE"]) {
    delete env[name];
}

function run(args, extra = {}) {
    const child = spawn(join(bin, `purr${suffix}`), args, { env: { ...env, ...extra }, windowsHide: true });
    let said = "";
    child.stdout.on("data", data => said += data);
    child.stderr.on("data", data => said += data);
    child.stdin.end();
    const timer = setTimeout(() => child.kill(), 60000);
    return new Promise((accept, reject) => {
        child.on("error", reject);
        child.on("close", code => { clearTimeout(timer); accept({ code, said }); });
    });
}
// A path as purr writes it in an argument: with forward slashes on any system
const same = (a, b) => resolve(a) === resolve(b);
// The links purr ran since the last call, each as its arguments
function linked() {
    const text = existsSync(links) ? readFileSync(links, "utf8") : "";
    rmSync(links, { force: true });
    return text.split("\n\n").filter(link => link.trim()).map(link => link.split("\n").filter(line => line));
}
// As much of a shared library as purr reads: an ELF file for this CPU, with the note that says it's Android's
function androidLibrary(arch) {
    const file = Buffer.alloc(64 + 56 + 24);
    file.write("\x7fELF\x02\x01\x01", "latin1");
    file.writeUInt16LE(3, 16); // A shared one
    file.writeUInt16LE({ aarch64: 183, x86_64: 62 }[arch], 18);
    file.writeUInt32LE(64, 32); // Its one segment's header, and its size
    file.writeUInt16LE(56, 54);
    file.writeUInt16LE(1, 56);
    file.writeUInt32LE(4, 64); // ...a note's
    file.writeUInt32LE(120, 64 + 8);
    file.writeUInt32LE(24, 64 + 32);
    file.writeUInt32LE(4, 64 + 48);
    file.writeUInt32LE(8, 120);
    file.writeUInt32LE(4, 124);
    file.writeUInt32LE(1, 128);
    file.write("Android", 132, "latin1");
    file.writeUInt32LE(29, 140);
    return file;
}
function find(folder, name, found = []) {
    for (const entry of readdirSync(folder, { withFileTypes: true })) {
        if (entry.isDirectory()) find(join(folder, entry.name), name, found);
        else if (entry.name === name) found.push(join(folder, entry.name));
    }
    return found;
}

try {
    const version = await run(["--version"]);
    assert.equal(version.code, 0, version.said);
    put(join(installation, "VERSION"), /^purr (\S+)/m.exec(version.said)[1]);

    // What purr/embed.h declares, in its order (as embed_exports_test.cmake reads it): exclude the dev-only
    // console and the function the generated host calls itself
    const declared = [...readFileSync(header, "utf8").matchAll(/\n[A-Za-z_][A-Za-z0-9_ ]*[ *](purr_embed_[a-z_]+)\(/g)].map(match => match[1]);
    assert(declared.length >= 20, `purr/embed.h: only ${declared.length} functions read of it: this test no longer reads the header`);
    const kept = declared.filter(name => name !== "purr_embed_made_by" && name !== "purr_embed_console");

    const game = join(root, "game"), out = join(root, "out");
    put(join(game, "game.purr"), "scene Main { }\nsingleton State { int value; }\nsystem Tick(mut State state) { state.value = 1; }\n");
    const built = await run(["unity", game, "--android", "-o", out]);
    assert.equal(built.code, 0, built.said);
    assert.match(built.said, /purr: built the game for Unity's Android player in /, built.said);
    for (const [abi] of abis) assert.match(built.said, new RegExp(`purr: linking Android ${abi}\\r?\\n`), built.said);

    // One library for each CPU, by the name Unity's package loads, each linked once
    const made = linked().filter(link => link.includes("-shared"));
    assert.equal(made.length, abis.length, `one link for each of Android's CPUs:\n${built.said}`);
    for (const [index, [abi, arch]] of abis.entries()) {
        const link = made[index], whole = link.join("\n");
        const library = join(out, "android", abi, "libpurr_game.so");
        assert(same(link[link.indexOf("-o") + 1], library), `${abi}: the library is ${library}:\n${whole}`);
        assert(existsSync(library), `${abi}: ${library} is there`);
        // For that CPU's Android 10, against the NDK's libraries
        assert(link.includes(`--target=${arch}-linux-android29`), `${abi}: its target:\n${whole}`);
        const sysroot = link.find(item => item.startsWith("--sysroot="));
        assert(sysroot && same(sysroot.slice(10), join(prebuilt, "sysroot")), `${abi}: the NDK's sysroot:\n${whole}`);
        // The game and its table, compiled for this CPU, with this CPU's platform layer and compiler runtime
        const other = abis[1 - index][0];
        const objects = link.filter(item => item.endsWith(".o")).map(item => relative(join(game, ".purr"), item).split(sep));
        for (const name of ["game.o", "library.o", "engine.c.o"]) {
            const object = objects.find(parts => parts[parts.length - 1] === name);
            assert(object && existsSync(join(game, ".purr", ...object)), `${abi}: ${name} is linked:\n${whole}`);
        }
        assert(objects.every(parts => parts.includes(abi) && !parts.includes(other)), `${abi}: each object is this CPU's own:\n${whole}`);
        assert(link.some(item => same(item, platform(abi))), `${abi}: the platform layer's library for it:\n${whole}`);
        assert(!link.some(item => same(item, platform(other))), `${abi}: not ${other}'s platform layer:\n${whole}`);
        assert(same(link[link.length - 1], builtins(arch)), `${abi}: the compiler's runtime for it, last:\n${whole}`);
        // Every retained function of purr/embed.h is asked for by name: the platform layer's library links only what is, and
        // Unity's package finds each by its name in the library
        assert.deepEqual(link.filter(item => item.startsWith("-Wl,-u,")).map(item => item.slice(7)), kept, `${abi}: purr/embed.h's functions:\n${whole}`);
        // A C function nothing defines fails the link; pages of 16 KiB; Android's own libraries and no others
        for (const flag of ["-fuse-ld=lld", "-Wl,--no-undefined", "-Wl,-z,max-page-size=16384", "-nodefaultlibs", "-lc", "-lm", "-ldl", "-landroid", "-llog"]) {
            assert(link.includes(flag), `${abi}: ${flag}:\n${whole}`);
        }
        assert(!link.includes("-Wl,--gc-sections"), `${abi}: a debug build keeps its sections:\n${whole}`);
    }
    // The map of Unity's prefabs and scenes (this game names none) and which game it is, beside the libraries
    assert.equal(readFileSync(join(out, "unity.json"), "utf8"), "{\"assets\": []}\n");
    assert.match(readFileSync(join(out, "game-hash"), "utf8"), /^[0-9A-F]{16}$/);
    // The library's own C: the game's table for the host that's in the library, and no pack for a game with no assets
    const [own] = find(join(game, ".purr"), "library.c");
    assert(own && existsSync(join(events, "library.c")), `library.c is written and compiled:\n${built.said}`);
    const text = readFileSync(own, "utf8");
    assert.match(text, /#define PURR_HAS_EMBED 1/);
    assert.match(text, /PURR_HOST_EXPORT const purr_host_game \*purr_host_library\(void\)/);
    assert.match(text, /A game with no assets has no pack[^]*\*size = 0;\n    return NULL;/);
    assert.doesNotMatch(text, /\.incbin/);

    // A release collects unused sections, and a game with assets has its pack in the library: the pack's bytes are
    // assembled in from the file the build made
    const packed = join(root, "packed"), packedOut = join(root, "packed out");
    put(join(packed, "rules.txt"), "the rules of the game\n");
    put(join(packed, "game.purr"), "asset string rules = \"rules.txt\";\nscene Main { }\nsingleton State { int value; }\n"
        + "system Tick(mut State state) { state.value = rules.length; }\n");
    const release = await run(["unity", packed, "--android", "--release", "-o", packedOut]);
    assert.equal(release.code, 0, release.said);
    const releases = linked().filter(link => link.includes("-shared"));
    assert.equal(releases.length, abis.length, release.said);
    for (const link of releases) assert(link.includes("-Wl,--gc-sections"), `a release collects unused sections:\n${link.join("\n")}`);
    const [withPack] = find(join(packed, ".purr"), "library.c");
    const incbin = /\.incbin \\"([^"\\]+)\\"/.exec(readFileSync(withPack, "utf8"));
    assert(incbin, `the pack is assembled into the library:\n${readFileSync(withPack, "utf8")}`);
    assert(!incbin[1].includes("\\") && readFileSync(incbin[1]).includes("the rules of the game"), `...from the build's pack: ${incbin[1]}`);

    // A link of more than Windows' command line holds (32,767 characters), as an engine's objects are in a project deep
    // in folders, is given in a file: with all of it, and nothing left beside the libraries, which go in the app
    const long = join(root, "long"), longOut = join(root, "long out");
    put(join(long, "game.purr"), readFileSync(join(game, "game.purr")));
    const names = Array.from({ length: 240 }, (_, index) => `libthe_name_of_a_library_as_long_as_the_path_of_an_object_${index}.so`);
    for (const [abi, arch] of abis) for (const name of names) put(join(long, abi, name), androidLibrary(arch));
    const filled = await run(["unity", long, "--android", "-o", longOut]);
    assert.equal(filled.code, 0, filled.said);
    const longs = linked().filter(link => link.includes("-shared"));
    assert.equal(longs.length, abis.length, filled.said);
    for (const [index, [abi]] of abis.entries()) {
        const length = longs[index].join(" ").length;
        assert(length > 32767, `${abi}: the link is longer than a command line: ${length}`);
        for (const name of names) assert(longs[index].includes(`-l:${name}`), `${abi}: ${name} is linked`);
        assert.deepEqual(readdirSync(join(longOut, "android", abi)).sort(), ["libpurr_game.so", ...names].sort());
    }

    // An installation with no platform layer for one of Android's CPUs says so, and what to do
    rmSync(platform("x86_64"));
    const partial = await run(["unity", game, "--android", "-o", join(root, "partial")]);
    assert.equal(partial.code, 1, partial.said);
    assert.match(partial.said, /purr: this installation can't build Android games: .*x86_64 is missing\r?\n {2}= note: reinstall purr/, partial.said);
    assert(!existsSync(join(root, "partial", "android", "x86_64", "libpurr_game.so")));
    put(platform("x86_64"), "!<arch>\n");
    linked();

    // An SDK's own NDK, its newest: up to r25 clang's runtime is in lib64/, under another name for its version.
    // r22's has no atomics for arm64
    const sdk = join(root, "sdk");
    for (const [release, clang, old] of [["22.1.7171670", "lib64/clang/11.0.5", true],
        ["23.2.8568313", "lib64/clang/12.0.9"], ["28.1.13356709", "lib/clang/19"]]) {
        const its = join(sdk, "ndk", release, "toolchains", "llvm", "prebuilt", host);
        for (const [, arch] of abis) {
            put(join(its, "sysroot", "usr", "lib", `${arch}-linux-android`, "29", "libc.so"), "fixture");
            put(join(its, clang, "lib", "linux", `libclang_rt.builtins-${arch}-android.a`), "fixture");
        }
        const found = await run(["unity", game, "--android", "-o", join(root, release)],
            { ANDROID_NDK_HOME: undefined, ANDROID_HOME: sdk, LOCALAPPDATA: empty, HOME: empty });
        if (old) {
            assert.equal(found.code, 1, `${release}:\n${found.said}`);
            assert.match(found.said, /purr: building for Android needs Google's Android NDK/, found.said);
            assert.equal(linked().length, 0, "nothing is linked with it");
            continue;
        }
        assert.equal(found.code, 0, `${release}:\n${found.said}`);
        const links = linked().filter(link => link.includes("-shared"));
        assert.equal(links.length, abis.length, `${release}:\n${found.said}`);
        for (const [index, [, arch]] of abis.entries()) {
            const whole = links[index].join("\n");
            assert(links[index].some(item => item.startsWith("--sysroot=") && same(item.slice(10), join(its, "sysroot"))), `${release}: its sysroot:\n${whole}`);
            assert(same(links[index].at(-1), join(its, clang, "lib", "linux", `libclang_rt.builtins-${arch}-android.a`)), `${release}: its runtime:\n${whole}`);
        }
    }

    // No NDK on the machine, and nobody to ask: purr says what it needs and how to let it download that, and
    // downloads nothing. ANDROID_NDK_HOME names a folder with no NDK; the home folders have no SDK
    const none = await run(["unity", game, "--android", "-o", join(root, "none")],
        { ANDROID_NDK_HOME: empty, LOCALAPPDATA: empty, HOME: empty });
    assert.equal(none.code, 1, none.said);
    assert.match(none.said, /purr: ANDROID_NDK_HOME doesn't hold an NDK that builds for Android 10 \(r23 or newer\)/, none.said);
    assert.match(none.said, /purr: building for Android needs Google's Android NDK/, none.said);
    assert.match(none.said, /= note: to accept the license, set PURR_ACCEPT_ANDROID_LICENSE=1/, none.said);
    assert.doesNotMatch(none.said, /Downloading/, none.said);
    assert(!existsSync(join(installation, "android")), "nothing is fetched into the installation");
    assert.equal(linked().length, 0, "and nothing is linked");

    // A host whose runs have a hidden console (Godot's on Windows): the input is a terminal's, what purr says goes
    // to a pipe, and a question would wait forever. NUL stands for that input: Windows calls it a terminal too
    const unseen = spawnSync(join(bin, `purr${suffix}`), ["unity", game, "--android", "-o", join(root, "unseen")],
        { env: { ...env, ANDROID_NDK_HOME: empty, LOCALAPPDATA: empty, HOME: empty }, windowsHide: true,
            stdio: ["ignore", "pipe", "pipe"], encoding: "utf8", timeout: 60000 });
    assert.equal(unseen.status, 1, unseen.stdout + unseen.stderr);
    assert.doesNotMatch(unseen.stdout, /\[y\/N\]/, "purr asks only where the question is seen");
    assert.match(unseen.stderr, /= note: to accept the license, set PURR_ACCEPT_ANDROID_LICENSE=1/, unseen.stderr);
    console.log("unity android: ok");
} finally {
    rmSync(root, { recursive: true, force: true });
}
