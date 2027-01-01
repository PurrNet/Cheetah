// The engine and the physics that come compiled with purr (lib/editor, editor_libraries.inc): what a debug build for
// this machine links in place of compiling them, and so does the program that works out a game's constants, whatever the
// game is built for. Any other library is left alone, another build of purr's or another compiler's, and a game with
// options of its own compiles its engine with them. By what a stand-in for clang was told to compile and to link
// (build_compiler.c). That the match is the same either way is package_modes_test.mjs's.
// node shipped_engine_test.mjs <purr> <purr_cli_build_compiler> <work folder>
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { delimiter, dirname, join, resolve } from "node:path";
import assert from "node:assert/strict";
import { run as program } from "../../../tools/test_program.mjs";

const [purr, compiler, work] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const installation = join(root, "installation"), bin = join(installation, "bin");
const suffix = process.platform === "win32" ? ".exe" : "";
const put = (path, text) => { mkdirSync(dirname(path), { recursive: true }); writeFileSync(path, text); };
const slashes = path => path.replaceAll("\\", "/");

function toolsIn(folder) {
    const tools = join(root, folder, "bin");
    mkdirSync(tools, { recursive: true });
    for (const name of ["clang", "llvm-ar", "wasm-ld"]) cpSync(compiler, join(tools, name + suffix));
    for (const name of readdirSync(dirname(compiler)).filter(name => name.endsWith(".dll"))) cpSync(join(dirname(compiler), name), join(tools, name));
    return tools;
}
const tools = toolsIn("tools"), otherTools = toolsIn("other tools");
mkdirSync(bin, { recursive: true });
cpSync(purr, join(bin, `purr${suffix}`));
for (const name of readdirSync(dirname(purr)).filter(name => name.endsWith(".dll"))) cpSync(join(dirname(purr), name), join(bin, name));
put(join(installation, "include/purr/run.h"), "// fixture\n");
put(join(installation, "include/purr/embed.h"), "// fixture\n");
for (const runtime of ["mingw", "linux"]) put(join(installation, runtime, "libclang_rt.builtins-x86_64.a"), "fixture");
put(join(installation, "wasi/libclang_rt.builtins.a"), "fixture");
for (const system of ["native", "web", ...(process.platform === "linux" ? [] : ["linux"])]) put(join(installation, "lib", system, "libpurr_platform.a"), "!<arch>\n");
for (const file of ["engine/engine.c", "engine/memory.c", "engine/page.c", "packages/box2d/solver.c", "packages/box3d/solver.c"])
    put(join(installation, "src", file), `// ${file}\n`);

let runs = 0;
// What purr had compiled, and each link: [what it makes, [its arguments]]
async function build(args, cwd, more = {}) {
    const events = join(root, `events-${++runs}`), links = join(root, `links-${runs}.txt`), from = more.tools ?? tools;
    mkdirSync(events);
    const env = { ...process.env, PURR_HIDDEN: "1", LLVM_ROOT: dirname(from), PATH: `${from}${delimiter}${bin}${delimiter}${process.env.PATH}`,
        PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_LINKS: links, ...more.env };
    for (const name of ["CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH", "SDKROOT", "MACOSX_DEPLOYMENT_TARGET"]) if (!more.env?.[name]) delete env[name];
    const { code, out } = await program(join(bin, `purr${suffix}`), args, { cwd, env, seconds: 120 });
    const all = existsSync(links) ? readFileSync(links, "utf8").split(/\r?\n\r?\n/).map(link => link.split(/\r?\n/).map(slashes)).filter(link => link.includes("-o")) : [];
    return { code, out, compiled: readdirSync(events), links: all.map(link => [link[link.indexOf("-o") + 1], link]) };
}

const plain = "scene Main { }\nsingleton State { int value; }\nsystem Tick(mut State state) { state.value += 1; }\n";
// The stand-in's program works nothing out, so this one's build ends there: after the link this looks at
const worked = plain + "int Made() { return 3; }\nconst List<int> Values = All();\nList<int> All() { mut List<int> l = []; l.Add(Made()); return l; }\n"
    + "system More(mut State state) { state.value += Values[0]; }\n";
const shipped = ["memory.c.o", "page.c.o", "libengine.a"].map(name => slashes(join(installation, "lib/editor", name)));
let games = 0;
// Builds a new game, and says whose engine each link took: "purr's", or "its own" that it compiled
async function engines(source, args = [], more = {}) {
    const game = join(root, `game-${++games}`);
    put(join(game, "game.purr"), source);
    const made = await build(["build", game, "-o", join(root, `game-${games}.out`), ...args], root, more);
    const whose = name => {
        const link = made.links.find(([output]) => name.test(output));
        assert(link, `${args.join(" ")}: no link of ${name}:\n${made.out}`);
        const taken = shipped.filter(path => link[1].includes(path)), own = link[1].filter(arg => /\/engine[^/]*\/(engine\.c|\d+)\.o$/.test(arg));
        assert((taken.length === 3 && !own.length) || (!taken.length && own.length), `one engine, whole:\n${link[1].join("\n")}`);
        return taken.length ? "purr's" : "its own";
    };
    if (source === worked) return whose(/\/build-code\/build(\.exe)?$/);
    if (!args.includes("--web")) assert.equal(made.code, 0, made.out); // (What a page is packaged from isn't here)
    const found = whose(args.includes("--web") ? /\.wasm$/ : /game-\d+\.out/);
    assert.equal(made.compiled.includes("engine.c"), found === "its own", "compiled only where it's linked");
    return found;
}
async function both(expected, why, args, more) {
    assert.equal(await engines(plain, args, more), expected, `${why}: the game`);
    assert.equal(await engines(worked, args, more), expected, `${why}: the program of its constants`);
    console.log(`  ${why}: ${expected}`);
}

try {
    const version = await build(["--version"], root);
    put(join(installation, "VERSION"), /^purr (\S+)/m.exec(version.out)[1]);
    await both("its own", "a purr with none");

    const packaging = join(root, "packaging");
    mkdirSync(packaging);
    const made = await build(["--precompile-editor", join(tools, `llvm-ar${suffix}`)], packaging);
    assert.equal(made.code, 0, made.out);
    renameSync(join(packaging, "editor"), join(installation, "lib/editor"));
    await both("purr's", "a debug build");
    await both("purr's", "-O3, the level it has", ["-O3"]);

    // Each of these is put back as it was, and the library is purr's again
    const other = async (why, path, text) => {
        const was = readFileSync(path);
        text === null ? rmSync(path) : writeFileSync(path, text);
        await both("its own", why);
        writeFileSync(path, was);
    };
    const made_by = join(installation, "lib/editor/engine.sha256"), archive = join(installation, "lib/editor/libengine.a");
    await other("purr with another engine", join(installation, "src/engine/engine.c"), "// a later one\n");
    await other("purr with another header", join(installation, "include/purr/run.h"), "// a later one\n");
    await other("another purr's library", archive, `${readFileSync(archive, "utf8")}\n`);
    await other("another purr's object", join(installation, "lib/editor/page.c.o"), "another");
    await other("a key that isn't this library's", made_by, "0".repeat(64));
    await other("no key", made_by, null);
    await other("no library", archive, null);
    await both("its own", "another compiler", [], { tools: otherTools });
    await both("its own", "headers the environment adds", [], { env: { CPATH: root } });
    await both("purr's", "all of it as it was");

    // Options that the engine's C is compiled by: the game has its own, while its constants' program is this machine's
    for (const args of [["--define", "FAST"], ["-O1"], ["--release"], ["--distribution"], ["--server"], ["--web"],
        ...(process.platform === "linux" ? [] : [["--linux"]])]) {
        assert.equal(await engines(plain, args), "its own", `${args.join(" ")}: the game`);
        assert.equal(await engines(worked, args), "purr's", `${args.join(" ")}: the program of its constants`);
        console.log(`  ${args.join(" ")}: its own, and purr's for its constants`);
    }
    console.log("shipped engine: passed");
} finally {
    rmSync(root, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
}
