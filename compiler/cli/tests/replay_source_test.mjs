// purr replay --source: what a replay file is made of, kept beside it so that a later purr can make the match's file
// again. The source of a game with a package of its own, C, and files outside its folder, of a Unity project and of one
// whose build code makes an asset: each builds the very same file with everything it came from gone, says nothing of
// this machine, and unpacks to a game like any other. Then a source of another purr's, broken ones, and a file for
// watching whose source can't be written.
// node compiler/cli/tests/replay_source_test.mjs <an installed purr> <a folder to work in>
import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import assert from "node:assert/strict";
import { sourceFiles, sourceOf } from "../../../platform/tests/replay_source.mjs";

const purr = resolve(process.argv[2]), work = resolve(process.argv[3]), here = dirname(fileURLToPath(import.meta.url));
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-")), none = "0".repeat(64);

function run(args, { cwd = root, env = {} } = {}) {
    return new Promise((done, refuse) => {
        const child = spawn(purr, args, { cwd, windowsHide: true, env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", ...env } });
        let said = "";
        for (const stream of [child.stdout, child.stderr]) stream.on("data", text => { said += text; });
        child.on("error", refuse).on("close", code => done({ code, said: said.replaceAll("\r\n", "\n") }));
    });
}
async function works(args, how) {
    const { code, said } = await run(args, how);
    assert.equal(code, 0, `purr ${args.join(" ")}:\n${said}`);
    return said;
}
async function fails(args, pattern, code = 1) {
    const refused = await run(args);
    assert.equal(refused.code, code, `purr ${args.join(" ")}:\n${refused.said}`);
    assert.match(refused.said, pattern);
}
function put(folder, files) {
    mkdirSync(folder, { recursive: true });
    for (const [name, is] of Object.entries(files)) {
        mkdirSync(dirname(join(folder, name)), { recursive: true });
        writeFileSync(join(folder, name), is);
    }
    return folder;
}
// Which simulation a game is, as its build would say
async function simulation(args, how) {
    const { said } = await run(["replay", ...args, "--simulation", none, "--source", join(root, "none.prs")], how);
    const id = / is simulation ([0-9a-f]{64}), not 0{64}, so nothing was written/.exec(said)?.[1];
    assert(id, said);
    return id;
}
const read = path => readFileSync(path), header = files => files.get("source").toString();
// None of these is anything of this machine's
function ours(files) {
    const machine = [root, dirname(here), dirname(dirname(purr))].flatMap(path => [path, path.replaceAll("\\", "/")]);
    for (const [name, is] of files) for (const path of machine) assert(!name.includes(path) && !is.includes(path), `${name} has ${path}`);
}
// Whether a file for watching runs a match of `id`
function runs(bytes, id, seats = 4) {
    const wasm = bytes.subarray(12, 12 + bytes.readUInt32LE(4)), pack = bytes.subarray(12 + wasm.length), decisions = Buffer.from([0, 1, 0, 0, 1, 0, 1, 0, 1, 0]);
    const file = new WebAssembly.Instance(new WebAssembly.Module(wasm), { wasi_snapshot_preview1: new Proxy({}, { get: () => () => { throw new Error("no host"); } }) }).exports;
    const at = file.purr_replay_begin(2, 2, 37, seats, decisions.length, pack.length) >>> 0;
    new Uint8Array(file.memory.buffer, at).set(Buffer.concat([Buffer.from(id, "hex"), createHash("sha256").update(decisions).digest(), decisions, pack]));
    return file.purr_replay_next() >>> 0 > 3;
}

// Another system's library: enough of an ELF file for x64 Linux to be known as one
const linux = Buffer.alloc(4096);
Buffer.from([0x7f, 0x45, 0x4c, 0x46, 2, 1, 1]).copy(linux);
linux.writeUInt16LE(3, 16);
linux.writeUInt16LE(62, 18);

async function whole() {
    const at = put(join(root, "whole"), {
        "game/game.purr": `using Shared;
settings { tickRate = 60; maxPlayers = 4; title = "Whole"; appId = "tests.source"; }
asset string rules = "rules.txt";
asset string picture = "art/picture.txt";
asset List<string> many = "art/*.txt";
asset string outside = "../kept/deep/outside.txt";
extern int Add(int a, int b);
tweak int Bonus = 1;
scene Main { }
singleton State { int score; int cheated; }
system Tick(mut State state) {
    state.score += rules.length + outside.length + Add(1, SHARED) + Bonus;
#if FASTER
    state.score *= 2;
#endif
}
dev system Cheat(mut State state) { state.cheated++; }
view Show() { Debug.Assert(picture.length > 0 && many.count > 0); }
`,
        "game/purr.packages": "../kept/pack\nbox3d\n", "game/rules.txt": "THE_RULES", "game/art/picture.txt": "A_PICTURE", "game/art/other.txt": "ANOTHER",
        "game/notes.txt": "NOTHING_NAMES_THIS", "game/add.c": '#include "../kept/rules.h"\nint Add(int a, int b) { return a + b + RULE; }\n', "game/tune.tweaks": "Bonus = 5;\n",
        "kept/rules.h": "#define RULE 3\n", "kept/deep/outside.txt": "OUTSIDE",
        "kept/pack/purr.packages": "package Shared\ngeometry\n", "kept/pack/shared.purr": "namespace Shared;\nconst int SHARED = 7;\n", "kept/pack/lib/libother.so": linux,
    });
    const game = join(at, "game"), flags = ["--dev", "--define", "FASTER"], id = await simulation([game, ...flags]);
    const [file, source, again, plain] = ["a.prw", "a.prs", "b.prw", "c.prs"].map(name => join(at, name));
    const said = await works(["replay", game, "--simulation", id, "-o", file, "--source", source, ...flags]);
    assert.equal(said.match(/compiling Purr code/g).length, 1, "the check is a step of its own");
    const files = sourceFiles(read(source));
    assert.deepEqual([...files.keys()], ["game/game/add.c", "game/game/art/other.txt", "game/game/art/picture.txt", "game/game/game.purr", "game/game/purr.packages",
        "game/game/rules.txt", "game/game/tune.tweaks", "game/kept/deep/outside.txt", "game/kept/rules.h", "package3/purr.packages", "package3/shared.purr", "source"],
        "all it's made of, with nothing no code names and no other system's library");
    assert.equal(header(files), `purr source 1\npurr\t${/^purr (\S+)/m.exec(await works(["--version"]))[1]}\nsimulation\t${id}\nfolder\tgame/game/\n`
        + `library\t${createHash("sha256").update(linux).digest("hex")}\tpackage3/lib/libother.so\ndev\ndefine\tFASTER\n`);
    ours(files);
    await works(["replay", game, "--simulation", id, "--source", plain, ...flags]);
    assert.deepEqual(read(plain), read(source), "without -o it's the same, alone");

    // Built of the source with the game gone, and by whichever folder that's in
    renameSync(game, join(at, "gone"));
    renameSync(join(at, "kept"), join(at, "gone too"));
    await works(["replay", "a.prs", "-o", again], { cwd: at });
    assert.deepEqual(read(again), read(file), "the same file, byte for byte");
    assert(runs(read(again), id));

    // Another purr's source: the file it builds plays the matches of the build the source is of, and no others
    const other = "ab".repeat(32), older = join(at, "older.prs");
    writeFileSync(older, sourceOf(new Map(files).set("source", header(files).replace(id, other).replace(/^purr\t.*$/m, "purr\t0.1.0"))));
    await works(["replay", older, "-o", again]);
    assert.deepEqual([runs(read(again), other), runs(read(again), id)], [true, false]);

    // Its folder is a game: the same one but for the other system's library, which isn't there
    const open = join(at, "open");
    assert.match(await works(["replay", source, "--unpack", open]), new RegExp(`unpacked the game of simulation ${id}, built with purr \\S+, in `));
    assert.equal(readFileSync(join(open, "game", "game", "purr.packages"), "utf8"), "box3d\ngeometry\n../../package3\n", "every package it was built with, in their order");
    assert.equal(readFileSync(join(open, "package3", "purr.packages"), "utf8"), "package Shared\ngeometry\n");
    assert.equal(readFileSync(join(open, "source"), "utf8"), header(files));
    put(open, { "package3/lib/libother.so": linux });
    assert.equal(await simulation([join(open, "game", "game"), ...flags]), id);
    await fails(["replay", source, "--unpack", open], /isn't an empty folder\. Name one that is, or that isn't there yet/);
    return files;
}

async function unity() {
    const project = join(root, "unity"), source = join(root, "unity.prs"), how = { cwd: project }, game = ["Assets", "--assets", "Assets"];
    cpSync(join(here, "unity_identities", "project"), project, { recursive: true });
    put(project, { "ProjectSettings/ProjectVersion.txt": "m_EditorVersion: 6000.6.3f1\n",
        "Library/Purr/csharp/Units.purr.map": `host\tunity\n1\t${project.replaceAll("\\", "/")}/Packages/com.game.units/Runtime/Turret.cs\t4\t1\n2\tAssets/Scripts/Health.cs\t5\t1\n` });
    const id = await simulation(game, how);
    await works(["replay", ...game, "--simulation", id, "--source", source], how);
    const files = sourceFiles(read(source)), names = [...files.keys()];
    ours(files);
    assert.equal(files.get("game/Library/Purr/csharp/Units.purr.map").toString(), "host\tunity\n1\tTurret.cs\t4\t1\n2\tAssets/Scripts/Health.cs\t5\t1\n");
    assert(names.every(name => /(\.purr|\.purr\.map|^source)$/.test(name)), `its code as Purr, and nothing of Unity's: ${names}`);
    for (const path of ["Assets/Level.unity", "Assets/Enemy.prefab", "Library/Purr/csharp/Assembly-CSharp.purr"]) assert(header(files).includes(`\t${path}\n`), `it has ${path}`);
    rmSync(project, { recursive: true });
    await works(["replay", source, "-o", join(root, "unity.prw")]);
    assert(runs(read(join(root, "unity.prw")), id, 16));
}

// An asset from an address is the source's own copy: the address may say something else by then, or nothing
async function fetched() {
    let text = "AS_IT_WAS", asked = 0;
    const site = createServer((_, response) => { asked++; response.end(text); });
    await new Promise(done => site.listen(0, "127.0.0.1", done));
    try {
        const game = put(join(root, "fetched"), { "game.purr": `asset string rules = "http://127.0.0.1:${site.address().port}/rules.txt";\nscene Main { }
singleton State { int score; }\nsystem Tick(mut State state) { state.score += rules.length; }\n` }), source = join(root, "fetched.prs"), file = join(root, "fetched.prw");
        const id = await simulation([game]);
        await works(["replay", game, "--simulation", id, "--source", source]);
        text = "AND_AS_IT_IS_NOW";
        rmSync(game, { recursive: true });
        const before = asked;
        await works(["replay", source, "-o", file]);
        assert(read(file).includes("AS_IT_WAS") && !read(file).includes(text));
        assert.equal(asked, before, "nothing was fetched");
    } finally {
        site.closeAllConnections();
        site.close();
    }
}

// Compiled twice in one command, as a source is: nothing the first left is read by the second. What build code made is
// kept between the two, and copied_causes numbers the code of functions written into their callers.
async function twice() {
    const tests = join(here, "..", "..", "tests", "e2e");
    await Promise.all(["build_code", "copied_causes"].flatMap(name => [1, 2, 3].map(async n => {
        const game = put(join(root, `${name}${n}`), { "game.purr": read(join(tests, `${name}.purr`)) });
        if (name === "build_code") cpSync(join(tests, "assets"), join(game, "assets"), { recursive: true });
        await works(["replay", game, "--simulation", await simulation([game]), "--source", `${game}.prs`]);
    })));
}

async function broken(files) {
    const folder = put(join(root, "broken"), {}), file = join(folder, "x.prw"), escaped = join(root, "escaped.txt");
    const said = header(files), good = sourceOf(files), with_ = more => sourceOf(new Map([...files, ...more])), told = text => with_([["source", text]]);
    const cases = {
        empty: "", text: "not a source", short: good.subarray(0, good.length - 1), long: Buffer.concat([good, Buffer.from("x")]),
        "no header": sourceOf([...files].filter(([name]) => name !== "source")), "no game": told(said.replace(/^folder.*\n/m, "")), "no simulation": told(said.replace(/^simulation.*\n/m, "")),
        "an odd line": told(`${said}surprise\tyes\n`), "an odd symbol": told(`${said}define\t1 + 1\n`), "a text that isn't there": told(`${said}at\tgame/\ntext\ttexts/0.purr\t\tScene.unity\n`),
        "out of its folder": with_([["../escaped.txt", "x"]]), "deeper out": with_([["game/../../escaped.txt", "x"]]), "from the root": with_([[escaped.replaceAll("\\", "/"), "x"]]),
        "a game outside": told(said.replace(/^folder.*$/m, "folder\t../game")), "a library outside": told(`${said}library\t${none}\t../escaped.txt\n`),
    };
    for (const [name, bytes] of Object.entries(cases)) {
        const source = join(folder, `${name}.prs`);
        writeFileSync(source, bytes);
        writeFileSync(file, "another game's");
        for (const to of [["-o", file], ["--unpack", join(folder, `${name} open`)]]) await fails(["replay", source, ...to], /isn't a source `purr replay --source` wrote, or it's cut short/);
        assert(!existsSync(escaped), name);
    }
    writeFileSync(join(folder, "newer.prs"), told(said.replace("purr source 1", "purr source 2")));
    await fails(["replay", join(folder, "newer.prs"), "-o", file], /newer\.prs was made by a newer Cheetah\. Update Cheetah and try again/);
}

async function refused(files) {
    // The file for watching is there where its source can't be: purr register sends it alone
    const game = put(join(root, "alone"), { "game.purr": "scene Main { }\nsingleton State { int score; }\nsystem Tick(mut State state) { state.score++; }\n", "taken": "a file" });
    const id = await simulation([game]), file = join(root, "alone.prw"), source = join(root, "kept.prs");
    await fails(["replay", game, "--simulation", id, "-o", file, "--source", join(game, "taken", "x.prs")], /can't write .*x\.prs/);
    assert(existsSync(file));
    writeFileSync(source, "another game's");
    await fails(["replay", game, "--simulation", none, "--source", source], /so nothing was written/);
    assert(!existsSync(source), "a build that failed leaves no older source to upload");

    writeFileSync(source, sourceOf(files));
    for (const [args, says] of [[[source], /needs a replay file to build, like `purr replay .*kept\.prs -o replay\.prw`, or a folder to unpack into/],
        [[source, "-o", file, "--unpack", "x"], /needs a replay file to build/], [[source, "-o", file, "--simulation", id], /only -o or --unpack/],
        [[source, "-o", file, "--define", "FASTER"], /only -o or --unpack/], [[game, "--unpack", "x"], /--unpack takes a source `purr replay --source` wrote/],
        [[game, "--simulation", id], /a file to write/], [[game, "--simulation", id, "--source"], /--source needs a value/], [[source, "--unpack"], /--unpack needs a value/]]) await fails(["replay", ...args], says, 2);
}

try {
    const [files] = await Promise.all([whole(), unity(), fetched(), twice()]);
    await Promise.all([broken(files), refused(files)]);
    assert.deepEqual(readdirSync(root).filter(name => name.startsWith("none")), []);
    console.log("purr replay --source: the same file from the source alone");
} finally {
    rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
