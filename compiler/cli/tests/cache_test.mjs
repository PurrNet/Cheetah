// Package-level cache correctness, with real native/web compilation.
// node compiler/cli/tests/cache_test.mjs --purr <installation>/bin/purr [--web] [--watch-only | --strip-only | --server-only | --optimization-only | --part modes|at-once|cache] [--keep]
// Copies the installation before changing headers or compiler timestamps.
// --part runs one third of the whole: build modes and stripping, several
// compiles at once, or cache correctness with runs and the server. The three
// can run at once, each in its own private installation.
// It needs a purr that can build games (an installation: `cmake --install` of
// the trees cmake/package.cmake names), so a build tree has it as a test only
// when it's told of one (PURR_TEST_INSTALLATION, compiler/cli/CMakeLists.txt).
import { createHash } from "node:crypto";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync, statSync, utimesSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { basename, dirname, isAbsolute, join, relative, resolve, sep } from "node:path";
import { gunzipSync } from "node:zlib";
import { run as program, start as begin, until } from "../../../tools/test_program.mjs";

const opts = { purr: null, web: false, watchOnly: false, stripOnly: false, serverOnly: false, optimizationOnly: false, part: null, keep: false };
const parts = ["modes", "at-once", "cache"];
for (let i = 2; i < process.argv.length; i++) {
    if (process.argv[i] === "--purr") {
        const value = process.argv[++i];
        if (!value || value.startsWith("--")) throw new Error("--purr needs an executable path");
        opts.purr = resolve(value);
    }
    else if (process.argv[i] === "--web") opts.web = true;
    else if (process.argv[i] === "--watch-only") opts.watchOnly = true;
    else if (process.argv[i] === "--strip-only") opts.stripOnly = true;
    else if (process.argv[i] === "--server-only") opts.serverOnly = true;
    else if (process.argv[i] === "--optimization-only") opts.optimizationOnly = true;
    else if (process.argv[i] === "--part") {
        const value = process.argv[++i];
        if (!parts.includes(value)) throw new Error(`--part needs one of ${parts.join(", ")}`);
        opts.part = value;
    }
    else if (process.argv[i] === "--keep") opts.keep = true;
    else if (process.argv[i] === "--help") {
        console.log("Usage: node compiler/cli/tests/cache_test.mjs --purr <installation>/bin/purr [--web] [--watch-only | --strip-only | --server-only | --optimization-only | --part modes|at-once|cache] [--keep]");
        process.exit(0);
    } else throw new Error(`unknown option ${process.argv[i]}`);
}
if (!opts.purr) throw new Error("pass --purr <installation>/bin/purr");
if (opts.part && (opts.watchOnly || opts.stripOnly || opts.serverOnly || opts.optimizationOnly))
    throw new Error("--part runs part of the whole test: leave out --watch-only, --strip-only, --server-only and --optimization-only");
const inPart = (part) => !opts.part || opts.part === part;
if (!existsSync(opts.purr) && existsSync(`${opts.purr}.exe`)) opts.purr += ".exe";

const env = { ...process.env, PURR_HIDDEN: "1" };
const served = /the game is at (http:\/\/127\.0\.0\.1:\d+\/)/;
const marker = new Date("2050-01-01T00:00:00Z");
const headerTime = new Date("2020-01-01T00:00:00Z");
const changedTime = new Date("2021-01-01T00:00:00Z");

function check(condition, message) {
    if (!condition) throw new Error(message);
}

function checkEngineHeaders(installation) {
    const engine = join(installation, "src", "engine");
    function visit(folder) {
        for (const entry of readdirSync(folder, { withFileTypes: true })) {
            const file = join(folder, entry.name);
            if (entry.isDirectory()) visit(file);
            else if (/\.[ch]$/.test(entry.name)) {
                for (const match of readFileSync(file, "utf8").matchAll(/^\s*#\s*include\s*"([^"]+)"/gm)) {
                    const header = match[1];
                    check(existsSync(join(dirname(file), header)) || existsSync(join(installation, "include", header)),
                        `installed engine source ${relative(installation, file)} is missing quoted header ${header}`);
                }
            }
        }
    }
    visit(engine);
    console.log("Installed engine's quoted headers are present.");
}

// `seconds`: after which a command that should have ended by itself is stopped, with what it started (its code is then
// null). A whole build on one job has taken over half an hour on a machine that others build on
async function run(executable, args, cwd, extra = {}, seconds = 7200) {
    const { code, out, why } = await program(executable, args, { cwd, env: { ...env, ...extra }, seconds });
    return { code, said: why ? `${out}\n${why}` : out };
}

async function serverTests(purr, root) {
    const game = join(root, "server-cache");
    mkdirSync(game);
    const source = "asset string rules = \"rules.txt\";\nasset string visual = \"visual.txt\";\n"
        + "singleton ServerState { int value; }\nscene Main { }\n"
        + "system Tick(mut ServerState state) { state.value = rules.length; }\n"
        + "view Show() { Debug.Assert(visual.length > 0); }\n";
    writeFileSync(join(game, "main.purr"), source);
    writeFileSync(join(game, "rules.txt"), "simulation");
    writeFileSync(join(game, "visual.txt"), "presentation");
    mkdirSync(join(game, ".build"));
    const player = join(game, ".build", `server-cache${process.platform === "win32" ? ".exe" : ""}`);
    writeFileSync(player, "preserve-player");
    const server = join(game, ".build", `server-cache-server${process.platform === "win32" ? ".exe" : ""}`);
    const pack = join(game, ".build", "server-cache-server.pack");
    const build = async (...flags) => {
        const result = await run(purr, ["build", game, ...flags], root, { PURR_HIDDEN: "1" });
        check(result.code === 0, `server build failed:\n${result.said}`);
        check(existsSync(server), "server executable has its own output name");
        check(readFileSync(player, "utf8") === "preserve-player", "server preserves the player executable");
    };
    // An older purr's build output left in build/
    const old = join(game, "build", basename(server));
    mkdirSync(join(game, "build"));
    writeFileSync(old, "an older purr's");
    const warned = await run(purr, ["build", game, "--server"], root, { PURR_HIDDEN: "1" });
    check(warned.code === 0 && warned.said.includes(`delete build/${basename(server)}, left by an older purr`),
        `a build beside an older purr's build/ says to delete it:\n${warned.said}`);
    check(readFileSync(join(game, ".build", ".gitignore"), "utf8").includes("*"), "git ignores .build/");
    rmSync(join(game, "build"), { recursive: true });
    await build("--server");
    check(readFileSync(pack).readUInt32LE(12) === 1, "Purr-only server retains simulation assets only");
    writeFileSync(join(game, "entry.c"), '#include "game.h"\n#include "purr/hosting.h"\n'
        + '_Static_assert(sizeof(ServerState) == 4, "server_header_changed");\n'
        + 'void purr_server_entry(purr_hosting_desc *host) { host->max_matches = 2; }\n');
    await build("--server");
    check(readFileSync(pack).readUInt32LE(12) === 2, "custom C conservatively retains server assets");
    await build("--strip-server-assets");
    check(readFileSync(pack).readUInt32LE(12) === 1, "custom C can explicitly opt into simulation pruning");
    writeFileSync(join(game, "main.purr"), source.replace("int value", "long value"));
    const changed = await run(purr, ["build", game, "--server"], root, { PURR_HIDDEN: "1" });
    check(changed.code !== 0 && changed.said.includes("server_header_changed"),
        `a generated header edit must rebuild the unchanged server C entry:\n${changed.said}`);
    writeFileSync(join(game, "main.purr"), source);
    await build("--server", "--release");
    const launched = await run(server, ["--anonymous", "--udp-only", "--frames", "2", "--port", "65533"], game,
        { PURR_HIDDEN: "1" });
    check(launched.code === 0 && launched.said.includes("dedicated server listening"),
        `installed release server failed:\n${launched.said}`);
    console.log("Dedicated server entry/header cache, asset policy, output isolation and bounded release run passed.");
}

function objectFiles(cache) {
    const files = [];
    function visit(folder) {
        if (!existsSync(folder)) return;
        for (const entry of readdirSync(folder, { withFileTypes: true })) {
            const path = join(folder, entry.name);
            if (entry.isDirectory()) visit(path);
            else if (entry.name.endsWith(".o")) files.push(path);
        }
    }
    visit(cache);
    return files;
}

function mark(cache) {
    // Sentinel timestamps make reuse observable without clock resolution or sleeps.
    // Future timestamps also leave the engine's source-mtime check undisturbed.
    const files = objectFiles(cache);
    for (const file of files) utimesSync(file, marker, marker);
    return new Map(files.map((file) => [relative(cache, file).replaceAll("\\", "/"), statSync(file, { bigint: true }).mtimeNs]));
}

function written(cache, before) {
    return [...before].filter(([file, time]) => !existsSync(join(cache, file)) || statSync(join(cache, file), { bigint: true }).mtimeNs !== time).map(([file]) => file);
}

function expectWrites(cache, before, expected, scenario) {
    const changed = written(cache, before).sort();
    check(JSON.stringify(changed) === JSON.stringify([...expected].sort()), `${scenario}: expected objects written [${expected}], got [${changed}]`);
    console.log(`  ${scenario}: [${changed.join(", ")}]`);
}

function put(path, text, time) {
    writeFileSync(path, text);
    if (time) utimesSync(path, time, time);
}

function removeOwned(root, path) {
    const inside = relative(root, resolve(path));
    check(!isAbsolute(inside) && inside !== ".." && !inside.startsWith(`..${sep}`), `refusing to remove ${path}`);
    rmSync(path, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
}

function embeddedPayload(page, name) {
    const encoded = page.match(new RegExp(`const ${name} = "([A-Za-z0-9+/=]+)";`))?.[1];
    check(encoded, `web stripping fixture has no embedded ${name}`);
    const bytes = Buffer.from(encoded, "base64");
    const gzip = bytes[0] === 0x1f && bytes[1] === 0x8b;
    return { bytes: gzip ? gunzipSync(bytes) : bytes, gzip };
}

function checkReleaseMetadata(program, game, cache, output, target, release) {
    const names = ["PrivateTick_c17b42", "PrivateView_e5a6d9", "PrivateAsset_95fe23", "PrivateModel_2acb40"];
    for (const name of names) {
        check(program.includes(Buffer.from(name)) === !release,
            `${target}: ${name} ${release ? "leaked into release metadata" : "missing from debug metadata"}`);
    }
    for (const path of [join(game, "game.purr"), join(game, "game.purr").replaceAll("\\", "/")]) {
        if (release) check(!program.includes(Buffer.from(path)), `${target}: release leaked its Purr source path`);
    }
    check(program.includes(Buffer.from("PURR_KEEP_AUTHORED_MESSAGE_56c8")), `${target}: authored assertion message was removed`);
    const map = join(cache, "gen", "game.names");
    check(existsSync(map) === release, `${target}: unexpected private name map policy`);
    const stem = output.replace(/\.(html|exe)$/, "");
    if (!release && target === "native") {
        for (const suffix of [".natvis", "_lldb.py", ...(process.platform === "win32" ? [".pdb"] : [])])
            check(existsSync(stem + suffix), `debug fixture didn't produce ${suffix} before the release replaced it`);
    }
    if (!release && target === "web") {
        check(WebAssembly.Module.customSections(new WebAssembly.Module(program), ".debug_info").length > 0,
            "debug/release WebAssembly lost debug information");
    }
    if (release) {
        const mapping = readFileSync(map, "utf8");
        for (const name of names) check(mapping.includes(`\t${name}\n`), `${target}: private map lost ${name}`);
        for (const suffix of [".names", ".pdb", ".natvis", "_lldb.py", ".c", ".h", ".wasm.map"])
            check(!existsSync(stem + suffix), `${target}: development file shipped beside the release: ${suffix}`);
        check(!existsSync(`${output}.dSYM`), `${target}: release retained its previous debug bundle`);
        if (target === "web") {
            const module = new WebAssembly.Module(program);
            for (const section of ["name", ".debug_info", ".debug_line", "sourceMappingURL", "external_debug_info"])
                check(WebAssembly.Module.customSections(module, section).length === 0, `release WebAssembly retained ${section}`);
        } else if (process.platform === "win32") {
            const pe = program.readUInt32LE(0x3c);
            check(program.readUInt32LE(pe + 12) === 0 && program.readUInt32LE(pe + 16) === 0,
                "release PE retained its COFF symbol table");
            const optional = pe + 24;
            const directories = optional + (program.readUInt16LE(optional) === 0x20b ? 112 : 96);
            check(program.readUInt32LE(directories + 6 * 8 + 4) === 0, "release PE retained a debug directory");
        } else if (process.platform === "darwin") {
            check(program.readUInt32LE(0) === 0xfeedfacf, "release is not a 64-bit Mach-O executable");
            const commands = program.readUInt32LE(16);
            let at = 32, found = false;
            for (let i = 0; i < commands; i++) {
                if (program.readUInt32LE(at) === 0xb) { // LC_DYSYMTAB: defined external symbols
                    check(program.readUInt32LE(at + 20) === 0, "release Mach-O retained defined external symbols");
                    found = true;
                }
                at += program.readUInt32LE(at + 4);
            }
            check(found, "release Mach-O has no dynamic symbol-table command");
        }
    }
}

async function strippingTests(purr, installation, root, target, embedded) {
    console.log(`Build modes and distribution stripping: ${target}`);
    const game = join(root, `strip-${target}`);
    mkdirSync(game);
    const engine = join(installation, "src", "engine", "strip_test.c");
    check(!existsSync(engine), "private installation already contains strip_test.c");
    const markers = {
        engineCalled: "PURR_STRIP_ENGINE_CALLED_7e469203",
        engineUnused: "PURR_STRIP_ENGINE_UNUSED_c56a080d",
        userCalled: "PURR_STRIP_USER_CALLED_6d1a39b7",
        userUnused: "PURR_STRIP_USER_UNUSED_a97f0d24",
    };
    const functions = (prefix, called, unused) => `
static const char ${prefix}_called[] = "${called}";
static const char ${prefix}_unused[] = "${unused}";
__attribute__((noinline)) const char *${prefix}Called(void) { return ${prefix}_called; }
__attribute__((noinline)) const char *${prefix}Unused(void) { return ${prefix}_unused; }
`;
    put(engine, functions("EngineProbe", markers.engineCalled, markers.engineUnused));
    put(join(game, "probe.c"), functions("UserProbe", markers.userCalled, markers.userUnused));
    // A separate caller prevents the C optimizer from replacing a known
    // returned address without calling the user function in the first place.
    put(join(game, "caller.c"), `
#include <stdlib.h>
#include <string.h>
#include "purr/pack.h"
const char *EngineProbeCalled(void);
const char *UserProbeCalled(void);
int Native(int value)
{
    const char *engine = EngineProbeCalled();
    const char *user = UserProbeCalled();
    if (strcmp(engine, "${markers.engineCalled}") || strcmp(user, "${markers.userCalled}")) abort();
    if (!purr_pack_find("fromC", PURR_PACK_TEXT)) abort();
    return value + (unsigned char)engine[0] + (unsigned char)user[0];
}
`);
    cpSync(new URL("../../tests/e2e/skinned/models/a.gltf", import.meta.url), join(game, "model.gltf"));
    put(join(game, "game.purr"), "scene Main { }\nsingleton State { int value; SkinnedMesh<PackedCorner> model; }\nextern int Native(int value);\n"
        + 'asset string fromC = "from-c.txt";\n'
        + 'asset string PrivateAsset_95fe23 = "from-c.txt";\n'
        + 'struct PackedCorner { float3 position; float weight = float(PrivateAsset_95fe23.length); }\n'
        + 'asset SkinnedMesh<PackedCorner> PrivateModel_2acb40 = "model.gltf";\n'
        + "system PrivateTick_c17b42(mut State state) { state.value = Native(state.value) + PrivateAsset_95fe23.length; state.model = PrivateModel_2acb40; }\n"
        + 'view PrivateView_e5a6d9(State state) {\nDebug.Assert(state.value >= 0, "PURR_KEEP_AUTHORED_MESSAGE_56c8");\n}\n');
    const packedMarker = "PURR_C_ASSET_WITHOUT_PURR_REFERENCE_2c961b87";
    put(join(game, "from-c.txt"), packedMarker);
    const sharedOutput = join(root, `strip-${target}-shared${target === "web" ? ".html" : process.platform === "win32" ? ".exe" : ""}`);
    try {
        for (const mode of ["debug", "release", "distribution"]) {
            const distribution = mode === "distribution";
            // Check real compiler behavior for each side of the build: engine
            // optimization is independent of game optimization and assertions.
            const assertionMode = Number(distribution);
            const optimized = Number(mode !== "debug");
            put(engine, `#ifndef __OPTIMIZE__\n#error engine_must_be_optimized\n#endif\n`
                + `#if defined(NDEBUG) != ${assertionMode}\n#error engine_assertion_mode_changed\n#endif\n`
                + functions("EngineProbe", markers.engineCalled, markers.engineUnused));
            put(join(game, "probe.c"), `#if defined(__OPTIMIZE__) != ${optimized} || defined(NDEBUG) != ${assertionMode}\n`
                + `#error game_build_mode_changed\n#endif\n`
                + functions("UserProbe", markers.userCalled, markers.userUnused));
            const output = sharedOutput; // Distribution must clean the previous debug build's own sidecars.
            const args = ["build", game, "-o", output, ...(target === "web" ? ["--web"] : []), ...(mode === "debug" ? [] : [`--${mode}`])];
            const result = await run(purr, args, game);
            check(result.code === 0, `stripping fixture build failed:\n${result.said}`);
            const pack = readFileSync(join(game, ".purr", `${target}-${mode}`, "gen", "game.pack"));
            check(pack.includes(Buffer.from(packedMarker)), "C interop lost an asset without a Purr reference");
            let program = readFileSync(output);
            if (target === "web") {
                // Split by default: the program and pack beside the page, named with their hashes
                const page = program.toString("utf8");
                const stem = output.slice(0, -".html".length);
                program = readFileSync(`${stem}.wasm`);
                check(program.subarray(0, 4).equals(Buffer.from([0, 0x61, 0x73, 0x6d])), "the page's program is not WebAssembly");
                // A debug page's pack is the one purrc wrote; a release's and a distribution's ships compressed
                // (purr/pack.h, A pack compressed), and the page names those bytes
                const shipped = readFileSync(`${stem}.pack`);
                if (mode === "debug") check(shipped.equals(pack), "the page's pack differs from generated pack");
                else check(shipped.subarray(0, 8).toString() === "PURRPKLZ", `web ${mode}: the page's pack isn't compressed`);
                for (const [name, bytes] of [["program", program], ["pack", shipped]]) {
                    const hash = createHash("sha256").update(bytes).digest("hex").slice(0, 16);
                    const file = `${basename(stem)}.${name === "program" ? "wasm" : "pack"}`;
                    check(page.includes(`${name}: { url: "${file}?v=${hash}", size: ${bytes.length} }`),
                        `the page doesn't name its ${name} by its hash and size`);
                }
                check(!page.includes("const PURR_PROGRAM = \""), "a split page has its program inside");
                // ...and one self-contained page
                const single = join(root, `strip-single-${mode}.html`);
                const result = await run(purr, ["build", game, "-o", single, "--web", "--single-file", ...(mode === "debug" ? [] : [`--${mode}`])], game);
                check(result.code === 0, `single-file build failed:\n${result.said}`);
                const singlePage = readFileSync(single, "utf8");
                const payload = embeddedPayload(singlePage, "PURR_PROGRAM");
                const expectGzip = distribution && embedded && existsSync(join(installation, "web", "purr.release.js"));
                check(payload.gzip === expectGzip, `web ${mode}: unexpected program compression`);
                check(payload.bytes.equals(program), "the single page's program differs from the split page's");
                check(embeddedPayload(singlePage, "PURR_PACK").bytes.equals(pack), "embedded pack differs from generated pack");
            }
            for (const [name, marker] of Object.entries(markers)) {
                // WebAssembly already collects unused code in debug. Native
                // debug keeps it, proving that release changes the link.
                const expected = name.endsWith("Called") || (mode === "debug" && target === "native");
                check(program.includes(Buffer.from(marker)) === expected,
                    `${target} ${mode}: ${name} ${expected ? "was removed" : "was retained"}`);
            }
            checkReleaseMetadata(program, game, join(game, ".purr", `${target}-${mode}`), output, target, distribution);
            if (mode !== "debug") {
                // Both unused bodies/data really entered the link: their
                // disappearance is link collection, not C-level optimization.
                const cache = join(game, ".purr", `${target}-${mode}`);
                check(readFileSync(join(cache, "engine", "strip_test.c.o")).includes(Buffer.from(markers.engineUnused)),
                    "unused engine sentinel missing before the release link");
                check(readFileSync(join(cache, "c", "probe.c.o")).includes(Buffer.from(markers.userUnused)),
                    "unused user sentinel missing before the release link");
            }
        }
        console.log("  called engine/user code remains; uncalled code/data is absent from releases and distributions");
    } finally {
        removeOwned(root, engine);
    }
}

async function assetModeTests(purr, root, target) {
    const game = join(root, `asset-modes-${target}`);
    mkdirSync(game);
    put(join(game, "unused.txt"), "UNUSED_ASSET_MODE_28f9b4");
    put(join(game, "game.purr"), 'scene Main { }\nasset string unused = "unused.txt";\n');
    for (const mode of ["debug", "release", "distribution"]) {
        const result = await run(purr, ["build", game, ...(target === "web" ? ["--web"] : []),
            ...(mode === "debug" ? [] : [`--${mode}`])], game);
        check(result.code === 0, `asset mode build failed:\n${result.said}`);
        const cache = join(game, ".purr", `${target}-${mode}`, "gen");
        const packFile = join(cache, "game.pack");
        const pack = existsSync(packFile) ? readFileSync(packFile) : Buffer.alloc(0);
        check(pack.includes(Buffer.from("UNUSED_ASSET_MODE_28f9b4")) === (mode === "debug"),
            `${target} ${mode}: wrong unused-asset policy`);
        if (target === "native" && mode !== "distribution") {
            const output = join(game, ".build", `asset-modes-${target}${process.platform === "win32" ? ".exe" : ""}`);
            const result = await run(output, ["--frames", "2"], game, { PURR_HIDDEN: "1" });
            check(result.code === 0, `${mode} bounded run failed:\n${result.said}`);
        }
    }
    console.log(`  ${target}: release and distribution prune unused Purr assets`);
}

async function optimizationTests(purr, installation, root, target) {
    const game = join(root, `optimization-${target}`);
    mkdirSync(game);
    const engine = join(installation, "src", "engine", "optimization_test.c");
    check(!existsSync(engine), "private installation already has optimization_test.c");
    const probe = (name) => `#ifdef __FAST_MATH__\n#error unsafe_math_enabled\n#endif
int ${name}(void) {
#ifdef __OPTIMIZE__
    return 1;
#else
    return 0;
#endif
}
`;
    // The engine probe also checks its flags as it compiles, so a web build,
    // which runs no game below, still sees them reach clang.
    // It's outside the game's folder, so its text is no part of the game's
    // simulation identity. Its first version's time comes back with it, for
    // the return to -O0 to find nothing changed.
    const firstProbe = new Date(Math.floor(Date.now() / 1000) * 1000 - 60000);
    const engineProbe = (mode, level) => `#if defined(__OPTIMIZE__) != ${Number(level !== 0)}`
        + ` || defined(NDEBUG) != ${Number(mode === "distribution")}\n#error engine_flags_changed\n#endif\n`
        + probe("EngineOptimized");
    put(engine, engineProbe("debug", 0), firstProbe);
    put(join(game, "probe.cpp"), 'extern "C" {\n' + probe("CppOptimized") + '}\n');
    put(join(game, "probe.c"), probe("GameOptimized") + `
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
int EngineOptimized(void);
int CppOptimized(void);
int CheckOptimization(void) {
    const char *expected = getenv("PURR_OPT_EXPECT");
    const int optimized = expected && strcmp(expected, "1") == 0;
    const char *assertions = getenv("PURR_ASSERT_EXPECT");
#ifdef NDEBUG
    const int disabled = 1;
#else
    const int disabled = 0;
#endif
    volatile float a = 0x1.000002p0f, b = 0x1.fffffcp-1f, c = -1.0f;
    const float separate = a * b + c;
    uint32_t bits;
    memcpy(&bits, &separate, sizeof bits);
    volatile float tiny = 0x1p-140f;
    return EngineOptimized() == optimized && GameOptimized() == optimized && CppOptimized() == optimized
        && disabled == (assertions && strcmp(assertions, "1") == 0)
        && bits == 0 && tiny * 2.0f == 0x1p-139f;
}
`);
    put(join(game, "game.purr"), 'scene Main { }\nextern int CheckOptimization();\n'
        + 'system Tick() { Debug.Assert(CheckOptimization() == 1, "optimization or deterministic math changed"); }\n');
    // Not the game's folder's name: on Linux and macOS a program has no extension.
    const output = join(root, `optimization-${target}-out${target === "web" ? ".html" : process.platform === "win32" ? ".exe" : ""}`);
    const build = async (mode, level) => {
        put(engine, engineProbe(mode, level), mode === "debug" && level === 0 ? firstProbe : undefined);
        const result = await run(purr, ["build", game, "-o", output, ...(target === "web" ? ["--web"] : []),
            ...(mode === "debug" ? [] : [`--${mode}`]), `-O${level}`], game);
        check(result.code === 0, `${target} ${mode} -O${level} failed:\n${result.said}`);
    };
    try {
        let saved;
        const identities = new Set();
        for (const [mode, level] of [["debug", 0], ["debug", 1], ["debug", 2], ["debug", 3],
            ["release", 0], ["release", 3], ["distribution", 0], ["distribution", 3]]) {
            await build(mode, level);
            const cache = join(game, ".purr", `${target}-${mode}-O${level}`);
            check(existsSync(join(cache, "game.o")), "explicit optimization cache missing");
            check(existsSync(join(cache, "gen", "game.names")) === (mode === "distribution"),
                "optimization override changed the metadata policy");
            if (target === "native") {
                const stem = output.replace(/\.exe$/, "");
                check(existsSync(`${stem}.natvis`) === (mode !== "distribution"),
                    "optimization override changed debugger sidecars");
            }
            identities.add(readFileSync(`${output}.simulation`, "utf8"));
            if (mode === "debug" && level === 0) saved = mark(cache);
            if (target === "native") {
                const result = await run(output, ["--frames", "2"], game,
                    { PURR_HIDDEN: "1", PURR_OPT_EXPECT: level === 0 ? "0" : "1",
                        PURR_ASSERT_EXPECT: mode === "distribution" ? "1" : "0" });
                check(result.code === 0, `${mode} -O${level} failed optimization/FP probe:\n${result.said}`);
            }
        }
        // C is expected to compute the same in every build: the same C at every level and in every mode is one simulation
        check(identities.size === 1, `the same custom C at every optimization level, in every mode, has one simulation identity: ${[...identities].join(", ")}`);
        await build("debug", 0);
        expectWrites(join(game, ".purr", `${target}-debug-O0`), saved, [],
            "returning to -O0 reuses its engine/game objects");
        console.log(`  ${target}: all levels build; mode policies stay independent`);
    } finally {
        removeOwned(root, engine);
    }
}

async function webRunTest(purr, root, release = false, optimization = null) {
    console.log(`Cache correctness: ${release ? "release" : "debug"} web hot reload`);
    const game = join(root, `web-reload-${release ? "release" : "debug"}`);
    mkdirSync(game);
    const source = join(game, "game.purr");
    const c = join(game, "native.c");
    const purrText = "scene Main { }\nasset string message = \"message.txt\";\nsingleton State { int value; }\nextern int Native(int value);\nsystem Update(mut State state) { state.value = Native(state.value) + 1; }\n";
    put(source, purrText);
    put(join(game, "message.txt"), "before");
    put(c, "int Native(int value) { return value + 1; }\n");
    const watching = begin(purr, ["run", game, "--web", "--no-open", "--seed", "7", ...(release ? ["--release"] : []), ...(optimization ? [optimization] : [])],
        { what: "purr run --web", cwd: game, env, seconds: 3600 });
    let url = null, lastRequest = "";
    const waitFor = (test, description) => until(description, test, { seconds: 120, wrong: () => watching.over && (watching.over.why ?? "purr ended") });
    async function request(path) {
        const address = `${url}${path}`;
        const started = Date.now();
        let phase = "response headers";
        try {
            const response = await fetch(address, { signal: AbortSignal.timeout(5000) });
            phase = `response body (HTTP ${response.status})`;
            const text = response.ok ? await response.text() : "";
            lastRequest = `GET ${address}: HTTP ${response.status}, completed in ${Date.now() - started} ms`;
            return { response, text };
        } catch (error) {
            lastRequest = `GET ${address}: ${phase}, ${Date.now() - started} ms: ${error.name}: ${error.message}`;
            // The CLI cannot serve build/pack probes during a compile.
            if (path === "build") return null;
            throw error;
        }
    }
    async function buildNumber() {
        const result = await request("build");
        return result?.response.ok ? Number(result.text.split(" ")[0]) : 0;
    }
    async function packNumber() {
        const result = await request("build");
        return result?.response.ok ? Number(result.text.split(" ")[2]) : 0;
    }
    try {
        await waitFor(() => (url = watching.out.match(served)?.[1]), "web run startup");
        const first = await request("");
        check(first.response.ok, "web run serves its page");
        const page = first.text;
        check(page.includes('Purr.arguments = [ "--seed","7"]'), "web run passes the game's arguments");
        check(page.includes("Purr.reload = true;"), "web run enables page polling by default");
        await waitFor(async () => await buildNumber() === 1, "initial web build");
        // A dev build's checkpoints, which purr keeps in the game's folder for the page: saved by the page's own POST,
        // listed and read back; another site's POST, and a name that's a path, aren't taken
        const checkpoint = (method, name, body, page = true) => fetch(`${url}checkpoint?name=${name}`,
            { method, body, headers: page ? { "X-Purr": "1" } : {}, signal: AbortSignal.timeout(5000) });
        const kept = join(game, "checkpoints", "boss.checkpoint");
        check((await checkpoint("POST", "boss", Uint8Array.of(1, 2, 3))).ok, "web run keeps the page's checkpoint");
        check(existsSync(kept) && readFileSync(kept).equals(Buffer.from([1, 2, 3])), "the checkpoint is in the game's checkpoints folder");
        const refused = await checkpoint("POST", "other", Uint8Array.of(1), false).then(r => !r.ok, () => true); // Closed on
        check(refused && !existsSync(join(game, "checkpoints", "other.checkpoint")), "a POST without the page's header isn't taken");
        check(!(await checkpoint("POST", "..%2Fescape", Uint8Array.of(1))).ok && !existsSync(join(game, "escape.checkpoint")),
              "a checkpoint's name can't be a path");
        const back = await checkpoint("GET", "boss");
        check(back.ok && Buffer.from(await back.arrayBuffer()).equals(Buffer.from([1, 2, 3])), "the page reads the checkpoint back");
        check(!(await checkpoint("GET", "nowhere")).ok, "one that isn't there isn't served");
        const listed = await fetch(`${url}checkpoints`, { headers: { "X-Purr": "1" }, signal: AbortSignal.timeout(5000) });
        check(listed.ok && await listed.text() === "boss\n", "the page lists the game's checkpoints");
        // ...and recordings, beside them, listed apart
        const recording = (method, name, body) => fetch(`${url}checkpoint?name=${name}&kind=recording`,
            { method, body, headers: { "X-Purr": "1" }, signal: AbortSignal.timeout(5000) });
        check((await recording("POST", "run", Uint8Array.of(4, 5))).ok
              && readFileSync(join(game, "checkpoints", "run.recording")).equals(Buffer.from([4, 5])), "a recording is kept beside them");
        const recordings = await fetch(`${url}checkpoints?kind=recording`, { headers: { "X-Purr": "1" }, signal: AbortSignal.timeout(5000) });
        check(recordings.ok && await recordings.text() === "run\n", "recordings are listed apart from checkpoints");
        check(!(await fetch(`${url}checkpoint?name=run&kind=other`, { headers: { "X-Purr": "1" }, signal: AbortSignal.timeout(5000) })).ok,
              "no other kind is served");
        rmSync(join(game, "checkpoints"), { recursive: true, force: true });
        const cache = join(game, ".purr", `web-${release ? "release" : "debug"}${optimization ?? ""}`);
        let before = mark(cache);
        const generated = [...before.keys()].find((file) => /^run\/watch-\d+\/game\.o$/.test(file));
        check(generated, "web run's generated object not found");
        // The simulation's identity is its own object (game_identity.o): the code is part of it, the C too
        const identityObject = generated.replace(/game\.o$/, "game_identity.o");
        put(c, "int Native(int value) { return value + 2; }\n");
        await waitFor(async () => await buildNumber() === 2, "C-only hot reload");
        expectWrites(cache, before, ["c/native.c.o", identityObject], "web C-only reload refreshes simulation identity and keeps launcher");
        before = mark(cache);
        put(source, purrText.replace("+ 1;", "+ 2;"));
        await waitFor(async () => await buildNumber() === 3, "Purr hot reload");
        expectWrites(cache, before, [generated, identityObject], "web Purr body reload keeps launcher");

        // Custom C can read every asset, so its asset edits refresh compatibility.
        before = mark(cache);
        const packed = await packNumber();
        put(join(game, "message.txt"), "after");
        await waitFor(async () => await packNumber() > packed, "ordinary asset repack");
        await waitFor(async () => await buildNumber() === 4, "conservative custom-C asset reload");
        expectWrites(cache, before, [identityObject], "custom-C asset edit refreshes identity and keeps launcher");

        // Models affect deterministic gameplay: a file or its external buffer
        // must publish a build with a new identity, rather than swapping only
        // its pack beneath the old build.
        const floats = Buffer.alloc(36);
        floats.writeFloatLE(1, 12);
        floats.writeFloatLE(1, 28);
        const model = { asset: { version: "2.0" }, scene: 0, scenes: [{ nodes: [0] }], nodes: [{ mesh: 0 }],
            buffers: [{ uri: "actor.bin", byteLength: floats.length }],
            bufferViews: [{ buffer: 0, byteLength: floats.length }],
            accessors: [{ bufferView: 0, componentType: 5126, count: 3, type: "VEC3" }],
            meshes: [{ primitives: [{ attributes: { POSITION: 0 } }] }] };
        // Keep the buffer edits inside one fixed second, regardless of how
        // long compilation takes: a same-size edit must not reuse stale data.
        const buffer = join(game, "actor.bin");
        put(buffer, floats, 1600000000.1);
        put(join(game, "actor.gltf"), JSON.stringify(model));
        put(source, purrText.replace("+ 1;", "+ 2;") + 'asset SkinnedMesh<Vertex3> actor = "actor.gltf";\n');
        await waitFor(async () => await buildNumber() === 5, "adding a gameplay model");
        const generatedFolder = join(cache, dirname(generated), "gen");
        const header = join(generatedFolder, "game.h");
        let identity = readFileSync(header, "utf8");
        model.nodes[0].translation = [2, 0, 0];
        put(join(game, "actor.gltf"), JSON.stringify(model));
        await waitFor(async () => await buildNumber() === 6, "gameplay model file reload");
        check(readFileSync(header, "utf8") !== identity, "model file changes the generated game identity");
        identity = readFileSync(header, "utf8");
        const bufferBefore = statSync(buffer, { bigint: true });
        floats.writeFloatLE(2, 12);
        put(buffer, floats, 1600000000.2);
        const bufferAfter = statSync(buffer, { bigint: true });
        check(bufferAfter.size === bufferBefore.size && bufferAfter.mtimeNs !== bufferBefore.mtimeNs
            && bufferAfter.mtimeNs / 1000000000n === bufferBefore.mtimeNs / 1000000000n,
            "model buffer edits have equal sizes and distinct timestamps within one second");
        await waitFor(async () => await buildNumber() === 7, "gameplay model buffer reload");
        check(readFileSync(header, "utf8") !== identity, "external model buffer changes the generated game identity");

        const failedPack = await packNumber();
        const failuresBefore = watching.out.split("the page keeps running its last build").length;
        put(join(game, "actor.gltf"), "{");
        await waitFor(() => watching.out.split("the page keeps running its last build").length > failuresBefore,
            "invalid gameplay model keeps its last build");
        check(await buildNumber() === 7 && await packNumber() === failedPack, "invalid model publishes no build or pack");
        // Corrected and changed: the newest build's own model again is no build to publish
        model.nodes[0].translation = [3, 0, 0];
        put(join(game, "actor.gltf"), JSON.stringify(model));
        await waitFor(async () => await buildNumber() === 8, "corrected gameplay model is still watched");

        // Removing the last model still leaves conservative C asset dependencies.
        put(source, purrText.replace("+ 1;", "+ 2;"));
        await waitFor(async () => await buildNumber() === 9, "removing the gameplay model");
        const noModelsPacked = await packNumber();
        put(join(game, "message.txt"), "without models");
        await waitFor(async () => await packNumber() > noModelsPacked, "ordinary asset repack after removing models");
        await waitFor(async () => await buildNumber() === 10, "custom-C assets still refresh identity without models");

        // Remove C, then visual-only assets return to pack-only reload.
        removeOwned(root, c);
        put(source, 'scene Main {}\nasset string message = "message.txt";\nview Show() { Debug.Log(message); }\n');
        await waitFor(async () => await buildNumber() === 11, "removing custom C");
        const visualPack = await packNumber();
        before = mark(cache);
        put(join(game, "message.txt"), "view only");
        await waitFor(async () => await packNumber() > visualPack, "visual-only asset repack");
        check(await buildNumber() === 11, "visual assets do not rebuild simulation");
        expectWrites(cache, before, [], "visual-only repack keeps every object");
    } catch (error) {
        throw new Error(`${release ? "release" : "debug"} web hot reload: ${error.message}\n${lastRequest}\n${watching.out}`,
            { cause: error });
    } finally {
        await watching.stop();
    }
}

// A watching run in the folder another left, and one beside a run that's still going.
async function webRerunTest(purr, root) {
    console.log("Cache correctness: web runs one after another");
    const game = join(root, "web-rerun");
    mkdirSync(game);
    put(join(game, "game.purr"), "scene Main { }\nsingleton State { int value; }\nsystem Update(mut State state) { state.value += 1; }\n");
    const cache = join(game, ".purr", "web-debug");
    async function start() {
        const watching = begin(purr, ["run", game, "--web", "--no-open"], { what: "purr run --web", cwd: game, env, seconds: 3600 });
        await until("web rerun: the first build", async () => {
            const url = watching.out.match(served)?.[1];
            const built = url && await fetch(`${url}build`, { signal: AbortSignal.timeout(5000) }).catch(() => null);
            return built?.ok && Number((await built.text()).split(" ")[0]) === 1;
        }, { seconds: 120, sees: () => watching.out, wrong: () => watching.over && `${watching.over.why ?? "purr ended"}:\n${watching.out}` });
        return () => watching.stop();
    }
    const first = join(cache, "run", "watch-1");
    const stop = await start();
    await stop();
    check(existsSync(join(first, "game.o")) && !existsSync(join(first, "game-2.wasm")), "a web run keeps its objects in watch-1");
    const before = mark(cache);
    const program = join(first, "game-1.wasm");
    const stopAgain = await start();
    expectWrites(cache, before, [], "a second run in the same folder compiles nothing");
    const linked = statSync(program, { bigint: true }).mtimeNs;
    const stopBeside = await start();
    check(existsSync(join(cache, "run", "watch-2", "game-1.wasm")), "a run beside a running one builds in a folder of its own");
    await stopBeside();
    await stopAgain();
    const stopLast = await start();
    check(statSync(program, { bigint: true }).mtimeNs === linked, "an unchanged run reuses its first build's link");
    await stopLast();
}

async function nativeRunTest(purr, root) {
    console.log("Native run of a counted number of frames");
    // In a folder whose name a Windows PC's own code page may not have: the game finds its assets there, its C writes a
    // file there, and the program that works out Greeting runs there
    const game = join(root, "Été 雪", "native-run");
    mkdirSync(game, { recursive: true });
    // The game's C says that its code ran, in a file: a run has no window to show it
    put(join(game, "game.purr"), 'scene Main { }\nasset string message = "message.txt";\nextern void Verify(bool ok);\n'
        + 'string Greet() { mut string s = "he"; s += "llo"; return s; }\nconst string Greeting = Greet();\n'
        + 'system Check() { Verify(message == Greeting); }\n');
    put(join(game, "message.txt"), "hello");
    const ran = join(root, "Été 雪", "native-run.ran");
    put(join(game, "verify.c"), "#include <stdbool.h>\n#include <stdio.h>\n#include <stdlib.h>\n"
        + "void Verify(bool ok)\n{\n    if (!ok) abort();\n    const char *path = getenv(\"PURR_TEST_RAN\");\n"
        + "    FILE *f = path ? fopen(path, \"w\") : NULL;\n    if (f) { fputs(\"ran\", f); fclose(f); }\n}\n");
    const result = await run(purr, ["run", game, "--frames", "3", "--size", "32", "32"], root, { PURR_TEST_RAN: ran });
    check(result.code === 0, `native run failed:\n${result.said}`);
    check(!result.said.includes("save to reload"), "a native run of counted frames doesn't start the watcher");
    check(existsSync(ran) && readFileSync(ran, "utf8") === "ran", "the native run ran the game's systems");
    const cache = join(game, ".purr", "native-debug");
    check(!existsSync(join(game, ".build")), "native run's executable is private to its run");
    check(readFileSync(join(cache, "gen", "main.c"), "utf8").includes("purr_run(&(purr_run_desc)"), "a native run of counted frames uses the standalone host");
    // Its folder stays for the next such run, which links and copies only what changed
    const once = join(cache, "run", "once-1");
    const program = join(once, `native-run${process.platform === "win32" ? ".exe" : ""}`);
    check(existsSync(program) && existsSync(join(once, "native-run.pack")), "the native run keeps its executable and pack in once-1");
    const linked = statSync(program, { bigint: true }).mtimeNs;
    const again = await run(purr, ["run", game, "--frames", "3", "--size", "32", "32"], root, { PURR_TEST_RAN: ran });
    check(again.code === 0, `the second native run failed:\n${again.said}`);
    check(again.said.includes("Purr code and assets are up to date"), `an unchanged native run compiles no Purr code:\n${again.said}`);
    check(statSync(program, { bigint: true }).mtimeNs === linked, "an unchanged native run reuses its first run's link");
    // A run that nothing ends, where somebody watches (PURR_HIDDEN=0; where nobody does, purr refuses it before it
    // builds: hidden_test.cmake): purr builds the game and starts it, and the game refuses, as it has no window to
    // close: the run ends at once with the game's exit code, 2, and what to give it instead.
    const endless = await run(purr, ["run", game, "--size", "32", "32"], root, { PURR_HIDDEN: "0" }, 600);
    check(endless.code === 2 && endless.said.includes("purr: nothing ends this run; add --frames <n>, or a `quit` line in its script"),
        `a native run that nothing ends should end with the game's refusal and exit code 2, not ${endless.code}:\n${endless.said}`);
    check(!existsSync(join(game, ".build")), "a run that nothing ends leaves no build beside the game");
}

async function targetTests(purr, installation, root, target, embedded) {
    console.log(`Cache correctness: ${target}`);
    const game = join(root, `game-${target}`);
    mkdirSync(game);
    const source = join(game, "game.purr");
    const c = join(game, "native.c");
    const originalPurr = "scene Main { }\nsingleton State { int value; }\nextern int Native(int value);\nsystem Update(mut State state) { state.value = Native(state.value) + 1; }\n";
    const originalC = "int Native(int value) { return value + 1; }\n";
    put(source, originalPurr);
    put(c, originalC);
    const args = ["build", game, ...(target === "web" ? ["--web"] : [])];
    const cache = join(game, ".purr", `${target}-debug`);
    async function build(extra = [], failure = null, env = {}) {
        const result = await run(purr, [...args, ...extra], game, env);
        if (failure) check(result.code !== 0 && result.said.includes(failure), `expected compile failure '${failure}':\n${result.said}`);
        else check(result.code === 0, `purr build failed:\n${result.said}`);
    }

    await build();
    let before = mark(cache);
    check(before.has("game.o") && before.has("main.o") && before.has("c/native.c.o"), "initial build did not create expected objects");
    // A debug build's generated plumbing is its own object, compiled as the engine is, which an edit of the game's
    // code alone (below) leaves as it is
    check(before.has("game_plumbing.o"), "debug build did not compile the generated plumbing apart");
    await build();
    expectWrites(cache, before, [], "unchanged build reuses every object");

    // An editor's tests have the plumbing compiled without optimization, and nothing else another way
    await build([], null, { PURR_TEST_QUICK_BUILD: "1" });
    expectWrites(cache, before, ["game_plumbing.o"], "PURR_TEST_QUICK_BUILD compiles the plumbing alone again");
    before = mark(cache);
    await build();
    expectWrites(cache, before, ["game_plumbing.o"], "a build without it has the plumbing optimized again");

    // An old engine policy must invalidate only engine objects, even if the
    // compiler timestamp and every source/header timestamp are unchanged.
    const engineStamp = join(cache, "engine", "stamp");
    const engineFlags = readFileSync(engineStamp, "utf8");
    check(engineFlags.includes("-O3 -g"), "development engine stamp lacks optimized debug flags");
    put(engineStamp, engineFlags.replace("-O3 -g", "-O0 -g"));
    before = mark(cache);
    await build();
    expectWrites(cache, before, [...before.keys()].filter(file => file.startsWith("engine/")),
        "old unoptimized engine flags rebuild only engine objects");

    before = mark(cache);
    put(source, originalPurr.replace("+ 1;", "+ 2;"));
    await build();
    // The simulation's identity is its own object (game_identity.o): the code is part of it, the C too
    expectWrites(cache, before, ["game.o", "game_identity.o"], "Purr body edit keeps launcher and C objects");

    before = mark(cache);
    put(c, originalC.replace("+ 1;", "+ 2;"));
    await build();
    expectWrites(cache, before, ["c/native.c.o", "game_identity.o"], "C body edit refreshes simulation identity and keeps launcher");

    // A file the C includes that isn't a .h (Box2D's and Box3D's packages keep parts in .inc files): its edit
    // compiles the C again, whatever its extension
    const included = join(game, "step.inc");
    put(included, "#define STEP 2\n");
    put(c, `#include "step.inc"\n${originalC.replace("+ 1;", "+ STEP;")}`);
    await build();
    before = mark(cache);
    put(included, "#define STEP 3\n");
    await build();
    expectWrites(cache, before, ["c/native.c.o", "game_identity.o"], "an included .inc edit compiles the C that includes it");
    rmSync(included);
    put(c, originalC.replace("+ 1;", "+ 2;"));
    await build();

    before = mark(cache);
    put(source, originalPurr.replace("int value;", "int value; int extra;").replace("+ 1;", "+ 2;"));
    await build();
    expectWrites(cache, before, ["game.o", "game_identity.o", "game_plumbing.o", "main.o"], "layout change rebuilds game, plumbing and launcher");

    before = mark(cache);
    removeOwned(root, join(cache, "game.o"));
    await build();
    expectWrites(cache, before, ["game.o"], "deleted generated object is rebuilt");

    before = mark(cache);
    await build(["--release"]);
    check(existsSync(join(game, ".purr", `${target}-release`, "game.o")), "release build did not have a separate object cache");
    await build();
    expectWrites(cache, before, [], "debug/release switching keeps debug objects");

    const math = join(installation, "include", "purr", "math.h");
    const mathText = readFileSync(math, "utf8");
    before = mark(cache);
    put(math, mathText + "\n/* cache test: changed installed header */\n", changedTime);
    await build();
    expectWrites(cache, before, [...before.keys()], "installed engine header invalidates every object");

    // A private-header-only update must reach the compiler even while its
    // sources, public headers and compiler executable are unchanged.
    const privateHeader = join(installation, "src", "engine", "asset_store.h");
    const privateHeaderText = readFileSync(privateHeader, "utf8");
    before = mark(cache);
    put(privateHeader, privateHeaderText + "\n#error cache_private_header_failure\n", changedTime);
    await build([], "cache_private_header_failure");
    put(privateHeader, privateHeaderText, headerTime);
    await build();
    expectWrites(cache, before, [...before.keys()].filter(file => file.startsWith("engine/")),
        "private engine header update and revert rebuild only engine objects");
    before = mark(cache);
    await build();
    expectWrites(cache, before, [], "unchanged private engine headers reuse every object");

    if (embedded) {
        before = mark(cache);
        // Only the private copied compiler changes, preserving the real installation.
        const compilerTime = new Date(target === "native" ? "2022-01-01T00:00:00Z" : "2023-01-01T00:00:00Z");
        utimesSync(purr, compilerTime, compilerTime);
        await build();
        expectWrites(cache, before, [...before.keys()], "compiler executable change invalidates every object");
    }

    const originalIncludePath = env.CPATH;
    const includeA = join(game, ".include-a");
    const includeB = join(game, ".include-b");
    mkdirSync(includeA);
    mkdirSync(includeB);
    try {
        env.CPATH = includeA;
        before = mark(cache);
        await build();
        expectWrites(cache, before, [...before.keys()], "CPATH change invalidates every object");
        env.CPATH = includeB;
        before = mark(cache);
        await build();
        expectWrites(cache, before, [...before.keys()], "second CPATH change invalidates every object");
        before = mark(cache);
        await build();
        expectWrites(cache, before, [], "unchanged CPATH reuses every object");
    } finally {
        if (originalIncludePath === undefined) delete env.CPATH;
        else env.CPATH = originalIncludePath;
    }

    // Revert a failed generated-launcher compile to its exact old stamp. A
    // compiler can leave a partial output; simulate that artifact explicitly.
    const launcherHeader = join(installation, "include", "purr", "run.h");
    const launcherText = readFileSync(launcherHeader, "utf8");
    put(launcherHeader, launcherText, headerTime);
    await build();
    put(launcherHeader, launcherText + "\n#error cache_launcher_failure\n", changedTime);
    await build([], "cache_launcher_failure");
    put(join(cache, "main.o"), "a partial object from a failed compile", marker);
    put(launcherHeader, launcherText, headerTime);
    before = mark(cache);
    await build();
    check(written(cache, before).includes("main.o"), "reverted launcher reused the failed compile's partial object");
    console.log("  failed launcher compile, partial object and exact revert: rebuilt successfully");

    // An engine rebuild can also fail after overwriting objects. Reverting
    // the header and source must not make its old aggregate stamp valid again.
    const mathSource = join(installation, "src", "engine", "math.c");
    const mathSourceText = readFileSync(mathSource, "utf8");
    put(math, mathText, headerTime);
    put(mathSource, mathSourceText, headerTime);
    await build();
    const engineObject = objectFiles(cache).find((file) => basename(file) === "math.c.o");
    check(engineObject, "engine math object not found");
    put(math, mathText + "\n/* cache test: attempted engine rebuild */\n", changedTime);
    put(mathSource, mathSourceText + "\n#error cache_engine_failure\n", changedTime);
    await build([], "cache_engine_failure");
    put(engineObject, "a partial engine object from a failed compile", marker);
    put(math, mathText, headerTime);
    put(mathSource, mathSourceText, headerTime);
    before = mark(cache);
    await build();
    check(written(cache, before).includes(relative(cache, engineObject).replaceAll("\\", "/")), "reverted engine rebuild reused a partial object");
    console.log("  failed engine compile, partial object and exact revert: rebuilt successfully");

    // A source-only recompile does not change the aggregate header/flag stamp.
    // Advance its mtime explicitly so this exercises the engine's source check.
    put(mathSource, mathSourceText + "\n#error cache_source_only_failure\n", new Date("2060-01-01T00:00:00Z"));
    await build([], "cache_source_only_failure");
    put(engineObject, "a partial engine object from a source-only compile", marker);
    put(mathSource, mathSourceText, headerTime);
    before = mark(cache);
    await build();
    check(written(cache, before).includes(relative(cache, engineObject).replaceAll("\\", "/")), "reverted source-only compile reused a partial object");
    console.log("  failed source-only engine compile and exact revert: rebuilt successfully");

    if (target === "native") await pchTests(cache, source, originalPurr, build);
}

// A debug build's game.h.pch, which clang takes only while game.h has the size and time it had when the PCH was made
// (prepare_pch): game.h A, then B whose build was stopped before its PCH was made again, then A again. And a PCH clang
// refuses all the same is dropped, not a build that fails until it's deleted by hand (run_compiles).
async function pchTests(cache, source, originalPurr, build) {
    const pch = join(cache, "game.h.pch");
    const pchStamp = `${pch}.stamp`;
    const header = join(cache, "gen", "game.h");
    const body = (n) => originalPurr.replace("+ 1;", `+ ${n};`); // game.h as A's
    put(source, body(3));
    await build();
    check(existsSync(pch) && existsSync(header), "a debug build left no game.h.pch beside its gen/game.h");
    // A's PCH made from a game.h of an older time than any it's written at below
    utimesSync(header, headerTime, headerTime);
    rmSync(pchStamp, { force: true });
    put(source, body(4));
    await build();
    check(existsSync(pchStamp), "a body edit didn't make game.h.pch again after its stamp was gone");
    const pchA = readFileSync(pch);
    const stampA = readFileSync(pchStamp, "utf8");
    put(source, body(4).replace("int value;", "int value; int other;"));
    await build();
    // B's build stopped before its PCH was made: A's PCH and stamp are still there
    writeFileSync(pch, pchA);
    writeFileSync(pchStamp, stampA);
    put(source, body(5));
    await build();
    check(readFileSync(pchStamp, "utf8") !== stampA, "game.h written again with A's text kept A's PCH, which clang refuses");
    console.log("  game.h A, B stopped before its PCH, A again: PCH made again, build passed");

    put(pch, "not a PCH");
    put(source, body(6));
    await build();
    check(!existsSync(pchStamp), "a PCH clang refused kept its stamp");
    put(source, body(7));
    await build();
    check(existsSync(pchStamp), "the build after a refused PCH didn't make it again");
    console.log("  a PCH clang refuses: compiled without it, made again by the next build");
}

// What a build leaves in its cache: every object, generated file and stamp,
// by its contents. A Windows object says when it was made in its header's
// second field, which is no part of what it is. game.h.pch and its stamp, which holds when game.h was written
// (prepare_pch), are no part of what a build leaves either.
function contents(cache) {
    const found = new Map();
    function visit(folder) {
        for (const entry of readdirSync(folder, { withFileTypes: true })) {
            const path = join(folder, entry.name);
            if (entry.isDirectory()) visit(path);
            else if (entry.name === "game.h.pch.stamp") continue;
            else if (/\.(o|c|h|stamp)$/.test(entry.name) || entry.name === "stamp") {
                const bytes = readFileSync(path);
                if (entry.name.endsWith(".o") && bytes.length > 8 && bytes.readUInt16LE(0) === 0x8664) bytes.fill(0, 4, 8);
                found.set(relative(cache, path).replaceAll("\\", "/"), bytes.toString("base64"));
            }
        }
    }
    visit(cache);
    return found;
}

// purr compiles a build's files several at a time: what's left, and what a
// build that fails says, have to be what one file at a time leaves and says.
async function atOnceTests(purr, root, target) {
    console.log(`Several compiles at once: ${target}`);
    const game = join(root, `at-once-${target}`);
    mkdirSync(game);
    const count = 24;
    const name = (i) => `part${String(i).padStart(2, "0")}`;
    put(join(game, "game.purr"), "scene Main { }\nsingleton State { int value; }\n"
        + Array.from({ length: count }, (_, i) => `extern int Part${i}(int value);\n`).join("")
        + "system Update(mut State state)\n{\n"
        + Array.from({ length: count }, (_, i) => `    state.value = Part${i}(state.value);\n`).join("") + "}\n");
    const text = (i) => `int Part${i}(int value) { return value + ${i}; }\n`;
    // Each at one time, so that what an object says of its source is the same in every build
    for (let i = 0; i < count; i++) put(join(game, `${name(i)}.c`), text(i), headerTime);
    const args = ["build", game, ...(target === "web" ? ["--web"] : [])];
    const cache = join(game, ".purr", `${target}-debug`);
    const clean = () => { removeOwned(root, join(game, ".purr")); removeOwned(root, join(game, ".build")); };
    async function build(jobs) {
        return await run(purr, args, game, jobs ? { PURR_JOBS: String(jobs) } : {});
    }

    const built = [];
    for (const jobs of [1, 0, 3]) {
        const result = await build(jobs);
        check(result.code === 0, `purr build failed with ${jobs || "a processor's worth of"} compiles at once:\n${result.said}`);
        const total = Number(result.said.match(/purr: compiling (\d+) C\/C\+\+ files/)?.[1]);
        check(total > 0 && result.said.includes(`purr: compiled [${total}/${total}]`),
            `cold build did not report all completed files:\n${result.said}`);
        built.push({ jobs, files: contents(cache) });
        clean();
    }
    for (const other of built.slice(1)) {
        const differ = [...built[0].files].filter(([path, bytes]) => other.files.get(path) !== bytes).map(([path]) => path);
        const more = [...other.files.keys()].filter((path) => !built[0].files.has(path));
        check(!differ.length && !more.length, `${other.jobs || "many"} compiles at once left other files than one at a time: ${[...differ, ...more]}`);
    }
    console.log(`  one, three and a processor's worth at once leave the same ${built[0].files.size} files`);

    // Two files that don't compile: one at a time, only the first of them in
    // purr's order is reached. Whatever runs at once says that one's errors,
    // whole, and nothing of the other's, every time.
    put(join(game, `${name(5)}.c`), `#error broken_five\n${text(5)}`, changedTime);
    put(join(game, `${name(17)}.c`), `#error broken_seventeen\n${text(17)}`, changedTime);
    const alone = await build(1);
    check(alone.code !== 0, "a file that doesn't compile fails the build");
    const five = alone.said.includes("broken_five"), seventeen = alone.said.includes("broken_seventeen");
    check(five !== seventeen, `one file at a time says one file's errors:\n${alone.said}`);
    clean();
    // Completion order and the worker count are progress, not compiler diagnostics.
    const diagnostics = (text) => text.replace(/^purr: (?:compiling \d+ C\/C\+\+ files \(\d+ jobs\)|compiled \[\d+\/\d+\] [^\r\n]*)\r?\n/gm, "");
    for (let round = 0; round < 4; round++) {
        const result = await build(round === 3 ? 2 : 0);
        check(result.code !== 0, "a file that doesn't compile fails the build, whatever runs at once");
        check(diagnostics(result.said) === diagnostics(alone.said), `several compiles at once said something else than one at a time:\n${result.said}\n--- one at a time:\n${alone.said}`);
        if (round < 3) clean();
    }
    console.log(`  two files that don't compile: the errors of ${five ? name(5) : name(17)}.c alone, as one at a time says them`);

    // What compiled before the failure is kept: the engine and the generated
    // C come before a game's own C, so once the files are right again only C
    // of the game's is compiled.
    let before = mark(cache);
    const keptLauncher = contents(cache).get("main.o");
    const keptPlumbing = contents(cache).get("game_plumbing.o");
    check([...before.keys()].some((file) => file.startsWith("engine/")) && before.has("game.o") && before.has("main.o"),
        "a build that failed in the game's C still compiled the engine and the generated C");
    put(join(game, `${name(5)}.c`), text(5), headerTime);
    put(join(game, `${name(17)}.c`), text(17), headerTime);
    const fixed = await build(0);
    check(fixed.code === 0, `the build after the fix failed:\n${fixed.said}`);
    const again = written(cache, before);
    // (The identity is its own object, game_identity.o: the game's C is part of it)
    check(!again.some((file) => !file.startsWith("c/") && file !== "game.o" && file !== "game_identity.o"),
        `the build after the fix compiled more than the game's C and identity: ${again}`);
    const repaired = contents(cache);
    // The launcher and a debug build's plumbing intentionally survive
    // identity-only header edits. DWARF can retain the checksum of game.h from
    // the failed build, so their debug bytes need not match a clean compile
    // against the restored header. Require exact reuse of those objects, and
    // clean-build parity everywhere else: but for the stamps of the two files,
    // which hold when a file last changed on the disk, whatever time it was
    // given since (sys_file_stamp).
    check(repaired.get("main.o") === keptLauncher, "the build after the fix changed the reused launcher");
    check(repaired.get("game_plumbing.o") === keptPlumbing, "the build after the fix changed the reused plumbing");
    const reused = new Set(["main.o", "game_plumbing.o"]);
    const putBack = [5, 17].map((i) => `c/${name(i)}.c.o.stamp`);
    check(putBack.every((path) => repaired.has(path)), `the build after the fix left no stamp of a file put back: ${putBack}`);
    const differ = [...built[0].files].filter(([path, bytes]) => !reused.has(path) && !putBack.includes(path) && repaired.get(path) !== bytes).map(([path]) => path);
    const more = [...repaired.keys()].filter((path) => !built[0].files.has(path));
    check(!differ.length && !more.length, `the build after the fix left other files than a clean build: ${[...differ, ...more]}`);
    console.log("  a build that failed keeps what compiled, and the next one finishes it");

    const refused = await run(purr, args, game, { PURR_JOBS: "many" });
    check(refused.code !== 0 && refused.said.includes("PURR_JOBS is 'many'"), `PURR_JOBS=many should be refused:\n${refused.said}`);
    console.log("  PURR_JOBS that's no number is refused");
}

async function main() {
    check(existsSync(opts.purr), `${opts.purr} doesn't exist`);
    const root = resolve(mkdtempSync(join(tmpdir(), "purr-cache-test-")));
    const installation = join(root, "installation");
    console.log(`Private installation and fixtures: ${root}`);
    try {
        const original = dirname(dirname(opts.purr));
        mkdirSync(installation);
        for (const part of ["bin", "include", "src", "lib", "web", "mingw", "linux", "wasi", "VERSION"]) {
            const path = join(original, part);
            if (existsSync(path)) cpSync(path, join(installation, part), { recursive: true, dereference: true });
        }
        // A release's engine is compiled already, and a game's debug build takes that. These are of one that compiles it
        rmSync(join(installation, "lib", "editor"), { recursive: true, force: true });
        const purr = join(installation, "bin", process.platform === "win32" ? "purr.exe" : "purr");
        cpSync(opts.purr, purr);
        checkEngineHeaders(installation);
        const version = await run(purr, ["version"], root);
        check(version.code === 0, `private installation's purr version failed:\n${version.said}`);
        const embedded = /clang:\s+built in/.test(version.said);
        if (!embedded) console.log("External compiler is unchanged; installed-header and configuration invalidation are still exercised.");
        if (opts.optimizationOnly) {
            for (const target of opts.web ? ["native", "web"] : ["native"])
                await optimizationTests(purr, installation, root, target);
            if (opts.web) await webRunTest(purr, root, true, "-O3");
            console.log("Optimization integration tests passed.");
            return;
        }
        if (opts.serverOnly) await serverTests(purr, root);
        if (!opts.watchOnly && !opts.serverOnly) {
            if (inPart("modes")) {
                for (const target of opts.web ? ["native", "web"] : ["native"]) {
                    await strippingTests(purr, installation, root, target, embedded);
                    await assetModeTests(purr, root, target);
                    await optimizationTests(purr, installation, root, target);
                }
            }
            if (!opts.stripOnly) {
                if (inPart("at-once"))
                    for (const target of opts.web ? ["native", "web"] : ["native"]) await atOnceTests(purr, root, target);
                if (inPart("cache"))
                    for (const target of opts.web ? ["native", "web"] : ["native"]) await targetTests(purr, installation, root, target, embedded);
            }
        }
        if (!opts.serverOnly && !opts.stripOnly && (opts.web || opts.watchOnly) && inPart("cache")) {
            await webRunTest(purr, root);
            await webRunTest(purr, root, true);
            await webRerunTest(purr, root);
        }
        if (!opts.watchOnly && !opts.stripOnly && !opts.serverOnly && inPart("cache")) await nativeRunTest(purr, root);
        if (!opts.serverOnly && !opts.watchOnly && !opts.stripOnly && inPart("cache")) await serverTests(purr, root);
        console.log(opts.part ? `Cache integration tests (${opts.part}) passed.` : "Cache integration tests passed.");
    } finally {
        if (opts.keep) console.log(`Kept fixtures: ${root}`);
        else removeOwned(root, root);
    }
}

main().catch((error) => { console.error(error.message); process.exitCode = 1; });
