// purr replay: the file a Consensus match is watched with is of the very simulation each host's build is of (purr
// unity's for a desktop, a page and a dev build, purr web's), the same bytes whichever it was asked for, with the
// match's own code and assets alone in it, and no file at all where it can't be. Of a game that marks its match's result,
// the file says it. With a real installation, whose web target it compiles for.
// node compiler/cli/tests/replay_test.mjs <an installed purr> <a folder to work in>
import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import assert from "node:assert/strict";

const purr = resolve(process.argv[2]), work = resolve(process.argv[3]);
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "case-"));
const secret = "NOTHING_OF_THIS_GOES_OUT", rules = "THE_RULES", picture = "ONLY_A_VIEW_READS_THIS";

function run(args) {
    return new Promise((done, refuse) => {
        const child = spawn(purr, args, { cwd: root, windowsHide: true, env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" } });
        let said = "";
        for (const stream of [child.stdout, child.stderr]) stream.on("data", text => { said += text; });
        child.on("error", refuse).on("close", code => done({ code, said }));
    });
}

function game(name, more = "", packages = "") {
    const folder = join(root, name);
    mkdirSync(folder);
    writeFileSync(join(folder, "game.purr"), `// ${secret}
settings { tickRate = 60; maxPlayers = 4; title = "${secret}"; appId = "tests.replay"; }
asset string rules = "rules.txt";
asset string picture = "picture.txt";
singleton State { int score; int cheated; }
scene Main { }
system Tick(mut State state) { state.score += rules.length; Debug.Log("tick"); }
dev system Cheat(mut State state) { state.cheated++; }
view Show() { Debug.Assert(picture.length > 0); }
${more}`);
    writeFileSync(join(folder, "rules.txt"), rules);
    writeFileSync(join(folder, "picture.txt"), picture);
    if (packages) writeFileSync(join(folder, "purr.packages"), packages);
    return folder;
}

// Builds the game as a host does, and says which simulation that is
async function built(folder, host, ...flags) {
    const out = mkdtempSync(join(root, "built-"));
    const { code, said } = await run([host, folder, "-o", out, ...flags]);
    assert.equal(code, 0, said);
    const id = host === "web" ? /^ {4}simulation: "([0-9a-f]{64})",$/m.exec(readFileSync(join(out, "game.js"), "utf8"))?.[1]
        : readFileSync(join(out, "player.simulation"), "utf8").split("\n")[0];
    assert.match(id ?? "", /^[0-9a-f]{64}$/);
    return id;
}

let files = 0;
async function replay(folder, id, ...flags) {
    const file = join(root, "out", `${files++}.prw`);
    const { code, said } = await run(["replay", folder, "--simulation", id, "-o", file, ...flags]);
    return { code, said, bytes: existsSync(file) ? readFileSync(file) : null };
}

function parts(bytes) {
    assert.equal(bytes.toString("latin1", 0, 4), "PRW1");
    const wasm = bytes.subarray(12, 12 + bytes.readUInt32LE(4)), pack = bytes.subarray(12 + wasm.length);
    assert.equal(pack.length, bytes.readUInt32LE(8));
    return { wasm, pack };
}

const exported = bytes => WebAssembly.Module.exports(new WebAssembly.Module(parts(bytes).wasm)).map(e => e.name).sort();

// The file with a match given to it: a room of two, and nothing of a host
function given(bytes, id, rows, ticks) {
    const { wasm, pack } = parts(bytes), decisions = Buffer.concat(rows);
    const imports = { wasi_snapshot_preview1: new Proxy({}, { get: () => () => { throw new Error("no host"); } }) };
    const file = new WebAssembly.Instance(new WebAssembly.Module(wasm), imports).exports;
    const at = file.purr_replay_begin(ticks, 2, 37, 4, decisions.length, pack.length) >>> 0;
    assert(at);
    new Uint8Array(file.memory.buffer, at).set(Buffer.concat([Buffer.from(id, "hex"), createHash("sha256").update(decisions).digest(), decisions, pack]));
    return file;
}

// How many ticks it runs, one after another, and what it ends on
function played(file) {
    let count = 0, end;
    while ((end = file.purr_replay_next() >>> 0) > 3) count++;
    return [count, end];
}

// The result it has now
function result(file) {
    const at = file.purr_replay_result() >>> 0, memory = Buffer.from(file.memory.buffer);
    return at && memory.toString("utf8", at + 4, at + 4 + memory.readUInt32LE(at));
}

try {
    const plain = game("plain");
    const [desktop, page, web, dev, webDev, webDebug] = [await built(plain, "unity", "--release"), await built(plain, "unity", "--release", "--web"),
        await built(plain, "web", "--distribution"), await built(plain, "unity", "--release", "--dev"), await built(plain, "web", "--release", "--dev"),
        await built(plain, "web", "--dev")];
    assert.deepEqual([page, web], [desktop, desktop], "every host's build is one simulation");
    assert.deepEqual([webDev, webDebug], [dev, dev], "...and a dev build another");
    assert.notEqual(dev, desktop);

    const one = await replay(plain, desktop);
    assert.equal(one.code, 0, one.said);
    const { pack } = parts(one.bytes);
    assert.deepEqual(exported(one.bytes), ["memory", "purr_replay_begin", "purr_replay_next", "purr_replay_rate", "purr_replay_verify"]);
    assert(pack.includes(rules), "the match's own asset is in it");
    for (const text of [secret, picture, "picture.txt", ".purr", root, root.replaceAll("\\", "/")]) assert(!one.bytes.includes(text), `it has ${text}`);
    assert.deepEqual((await replay(plain, desktop)).bytes, one.bytes, "asked again, it is the same file");
    const cheats = await replay(plain, dev, "--dev");
    assert.equal(cheats.code, 0, cheats.said);
    assert.notDeepEqual(cheats.bytes, one.bytes);

    // The file runs a match: whole, and up to where its players changed the code, which it says apart from bad inputs
    const row = (tick, ...said) => Buffer.from([tick, 0, 1, said.length ? 1 : 0, ...said]);
    const opened = Buffer.from([0, 1, 0, 0, 1, 0]), another = tick => row(tick, 0, 1, 34, 0xff, 0xfe, ...Buffer.alloc(32, 7));
    assert.deepEqual(played(given(one.bytes, desktop, [opened, row(1), row(2), row(3), row(4)], 5)), [5, 1]);
    assert.deepEqual(played(given(one.bytes, desktop, [opened, row(1), another(2), row(3), row(4)], 5)), [3, 3], "the code changed after tick 2");
    assert.deepEqual(played(given(one.bytes, desktop, [opened, row(1), row(2), row(9), row(4)], 5)), [3, 0]);

    // One that marks what its match comes to says it, the finishing tick's own changes in it
    const marked = game("marked", `struct Outcome { PlayerID winner; int score; string said = "a \\"tie\\""; }
singleton Ending { [MatchResult] Outcome outcome; }
event(PlayerJoined joined) First(mut Ending ending) { ending.outcome.winner = joined.player; }
[After(Tick)] system End(mut Ending ending, State state) { if (state.score >= 27) Scene.Finish(); ending.outcome.score = state.score; }`);
    const markedId = await built(marked, "unity", "--release"), told = await replay(marked, markedId);
    assert.equal(told.code, 0, told.said);
    assert.deepEqual(exported(told.bytes), [...exported(one.bytes), "purr_replay_result"].sort());
    const whole = given(told.bytes, markedId, [opened, row(1), row(2), row(3), row(4)], 5), won = '{"winner":["$player",1],"score":27,"said":"a \\"tie\\""}';
    assert.equal(result(whole), 0, "it has no result before it has run");
    assert.deepEqual([...played(whole), result(whole)], [3, 2, won], "it finished in the third tick");
    const checked = given(told.bytes, markedId, [opened, row(1), row(2), row(3), row(4)], 5), out = checked.purr_replay_verify() >>> 0;
    assert.deepEqual([...new Uint32Array(checked.memory.buffer, out, 2), result(checked)], [3, 1, won]);
    const short = given(told.bytes, markedId, [opened, row(1)], 2);
    assert.deepEqual([...played(short), result(short)], [2, 1, won.replace("27", "18")], "one that never finished has what it had come to");
    const changed = given(told.bytes, markedId, [opened, another(1), row(2)], 3);
    assert.deepEqual([...played(changed), result(changed)], [2, 3, 0], "one whose code was changed goes on in another build");

    // Another simulation's: nothing to upload, and what to do
    const other = await replay(plain, desktop, "--dev");
    assert.equal(other.code, 1);
    assert.equal(other.bytes, null);
    assert.match(other.said, new RegExp(`is simulation ${dev}, not ${desktop}, so no replay file was written\\. Build the game again`));

    // A game with a package's C, and one that doesn't compile
    const solid = game("solid", "", "box3d\n");
    writeFileSync(join(solid, "crates.purr"), `using Box3D;
struct Fell { float3 at; int landed; }
singleton Ending { [MatchResult] Fell fell; }
component Crate { }
event(EarlySpawned) Setup(with Main)
{
    Spawn(Body { type = BodyType.Static }, Box { size = float3(60, 1, 60) });
    Spawn(Body { position = float3(0, 3, 0) }, Box { size = float3(1, 1, 1) }, Crate);
}
[After(Tick)] system Fall(Body body, Crate crate, mut Ending ending) { ending.fell.at = body.position; if (body.position.y < 1.1) ending.fell.landed += 1; }
`);
    const solidId = await built(solid, "unity", "--release"), physics = await replay(solid, solidId);
    assert.equal(physics.code, 0, physics.said);
    const long = [opened, ...Array.from({ length: 119 }, (_, i) => row(i + 1))], fallen = given(physics.bytes, solidId, long, 120);
    assert.deepEqual(played(fallen), [120, 1], "a match with physics runs to its end");
    const { at: [, height], landed } = JSON.parse(result(fallen));
    assert(height > 0.9 && height < 1.1 && landed > 60, `the crate lies on the ground: ${result(fallen)}`);
    const again = given(physics.bytes, solidId, long, 120);
    assert(again.purr_replay_verify());
    assert.equal(result(again), result(fallen), "...and lies there again");
    const old = join(root, "old.prw");
    writeFileSync(old, "another game's");
    writeFileSync(join(plain, "more.purr"), "system Broken() { nothing(); }\n");
    const broken = await run(["replay", plain, "--simulation", desktop, "-o", old]);
    assert.equal(broken.code, 1);
    assert.match(broken.said, /more\.purr:1:\d+: error/);
    assert(!existsSync(old), "a build that failed leaves no older file to upload");

    for (const [args, says] of [[["-o", "x.prw"], /replay needs the built game's simulation/], [["--simulation", "abc", "-o", "x.prw"], /64 hex digits/],
        [["--simulation", desktop], /a file to write/], [["--simulation", desktop, "-o", "x.prw", "--release"], /replay doesn't take '--release'/],
        [["--simulation"], /--simulation needs a value/]]) {
        const refused = await run(["replay", plain, ...args]);
        assert.equal(refused.code, 2, refused.said);
        assert.match(refused.said, says);
    }
    console.log(`purr replay: ${one.bytes.length} bytes, the same for every host`);
} finally {
    rmSync(root, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
