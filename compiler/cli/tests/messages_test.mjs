// `purr ... --messages json`, which every engine's plugin reads instead of purr's text: each line
// on stderr is one JSON object, a `progress`, a `message` or, last, the `end`. What the game's code is told, what purr
// itself refuses, what clang says and what nobody expected, each as a message with its place in the developer's own
// file; what a build made and read; and the same build's text without the option. Then `--staged`, the folder of what
// a player ships. With the controlled compiler of build_overlap_test.mjs in clang's place.
import { spawn } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, statSync, unlinkSync, utimesSync, writeFileSync } from "node:fs";
import { delimiter, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";

const [purr, compiler, library, sample, work] = process.argv.slice(2).map(path => resolve(path));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const installation = join(root, "installation"), bin = join(installation, "bin");
const tools = join(root, "tools", "bin"), events = join(root, "events"), says = join(root, "says");
for (const folder of [bin, tools, events, says]) mkdirSync(folder, { recursive: true });
const suffix = process.platform === "win32" ? ".exe" : "";
const shared = process.platform === "win32" ? ".dll" : process.platform === "darwin" ? ".dylib" : ".so";
cpSync(purr, join(bin, `purr${suffix}`));
cpSync(compiler, join(tools, `clang${suffix}`));
for (const original of new Set([dirname(purr), dirname(compiler)])) {
    for (const name of readdirSync(original).filter(name => name.endsWith(".dll"))) {
        cpSync(join(original, name), join(bin, name));
        cpSync(join(original, name), join(tools, name));
    }
}
let clock = Date.parse("2021-01-01T00:00:00Z"); // Each file later than the last
function put(path, text) {
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
    clock += 60000;
    utimesSync(path, new Date(clock), new Date(clock));
    return path;
}
put(join(installation, "include", "purr", "run.h"), "// fixture\n");
put(join(installation, "include", "purr", "embed.h"), "// fixture\n");
put(join(installation, "mingw", "libclang_rt.builtins-x86_64.a"), "fixture");
put(join(installation, "lib", "native", "libpurr_platform.a"), "!<arch>\n");
put(join(installation, "src", "engine", "engine.c"), "// engine source\n");

const env = { ...process.env, PURR_HIDDEN: "1", PURR_JOBS: "2", PURR_TEST_BUILD_EVENTS: events, PURR_TEST_BUILD_LIBRARY: library,
    PURR_TEST_UNITY_SCHEMA: sample, PURR_TEST_BUILD_SAYS: says, LLVM_ROOT: dirname(tools), NO_COLOR: "1",
    PATH: `${tools}${delimiter}${bin}${delimiter}${process.env.PATH}` };
for (const name of ["PURRC_TIMES", "PURRC_MEMORY", "PURR_BUILD_LOG"]) delete env[name];
const project = join(root, "Ünder [1]"); // A name JSON, the file system and a pattern each have a say on
mkdirSync(project);

function run(args) {
    const child = spawn(join(bin, `purr${suffix}`), args, { env, cwd: project, windowsHide: true, stdio: ["ignore", "pipe", "pipe"] });
    const said = { out: [], err: [] };
    child.stdout.on("data", data => said.out.push(data));
    child.stderr.on("data", data => said.err.push(data));
    const timer = setTimeout(() => child.kill(), 60000); // For a run that hangs
    return new Promise((accept, reject) => {
        child.on("error", reject);
        child.on("close", code => {
            clearTimeout(timer);
            const [out, err] = [said.out, said.err].map(of => Buffer.concat(of).toString("utf8").replaceAll("\r\n", "\n"));
            accept({ code, out, err });
        });
    });
}
// The events of a run with the option: every line of stderr is one, and the last is the end, which has the exit code
async function heard(...args) {
    const { code, out, err } = await run([...args, "--messages", "json"]);
    const all = err.split("\n").filter(line => line.trim()).map(line => {
        try {
            return JSON.parse(line);
        } catch {
            assert.fail(`${args.join(" ")}: a line that's no JSON: ${line}`);
        }
    });
    const end = all.pop();
    assert(end?.event === "end", `${args.join(" ")}: the end is said last:\n${err}`);
    assert.equal(end.result, code, "the end has the exit code");
    assert(all.every(event => event.event === "progress" || event.event === "message"), err);
    const messages = all.filter(event => event.event === "message");
    assert.equal(end.errors, messages.filter(m => m.severity === "error").length);
    assert.equal(end.warnings, messages.filter(m => m.severity === "warning").length);
    assert(code === 0 || end.errors > 0, `${args.join(" ")}: a command that fails says an error:\n${err}`);
    return { code, out, end, messages, progress: all.filter(event => event.event === "progress"),
        errors: messages.filter(m => m.severity === "error"), warnings: messages.filter(m => m.severity === "warning") };
}
// The names an `end` says a change to makes what was made old, of one folder; "itself" for a file
const readOf = (end, file) => end.reads.filter(read => read.file === file).flatMap(read => read.kinds?.split(" ") ?? "itself");
const sources = resolve(dirname(fileURLToPath(import.meta.url)), "..", ".."); // compiler/
const slashed = path => path.replaceAll("\\", "/");
const whole = (...path) => slashed(join(project, ...path));

const good = "scene Main { }\nsingleton State { int value; }\nsystem Tick(mut State state) { state.value = 1; }\n";
const warned = good + "component Lamp { int lit; }\nsystem Shine(mut Lamp lamp) { lamp.lit++; }\n";
const broken = "scene Main { }\nsingleton State { int value; }\nsystem Tick(mut State state)\n{\n    state.valeu = \"ü\\t\";\n}\n";

try {
    put(join(installation, "VERSION"), /^purr (\S+)/m.exec((await run(["--version"])).out)[1]);

    // What purr refuses, before it has read anything: an error with the words a terminal gets, and no file
    let r = await heard("unity", "Assets", "-o", "out", "--wrong");
    assert.notEqual(r.code, 0);
    assert.equal(r.errors.length, 1);
    assert.match(r.errors[0].text, /--wrong/);
    assert.equal(r.errors[0].file, undefined);
    assert.match(r.errors[0].shown, /^purr: /, "`shown` is what a terminal has");
    r = await heard("nonsense");
    assert.match(r.errors[0].text, /nonsense/);

    // An answer on stdout stays the answer alone, wherever the option is
    r = await heard("--version");
    assert.match(r.out, /^purr \S+/);
    assert.equal(r.messages.length, 0);

    // The code: the place, the text and the notes, apart, and the line itself
    const game = join(project, "game");
    put(join(game, "game.purr"), broken);
    r = await heard("unity", "game", "-o", "out");
    assert.equal(r.code, 1);
    let error = r.errors[0];
    assert.deepEqual([error.file, error.line, error.column], [whole("game", "game.purr"), 5, 11], JSON.stringify(error));
    assert.match(error.text, /valeu/);
    assert.doesNotMatch(error.text, /error:|game\.purr/, "the text has neither its severity nor its place in it");
    assert.equal(error.source, "    state.valeu = \"ü\\t\";");
    assert.equal(error.purr, undefined, "the Purr is the developer's own file here");
    const plain = await run(["unity", "game", "-o", "out"]);
    assert.equal(plain.code, 1);
    assert(plain.err.includes(error.shown), `a terminal has the same words:\n${plain.err}\nand ${error.shown}`);

    // Purr a front end wrote: the message is at the developer's line, with the Purr's beside it
    put(join(game, "game.purr.map"), `host\tgodot\n3\t${whole("scripts/hero.gd")}\t7\t1\n5\t${whole("scripts/hero.gd")}\t8\t1\n`);
    put(join(project, "scripts", "hero.gd"), "\n".repeat(7) + "\tvaleu = 1\n");
    r = await heard("unity", "game", "-o", "out");
    error = r.errors[0];
    assert.deepEqual([error.file, error.line, error.column], [whole("scripts", "hero.gd"), 8, 1]);
    assert.deepEqual(error.purr, { file: whole("game", "game.purr"), line: 5, column: 11 });
    assert.equal(error.source, "\tvaleu = 1");
    unlinkSync(join(game, "game.purr.map"));

    // A copy an engine's package made of the project's own .purr files, to build beside what it lowered: the file
    // that's the developer's is named, in the place and in the words
    put(join(game, "game.purr"), good);
    put(join(game, "shared", ".copy-of"), project + "\n");
    put(join(game, "shared", "rules", "combat.purr"), "namespace Combat;\nint Hurt(int by) { return bye; }\n");
    put(join(project, "rules", "combat.purr"), "namespace Combat;\nint Hurt(int by) { return bye; }\n");
    for (const command of [["unity", "game", "-o", "out"], ["schedule", "game/shared", "--bindings"]]) {
        r = await heard(...command);
        assert.equal(r.code, 1);
        assert.deepEqual([r.errors[0].file, r.errors[0].line], [whole("rules", "combat.purr"), 2], command.join(" "));
        assert(!r.errors.some(e => slashed(e.shown).includes("game/shared")), `${command.join(" ")}: ${r.errors[0].shown}`);
    }
    rmSync(join(game, "shared"), { recursive: true });

    // A build that works: the steps, with how far each is, its warnings, and what it made
    put(join(game, "game.purr"), warned);
    r = await heard("unity", "game", "-o", "out");
    assert.equal(r.code, 0, JSON.stringify(r.messages));
    assert(r.progress.some(p => /compil/.test(p.step)), JSON.stringify(r.progress));
    assert(r.progress.every(p => p.step && (p.of === undefined || p.done <= p.of)), JSON.stringify(r.progress));
    assert.equal(r.warnings.length, 1, JSON.stringify(r.warnings));
    assert.match(r.warnings[0].text, /Shine/);
    assert(r.warnings[0].notes.length > 0 && r.warnings[0].notes.every(note => !/note:/.test(note)), JSON.stringify(r.warnings[0]));
    const made = kind => r.end.outputs.filter(output => output.kind === kind).map(output => output.file);
    assert.deepEqual(made("game").map(file => /\/out\/game-\d+\.\w+$/.test(file)), [true], JSON.stringify(r.end.outputs));
    assert.equal(made("host").length, 1);
    assert(r.end.outputs.every(output => existsSync(output.file)), "each output is there");
    // The same again builds nothing, and has the same warnings and the same outputs
    const again = await heard("unity", "game", "-o", "out");
    assert(again.messages.some(m => /nothing changed/.test(m.text)), JSON.stringify(again.messages));
    assert.deepEqual(again.warnings, r.warnings);
    assert.deepEqual(again.end.outputs, r.end.outputs);
    // ...and in a terminal too
    assert((await run(["unity", "game", "-o", "out"])).err.includes(r.warnings[0].shown));

    // A line that moved in the developer's file moves none of the Purr: what's kept of a build's warnings isn't said
    // at the old one
    const map = line => put(join(game, "game.purr.map"), `host\tgodot\n4\t${whole("scripts/hero.gd")}\t${line}\t1\n`);
    map(3);
    r = await heard("unity", "game", "-o", "out");
    assert.equal(r.warnings[0].line, 3);
    map(6);
    r = await heard("unity", "game", "-o", "out");
    assert.equal(r.warnings[0].line, 6);
    unlinkSync(join(game, "game.purr.map"));

    // What clang says of the C, as ours: with the file, its notes under it, and clang's own flag as its code
    const c = join(project, "with C");
    put(join(c, "game.purr"), good);
    put(join(c, "native.c"), "int native(void) { return 0; }\n");
    const native = join(c, "native.c");
    put(join(says, "native.c.txt"), `In file included from ${native}:1:\n${native}:3:7: warning: unused variable 'x' [-Wunused-variable]\n` +
        "    3 |   int x;\n      |       ^\n" +
        `${native}:9:2: error: use of undeclared identifier 'purr'\n    9 |  purr();\n      |  ^\n${native}:2:1: note: did you mean 'pure'?\n` +
        "1 warning and 1 error generated.\n");
    r = await heard("unity", "with C", "-o", "out c");
    assert.equal(r.code, 1);
    let [unused] = r.warnings;
    assert.deepEqual([unused.file, unused.line, unused.column, unused.code], [slashed(native), 3, 7, "-Wunused-variable"], JSON.stringify(r.messages));
    error = r.errors.find(e => e.line === 9);
    assert.equal(error.text, "use of undeclared identifier 'purr'");
    assert.match(error.notes[0], /did you mean 'pure'\?$/);
    assert.match(error.shown, / {4}9 \| {2}purr\(\);/, "with the lines clang shows under it");
    // Words of a tool nothing here knows aren't lost: the command's own error, or the last one, has them
    put(join(says, "native.c.txt"), "");
    unlinkSync(join(says, "native.c.txt"));
    env.PURR_TEST_BUILD_FAIL = "native.c";
    r = await heard("unity", "with C", "-o", "out c");
    delete env.PURR_TEST_BUILD_FAIL;
    assert.equal(r.code, 1);
    assert(r.errors.some(e => e.shown.includes("fixture compile error") || e.text.includes("fixture compile error")), JSON.stringify(r.errors));
    // A compiler or a linker that ends without a word still ends the build with an error that says so
    for (const [silent, what] of [["native.c", /^compiling native\.c failed: .*exit code 5 and said nothing of why\. Check/],
        ["link", /^linking failed: .*exit code 5 and said nothing of why\. Check/]]) {
        env.PURR_TEST_BUILD_SILENT = silent;
        r = await heard("unity", "with C", "-o", "out c");
        delete env.PURR_TEST_BUILD_SILENT;
        assert.equal(r.code, 1);
        assert(r.errors.some(e => what.test(e.text)), `${silent}: ${JSON.stringify(r.errors)}`);
    }

    // purr run's output is the game's
    r = await heard("run", "game", "--frames", "1");
    assert.equal(r.code, 2);
    assert.match(r.errors[0].text, /run/);

    // What a change to makes a build an older one, for an editor to watch: the game's folder and each package's, by the
    // kinds of file purr takes there, and the project's own list of packages. Also of a build that stood, one that
    // failed, and one whose package isn't there yet
    const uses = join(project, "uses");
    put(join(project, "purr.packages"), "./kit\n");
    put(join(project, "kit", "purr.packages"), "package Kit\n../deeper\n");
    put(join(project, "kit", "kit.purr"), "namespace Kit;\nconst int one = 1;\n");
    put(join(project, "deeper", "purr.packages"), "package Deeper\n");
    put(join(project, "deeper", "deeper.purr"), "namespace Deeper;\nconst int two = 2;\n");
    put(join(uses, "game.purr"), good);
    const follows = (end, what, own = [".c", ".h", ".cpp"]) => {
        for (const folder of ["uses", "kit", "deeper"]) {
            for (const kind of [".purr", ".purrgraph", "purr.packages", ...folder === "uses" ? own : [".c", ".h", ".cpp"]])
                assert(readOf(end, whole(folder)).includes(kind), `${what}, ${folder}, ${kind}: ${JSON.stringify(end.reads)}`);
        }
        assert.deepEqual(readOf(end, whole("purr.packages")), ["itself"], `${what}: ${JSON.stringify(end.reads)}`);
        assert.equal(new Set(end.reads.map(read => JSON.stringify(read))).size, end.reads.length, `${what}: each once`);
    };
    const build = ["unity", "uses", "-o", "out uses", "--project-packages", "."];
    r = await heard(...build);
    assert.equal(r.code, 0, JSON.stringify(r.errors));
    follows(r.end, "a build");
    const kept = await heard(...build);
    assert(kept.messages.some(m => /nothing changed/.test(m.text)), JSON.stringify(kept.messages));
    follows(kept.end, "a build that stood");
    follows((await heard("schedule", "uses", "--project-packages", ".")).end, "the schedule");
    follows((await heard("schedule", "uses", "--bindings", "--project-packages", ".")).end, "the shared declarations", []);
    put(join(uses, "game.purr"), broken);
    r = await heard(...build);
    assert.equal(r.code, 1);
    follows(r.end, "a build that failed");
    put(join(uses, "game.purr"), good);
    put(join(project, "kit", "purr.packages"), "package Kit\n../deeper\n../coming\n");
    r = await heard(...build);
    assert.equal(r.code, 1);
    follows(r.end, "a build with a package that isn't there");
    assert(readOf(r.end, whole("coming")).includes("purr.packages"), JSON.stringify(r.end.reads));
    unlinkSync(join(project, "purr.packages"));

    // --staged: the files a player ships, by the names it loads them by, in a folder of the caller's own
    const staged = join(project, "ships"), names = () => readdirSync(staged).sort();
    put(join(staged, "mine.txt"), "not purr's\n");
    put(join(c, `extra${shared}`), readFileSync(library)); // Any that's this system's
    r = await heard("unity", "with C", "-o", "out c", "--staged", "ships");
    assert.equal(r.code, 0, JSON.stringify(r.errors));
    const host = process.platform === "win32" ? "purr_embed.dll" : process.platform === "darwin" ? "libpurr_embed.dylib" : "libpurr_embed.so";
    assert.deepEqual(names(), [`extra${shared}`, `game${shared}`, "made-by", "mine.txt", host, "schema.json"].sort(), "with the library its C links");
    assert.deepEqual(r.end.outputs.map(output => output.file).sort(), names().filter(name => name !== "mine.txt").map(name => whole("ships", name)).sort());
    // Nothing changed: not a file is written, so whatever ships them has nothing to copy again
    const times = () => names().map(name => statSync(join(staged, name), { bigint: true }).mtimeNs);
    const before = times();
    r = await heard("unity", "with C", "-o", "out c", "--staged", "ships");
    assert(r.messages.some(m => /nothing changed/.test(m.text)), JSON.stringify(r.messages));
    assert.deepEqual(times(), before);
    // A file somebody took away comes back, and one the game no longer has goes
    unlinkSync(join(staged, `game${shared}`));
    assert.equal((await heard("unity", "with C", "-o", "out c", "--staged", "ships")).code, 0);
    assert(names().includes(`game${shared}`));
    unlinkSync(join(c, `extra${shared}`));
    r = await heard("unity", "with C", "-o", "out c", "--staged", "ships");
    assert.equal(r.code, 0, JSON.stringify(r.errors));
    assert(!names().includes(`extra${shared}`) && names().includes("mine.txt"), `${names()}`);

    // Unreal's C++: its refusals have their code and place, and the end says what a change to makes the match an older
    // one, for the plugin to watch: the C++ of any kind, the project's shared .purr files, its packages and their folders
    const module = join(project, "Source", "Game"), wrong = join(sources, "unreal", "tests", "arrays-wrong");
    for (const name of ["Wrong.h", "Wrong.cpp"]) put(join(module, name), readFileSync(join(wrong, name), "utf8"));
    put(join(module, "Game.Build.cs"), "");
    put(join(module, "Rules.purr"), "namespace Rules;\nconst int most = 4;\n");
    put(join(project, "purr.packages"), "./pkg\n");
    put(join(project, "pkg", "purr.packages"), "package Pkg\n");
    put(join(project, "pkg", "pkg.purr"), "namespace Pkg;\nconst int least = 1;\n");
    r = await heard("unreal", "Source", "-o", "unreal", "--project", ".");
    assert.equal(r.code, 1);
    assert.deepEqual([r.errors[0].file, r.errors[0].line, r.errors[0].column, r.errors[0].code], [whole("Source", "Game", "Wrong.cpp"), 5, 15, "PUE0005"],
        JSON.stringify(r.errors[0]));
    assert.match(r.errors[0].text, /^Append takes a TArray/);
    const watched = file => readOf(r.end, file);
    for (const kind of [".h", ".cpp", ".inl", ".purr"]) assert(watched(whole("Source")).includes(kind), `${kind}: ${JSON.stringify(r.end.reads)}`);
    assert.deepEqual(watched(whole("purr.packages")), ["itself"], JSON.stringify(r.end.reads));
    assert(watched(whole("pkg")).includes(".purr"), JSON.stringify(r.end.reads));

    // Everything purr and purrc say goes through say.h: a line printed past it is one no engine's plugin hears
    for (const folder of ["cli", "src", "unreal"]) {
        for (const name of readdirSync(join(sources, folder)).filter(name => /\.(c|inc)$/.test(name))) {
            if (["say.c", "sys.c"].includes(name)) continue; // sys.c shows a build's activity line in a terminal
            const text = readFileSync(join(sources, folder, name), "utf8").replaceAll(/"(\\.|[^"\\\n])*"/g, "\"\"");
            const past = /(fprintf|vfprintf|fputs|fputc|putc|fwrite)\s*\([^;]*\bstderr\b|\bperror\s*\(/.exec(text);
            assert(!past, `${folder}/${name} prints past say.h: ${past?.[0]}`);
        }
    }
    console.log("ok: --messages json says every message, a compiler's too, and the end; --staged has what a player ships");
} finally {
    rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
