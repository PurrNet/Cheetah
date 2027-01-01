// A generate kept from one build to the next (build.c, GENERATION_FILE), and a run with no window's kept folder:
// a real front end and pack with the controlled compiler/linker of build_overlap_test.mjs, so what purr compiles
// again, and what it doesn't, is checked without compiling C or running a game.
import { spawn } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, utimesSync, writeFileSync } from "node:fs";
import { delimiter, dirname, join, resolve } from "node:path";
import assert from "node:assert/strict";

const [purr, compiler, work] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const installation = join(root, "installation"), bin = join(installation, "bin");
const tools = join(root, "tools", "bin"), events = join(root, "events");
for (const folder of [bin, tools, events]) mkdirSync(folder, { recursive: true });
const suffix = process.platform === "win32" ? ".exe" : "";
cpSync(purr, join(bin, `purr${suffix}`));
cpSync(compiler, join(tools, `clang${suffix}`));
for (const original of new Set([dirname(purr), dirname(compiler)])) {
    for (const name of readdirSync(original).filter(name => name.endsWith(".dll"))) {
        cpSync(join(original, name), join(bin, name));
        cpSync(join(original, name), join(tools, name));
    }
}
// A file as it would be long after it was saved: a generate isn't kept when an asset was written as it ran
const saved = new Date("2021-01-01T00:00:00Z");
function put(path, text, time = saved) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
    utimesSync(path, time, time);
}
put(join(installation, "include", "purr", "run.h"), "// fixture\n");
put(join(installation, "mingw", "libclang_rt.builtins-x86_64.a"), "fixture");
put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\n");
put(join(installation, "src", "engine", "engine.c"), "// engine source\n");
const env = { ...process.env, PURR_HIDDEN: "1", PURR_JOBS: "2",
    PURR_TEST_BUILD_EVENTS: events, LLVM_ROOT: dirname(tools), PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}` };
delete env.PURRC_TIMES; // It asks for the compiler's phases, so nothing is kept

function run(args) {
    const child = spawn(join(bin, `purr${suffix}`), args, { env, windowsHide: true });
    let said = "";
    child.stdout.on("data", data => said += data);
    child.stderr.on("data", data => said += data);
    // A limit for a run that hangs, which ends when purr does: on a loaded machine one has passed 30 s
    const timer = setTimeout(() => child.kill(), 120000);
    return new Promise((accept, reject) => {
        child.on("error", reject);
        child.on("close", code => { clearTimeout(timer); accept({ code, said }); });
    });
}

const generated = /purr: compiling Purr code and assets/, kept = /purr: Purr code and assets are up to date/;
async function build(game, what, expected, ...more) {
    const built = await run(["build", game, ...more]);
    assert.equal(built.code, 0, `${what}:\n${built.said}`);
    assert.match(built.said, expected, `${what}:\n${built.said}`);
    assert.doesNotMatch(built.said, expected === kept ? generated : kept, `${what}:\n${built.said}`);
    return built;
}

try {
    const version = await run(["--version"]);
    assert.equal(version.code, 0, version.said);
    put(join(installation, "VERSION"), /^purr (\S+)/m.exec(version.said)[1]);

    const external = join(root, "external");
    put(join(external, "game.purr"), "extern void report(int value);\nsystem Tick() { report(1); }\nscene Main { }\n");
    await build(external, "an extern survives compiler teardown", generated);
    const names = readFileSync(join(external, ".purr", "native-debug", "gen", "generation"), "utf8");
    assert.match(names, /\nreport\n/, "the cache must keep the C name for web linker diagnostics");
    await build(external, "the cached generate keeps extern names", kept);

    const game = join(root, "kept");
    const source = (value) => "asset string rules = \"rules.txt\";\nscene Main { }\nsingleton State { int value; }\n"
        + `system Tick(mut State state) { state.value = rules.length + ${value}; }\n`;
    put(join(game, "rules.txt"), "the rules of the game\n");
    put(join(game, "game.purr"), source(1));
    const gen = join(game, ".purr", "native-debug", "gen"), record = join(gen, "generation");

    await build(game, "a first build generates", generated);
    assert(existsSync(record), "a generate leaves its record");
    const header = statSync(join(gen, "game.h"), { bigint: true }).mtimeNs;
    const again = await build(game, "an unchanged build keeps the generate", kept);
    assert.match(again.said, /C\/C\+\+ objects are up to date/, again.said);
    assert.equal(statSync(join(gen, "game.h"), { bigint: true }).mtimeNs, header, "a kept generate writes nothing");
    assert.equal(readFileSync(join(game, ".build", "kept.pack")).includes("the rules of the game"), true);

    // The game's code, by its size and its time
    put(join(game, "game.purr"), source(22));
    await build(game, "an edit of the code generates", generated);
    await build(game, "...once", kept);
    put(join(game, "game.purr"), source(33), new Date("2021-06-01T00:00:00Z"));
    await build(game, "an edit of the same size, saved later, generates", generated);
    await build(game, "...once", kept);

    // An asset's file, and the pack it's in
    put(join(game, "rules.txt"), "other rules for the game\n");
    await build(game, "an asset's edit generates", generated);
    assert.equal(readFileSync(join(game, ".build", "kept.pack")).includes("other rules for the game"), true);
    await build(game, "...once", kept);
    // One saved a moment before the build is as good as any: its stamp is the same after the generate as before
    put(join(game, "rules.txt"), "rules written just now\n", new Date());
    await build(game, "an asset saved just before a build generates", generated);
    await build(game, "...once", kept);
    // One written as a first generate ran may have been read before or after: no record, and the next build
    // generates again. A time after the build's start stands for that
    const fresh = join(root, "fresh");
    put(join(fresh, "game.purr"), source(1));
    put(join(fresh, "rules.txt"), "written as the generate ran\n", new Date(Date.now() + 3600000));
    await build(fresh, "a first build generates", generated);
    await build(fresh, "an asset written during a first generate leaves no record", generated);
    assert(!existsSync(join(fresh, ".purr", "native-debug", "gen", "generation")));
    put(join(fresh, "rules.txt"), "written as the generate ran\n", new Date("2021-03-01T00:00:00Z"));
    await build(fresh, "saved before the build, its generate is kept", generated);
    await build(fresh, "...from then on", kept);

    // The game's own C, and what it includes that isn't in the game's folder or is no header by its name: each is
    // compiled in, so a change to one compiles the C again and makes another game of it
    const shared = join(root, "shared"), native = join(root, "native");
    const compiles = /C\/C\+\+ objects are up to date/;
    const identity = () => readFileSync(join(native, ".purr", "native-debug", "gen", "generation"), "utf8").split("\n")[8];
    put(join(native, "game.purr"), "extern int Add(int value);\nscene Main { }\nsingleton State { int value; }\n"
        + "system Tick(mut State state) { state.value = Add(state.value); }\n");
    put(join(native, "add.c"), "#include <stdint.h>\n#include \"purr/run.h\"\n#  include \"../shared/rules.h\"\n"
        + "#include \"table.def\"\n#include \"missing.h\"\nint32_t Add(int32_t v) { return v + ADD; }\n");
    put(join(native, "table.def"), "// 1\n");
    put(join(shared, "rules.h"), "#include \"deep/value.h\"\n#include \"rules.h\"\n");
    put(join(shared, "deep", "value.h"), "#define ADD 1000\n");
    await build(native, "a game with C generates", generated);
    assert.match((await build(native, "...once", kept)).said, compiles);
    const later = new Date("2021-06-01T00:00:00Z");
    for (const [path, text] of [[join(shared, "deep", "value.h"), "#define ADD 2000\n"], [join(shared, "rules.h"),
        "#include \"deep/value.h\"\n#define MORE 1\n"], [join(native, "table.def"), "// 2\n"], [join(native, "missing.h"), "// here\n"]]) {
        const before = identity();
        put(path, text, later);
        const built = await build(native, `${path} changed`, generated);
        assert.doesNotMatch(built.said, compiles, `${path} changed:\n${built.said}`);
        assert.notEqual(identity(), before, `${path} changed the game's identity`);
        assert.match((await build(native, "...once", kept)).said, compiles);
    }
    // The same files at another place are the same game
    const moved = join(root, "moved"), here = identity();
    for (const folder of ["shared", "native"]) cpSync(join(root, folder), join(moved, folder), { recursive: true, filter: from => !/[\\/]\.(purr|build)$/.test(from) });
    await build(join(moved, "native"), "a copy elsewhere", generated);
    assert.equal(readFileSync(join(moved, "native", ".purr", "native-debug", "gen", "generation"), "utf8").split("\n")[8], here);

    // The build's options
    await build(game, "another symbol generates", generated, "--define", "EXTRA");
    await build(game, "...once", kept, "--define", "EXTRA");
    await build(game, "the symbol gone, it generates", generated);
    await build(game, "another mode has its own generate", generated, "--release");
    await build(game, "...kept", kept, "--release");
    await build(game, "...beside the first mode's", kept);

    // What purrc wrote, and the record itself
    writeFileSync(join(gen, "game.c"), "// edited\n");
    await build(game, "a generated file that changed is made again", generated);
    await build(game, "...once", kept);
    rmSync(join(gen, "game_parts.txt"));
    await build(game, "a generated file that's gone is made again", generated);
    const whole = readFileSync(record, "utf8");
    assert.match(whole, /^purr generation 4\n[0-9a-f]{64}\n/);
    // What it holds after its key and two stamps: whether assets are the match's, its most players, how
    // many of a page's pixels a meter is (none here), the simulation's identity, the externs' names (this game has none) and the paths its assets name, each text after a
    // line of its length.
    // Nothing of the game's title, appId or version, which no build reads
    const lines = whole.split("\n");
    assert.match(lines[4], /^[01]$/, whole);
    assert.equal(lines[5], "16", whole);
    assert.equal(lines[6], "0", whole);
    assert.equal(lines[7], "64", whole);
    assert.match(lines[8], /^[0-9a-f]{64}$/, whole);
    assert.deepEqual(lines.slice(9, 12), ["0", "", "1"], whole);
    assert.match(lines[13], /rules\.txt$/, whole);
    assert.equal(lines.length, 15, whole);
    writeFileSync(record, whole.slice(0, whole.length - 9));
    await build(game, "a record cut short is none", generated);
    // The record that build left, which the next build would keep, but for its first line
    const made = readFileSync(record, "utf8");
    assert.match(made, /^purr generation 4\n/);
    writeFileSync(record, made.replace(/^purr generation 4\n/, "purr generation 3\n"));
    await build(game, "a record of another layout is none", generated);
    writeFileSync(record, readFileSync(record, "utf8").replace(/\n[0-9a-f]{64}\n/, `\n${"0".repeat(64)}\n`));
    await build(game, "another key's record is none", generated);
    await build(game, "...and the generate leaves its own", kept);

    // A match that counts in a page's pixels says so in the web module, which a kept generate writes too
    const pixels = join(root, "pixels");
    put(join(pixels, "game.purr"), "settings { yDown = true; meter = 100; }\nscene Main { }\n");
    await build(pixels, "a game in pixels generates", generated);
    assert.equal(readFileSync(join(pixels, ".purr", "native-debug", "gen", "generation"), "utf8").split("\n")[6], "100");
    await build(pixels, "...once", kept);

    // A report is of a generate, and its phases: never kept
    const reported = await run(["build", game, "--report", join(root, "report.json")]);
    assert.equal(reported.code, 0, reported.said);
    assert.match(reported.said, generated, reported.said);
    assert(JSON.parse(readFileSync(join(root, "report.json"), "utf8")).purrPhases.length > 0);
    await build(game, "after a report, the generate is kept", kept);

    // A warning is said by every build
    const warned = join(root, "warned");
    put(join(warned, "game.purr"), "scene Main { }\nsingleton State { int value; }\nsystem Tick(mut State state) { }\n");
    for (const time of ["first", "second"]) {
        const built = await build(warned, `the ${time} build of code with a warning generates`, generated);
        assert.match(built.said, /warning:/, built.said);
    }
    assert(!existsSync(join(warned, ".purr", "native-debug", "gen", "generation")), "a generate that warned leaves no record");

    // A run with no window keeps its folder: its program is linked again, and its pack copied, when they changed. Not
    // a dev build, so the builds' generate is kept (a dev build's is its own)
    const once = join(game, ".purr", "native-debug", "run", "once-1");
    const first = await run(["run", game, "--frames", "1", "--no-dev"]);
    assert.equal(first.code, 0, first.said);
    assert.match(first.said, kept, first.said);
    assert.match(first.said, /purr: linking/, first.said);
    const program = join(once, `kept${suffix}`), pack = join(once, "kept.pack");
    assert(existsSync(program) && existsSync(pack), `the run's program and pack stay in ${once}: ${first.said}`);
    const linked = statSync(program, { bigint: true }).mtimeNs;
    const second = await run(["run", game, "--frames", "1", "--no-dev"]);
    assert.equal(second.code, 0, second.said);
    assert.match(second.said, /purr: linked output is up to date/, second.said);
    assert.equal(statSync(program, { bigint: true }).mtimeNs, linked, "an unchanged run links nothing");
    put(join(game, "rules.txt"), "the run's own rules\n", new Date("2021-04-01T00:00:00Z"));
    const third = await run(["run", game, "--frames", "1", "--no-dev"]);
    assert.equal(third.code, 0, third.said);
    assert.match(third.said, generated, third.said);
    assert.equal(readFileSync(pack).includes("the run's own rules"), true, "the run's pack is the game's new one");
    assert.equal(readFileSync(join(game, ".build", "kept.pack")).includes("rules written just now"), true,
        "a run leaves the last build's pack alone");
    await build(game, "a build after the run keeps the run's generate", kept);
    assert.equal(readFileSync(join(game, ".build", "kept.pack")).includes("the run's own rules"), true,
        "...and places its pack");

    // A dev build is another generate, and a .tweaks file made since is no file the last one watched
    const dev = await run(["run", game, "--frames", "1"]);
    assert.equal(dev.code, 0, dev.said);
    assert.match(dev.said, generated, `a dev run generates its own: ${dev.said}`);
    put(join(game, "new.tweaks"), "// Nothing set\n");
    await build(game, "a build after a new .tweaks file generates", generated);
    console.log("generation: ok");
} finally {
    rmSync(root, { recursive: true, force: true });
}
