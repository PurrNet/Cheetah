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

// What the state changed by on the tick it ran last, by the schema's names: {"State": {score: 9}}, null for one that's gone
function stated(file) {
    const memory = () => Buffer.from(file.memory.buffer), json = file.purr_replay_schema() >>> 0;
    const { types } = JSON.parse(memory().toString("utf8", json + 4, json + 4 + memory().readUInt32LE(json)));
    const at = file.purr_replay_state() >>> 0, m = memory(), end = at + 8 + m.readUInt32LE(at), out = {};
    const reads = { bool: o => !!m[o], u8: o => m[o], i32: o => m.readInt32LE(o), u32: o => m.readUInt32LE(o), f32: o => m.readFloatLE(o), player: o => m.readUInt32LE(o),
        entity: o => m.readBigUInt64LE(o) > 0n };
    for (let p = at + 8; p < end;) {
        const type = types[m.readUInt32LE(p)], row = p + 32;
        out[type.name] = m.readUInt32LE(p + 8) ? null : Object.fromEntries(type.columns.map(c => {
            const v = reads[c.type](row + c.offset);
            return [c.name, c.values?.[v] ?? v];
        }));
        if (type.managed.length && out[type.name]) out[type.name].text = m.toString("latin1", row + type.rowSize, row + m.readUInt32LE(p + 12));
        p = row + ((m.readUInt32LE(p + 12) + 7) & ~7);
    }
    return out;
}

// The file with a match played by hand in it, of the one player: what it's told is JSON
function byHand(bytes) {
    const { wasm, pack } = parts(bytes);
    const file = new WebAssembly.Instance(new WebAssembly.Module(wasm), { wasi_snapshot_preview1: new Proxy({}, { get: () => () => { throw new Error("no host"); } }) }).exports;
    const read = at => { const m = Buffer.from(file.memory.buffer); return m.toString("utf8", (at >>>= 0) + 4, at + 4 + m.readUInt32LE(at)); };
    const did = at => { assert(at, read(file.purr_play_error())); return at >>> 0; };
    const at = did(file.purr_play_begin(37, pack.length));
    pack.copy(Buffer.from(file.memory.buffer), at + 64);
    did(file.purr_play_open());
    did(file.purr_play_seat(0, 1));
    return { file, schema: JSON.parse(read(file.purr_play_schema())), types: JSON.parse(read(file.purr_replay_schema())).types,
        tell(input) { const said = Buffer.from(JSON.stringify(input)), to = did(file.purr_play_text(said.length)); said.copy(Buffer.from(file.memory.buffer), to); did(file.purr_play_input(0)); },
        /** Runs a tick: its poses and its shapes, as {place, turn, size, kind} each */
        tick() {
            const at = did(file.purr_play_tick()), m = Buffer.from(file.memory.buffer), floats = (o, n) => Array.from({ length: n }, (_, i) => m.readFloatLE(o + i * 4));
            const row = o => ({ place: floats(o + 16, 3), turn: floats(o + 28, 4), size: floats(o + 44, 3), kind: m.readUInt32LE(o + 56) }), poses = at + 32 + 64 * 256;
            return { poses: Array.from({ length: m.readUInt16LE(at + 8) }, (_, i) => row(poses + i * 64)),
                shapes: Array.from({ length: m.readUInt16LE(at + 12) }, (_, i) => row(poses + (4096 * 64) + i * 80)) };
        } };
}

const near = (got, want, what) => {
    assert.equal(got.length, want.length, what);
    got.forEach((v, i) => assert(Math.abs(v - want[i]) < 1e-4, `${what}: ${got} is not ${want}`));
};
// `v` turned by `q`
const turned = ([x, y, z, w], v) => {
    const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]], t = cross([x, y, z], v).map(n => n * 2), u = cross([x, y, z], t);
    return v.map((n, i) => n + w * t[i] + u[i]);
};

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
    const plays = ["begin", "command", "error", "input", "open", "row", "schema", "seat", "state", "text", "tick"].map(name => `purr_play_${name}`);
    assert.deepEqual(exported(one.bytes), ["memory", ...plays, "purr_replay_begin", "purr_replay_next", "purr_replay_rate",
        "purr_replay_schema", "purr_replay_state", "purr_replay_verify"]);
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

    // It says what the match's state is: all of it on the first tick, then what changed. Asking changes nothing in the match
    const states = game("states", `enum Mode { Idle, Run }
input Controls { byte move; }
component Runner { int health = 100; Mode mode; string title; }
component Tired { }
singleton Quiet { int never; }
local singleton Mine { int hidden; }
event(EarlySpawned) Setup(with Main) { Spawn(Transform, Runner { title = "The one" }); }
[After(Tick)] system Tire(State state, mut Runner runner) {
    if (state.score == 18) { runner.mode = Mode.Run; runner.title = "Another"; this.Add(Tired); }
    if (state.score == 36) this.Destroy();
}`);
    const statesId = await built(states, "unity", "--release"), seen = await replay(states, statesId);
    assert.equal(seen.code, 0, seen.said);
    const match = () => given(seen.bytes, statesId, [opened, row(1), row(2), row(3), row(4)], 5), asked = match(), said = [];
    while (asked.purr_replay_next() >>> 0 > 3) said.push(stated(asked));
    assert.deepEqual(Object.keys(said[0]).sort(), ["Controls", "Main", "Quiet", "Runner", "State"], "what only this machine has is none of the match's");
    assert.deepEqual([said[0].State.score, said[0].Runner.health, said[0].Runner.mode], [9, 100, "Idle"]);
    assert(said[0].Runner.text.includes("The one"));
    assert.deepEqual([said[1].State.score, said[1].Runner.mode, said[1].Runner.text.includes("Another"), Object.keys(said[1]).sort()],
        [18, "Run", true, ["Runner", "State", "Tired"]]);
    assert.deepEqual(said[2], { State: { score: 27, cheated: 0 } }, "nothing else changed");
    assert.deepEqual([said[3].Runner, said[3].Tired, said[4]], [null, null, { State: { score: 45, cheated: 0 } }]);
    const hashes = file => { const at = file.purr_replay_verify() >>> 0; return Buffer.from(file.memory.buffer).subarray(at, at + 16 + 5 * 8).toString("hex"); };
    const quiet = match(), frames = [];
    for (let at; (at = quiet.purr_replay_next() >>> 0) > 3;) frames.push(Buffer.from(quiet.memory.buffer).subarray(at, at + 8).toString("hex"));
    const loud = match();
    for (const hash of frames) {
        const at = loud.purr_replay_next() >>> 0;
        stated(loud);
        assert.equal(Buffer.from(loud.memory.buffer).subarray(at, at + 8).toString("hex"), hash);
    }
    assert(hashes(match()).includes(frames[4]), "...and verification comes to the same");

    // An object that two places have (compiler/src/objects.h) is said at each as the value it is, under the names it would
    // have if each had its own
    const objects = game("objects", `struct Row { int n; string name; List<int> marks; }
struct Size { int wide; }
singleton Held { Row one; Row two; List<int> first; List<int> second; List<Row> rows; Size size; }
component Point { Row row; List<Row> all; }
event(EarlySpawned) Setup(with Main, mut Held held) {
    held.one.name = "The row";
    held.two = held.one;
    held.first = [3];
    held.second = held.first;
    held.rows.Add(held.two);
    mut var p = Point { row = Row { n = 5, name = "Mine" } };
    p.all.Add(p.row);
    p.all.Add(held.one);
    Spawn(p);
}
[After(Tick)] system Change(State state, mut Held held) {
    if (state.score != 18) return;
    held.one.n = 7;
    held.one.marks.Add(9);
    held.second.Add(4);
}
// plain values: Size`);
    const objectsId = await built(objects, "unity", "--release"), shared = await replay(objects, objectsId);
    assert.equal(shared.code, 0, shared.said);
    const holds = given(shared.bytes, objectsId, [opened, row(1), row(2), row(3), row(4)], 5), told = [];
    while (holds.purr_replay_next() >>> 0 > 3) told.push(stated(holds));
    const { text: atFirst, ...first } = told[0].Held, { text: later, ...changed } = told[1].Held;
    assert.deepEqual([first, changed], [{ "one.n": 0, "two.n": 0, "size.wide": 0 }, { "one.n": 7, "two.n": 7, "size.wide": 0 }]);
    // Each tagged value after its size: what one and two have, the two lists and the list of rows
    const size = n => String.fromCharCode(n, 0, 0, 0), text = s => `\x07${String.fromCharCode(s.length)}${s}`, value = s => size(s.length) + s;
    const list = (...items) => `\x08${String.fromCharCode(items.length)}${items.join("")}`, number = n => `\x03${String.fromCharCode(n * 2)}`;
    const said = (n, name, ...marks) => `\x0b\x03${text("n")}${number(n)}${text("name")}${text(name)}${text("marks")}${list(...marks)}`;
    const own = (name, ...marks) => value(text(name)) + value(list(...marks)), three = number(3), nine = number(9);
    assert.equal(atFirst, own("The row") + own("The row") + value(list(three)).repeat(2) + value(list(said(0, "The row"))));
    assert.equal(later, own("The row", nine) + own("The row", nine) + value(list(three, number(4))).repeat(2) + value(list(said(7, "The row", nine))));
    assert.deepEqual([told[0].Point, told[1].Point], [[0], [7, nine]].map(([n, ...marks]) =>
        ({ "row.n": 5, text: own("Mine") + value(list(said(5, "Mine"), said(n, "The row", ...marks))) })));

    // What a player sees through is an input beside the game's own, once their program has said one, and never one of the
    // game's own fields; of a game that takes no input too
    const camera = { position: [1.5, 2, -3.25], angles: [0, 90, 0], fieldOfView: 60, aspect: 1.5, nearClipPlane: 0.3, farClipPlane: 1000 };
    for (const [folder, own] of [[states, ["Controls"]], [plain, []]]) {
        const id = await built(folder, "web", "--release"), file = await replay(folder, id);
        assert.equal(file.code, 0, file.said);
        const hand = byHand(file.bytes);
        assert.deepEqual(hand.types.filter(t => t.kind === "input").map(t => [t.name, t.camera ?? false]), [...own.map(n => [n, false]), ["PurrPlayerCamera", true]]);
        hand.tick();
        assert.equal(stated(hand.file).PurrPlayerCamera, undefined, "nobody has said a camera");
        hand.tell({ camera });
        hand.tick();
        const { PurrPlayerCamera: seen, ...rest } = stated(hand.file);
        near([seen["position.x"], seen["position.y"], seen["position.z"]], camera.position, "its place");
        near(turned(["x", "y", "z", "w"].map(n => seen[`rotation.${n}`]), [0, 0, 1]), [1, 0, 0], "a quarter turn right, of one looking along +z");
        near([seen.fieldOfView, seen.aspect, seen.nearClipPlane, seen.farClipPlane], [60, 1.5, 0.3, 1000], "its lens");
        assert.equal(seen.orthographic, false);
        assert(!Object.keys(rest).includes("Controls"), "the game's own input is as it was");
        hand.tick();
        assert.equal(stated(hand.file).PurrPlayerCamera, undefined, "it's said again where it changes");
    }

    // Several inputs are one, each field under the name of its own
    const several = game("several", `enum Wield : byte { Bow, Axe }
input Walk { float2 way; bool jump; }
input Fight { Wield wield; int? target; }
component Fighter { int aimed; }
event(PlayerJoined joined) Come() { Spawn(Fighter, Owner { player = joined.player }); }
system Aim(with Owner, Walk walk, Fight fight, mut Fighter fighter) { if (walk.jump && fight.wield == Wield.Axe) fighter.aimed = fight.target ?? 0; }`);
    const severalId = await built(several, "web", "--release"), both = await replay(several, severalId);
    assert.equal(both.code, 0, both.said);
    const two = byHand(both.bytes);
    assert.deepEqual(two.schema.input.slice(0, 2).map(f => [f.name, f.fields.map(i => i.name)]), [["Walk", ["way", "jump"]], ["Fight", ["wield", "target"]]]);
    two.tick();
    two.tell({ Walk: { way: [0.5, -1], jump: true }, Fight: { wield: "Axe", target: 7 }, camera });
    two.tick();
    const { Inputs: sent, Fighter: fighter, PurrPlayerCamera: from } = stated(two.file);
    assert.deepEqual(sent, { "Walk.way.x": 0.5, "Walk.way.y": -1, "Walk.jump": true, "Fight.wield": "Axe", "Fight.target.value": 7, "Fight.target.hasValue": true });
    assert.equal(fighter.aimed, 7);
    near([from["position.x"], from["position.y"], from["position.z"]], camera.position, "the camera beside them");

    // The same place in each engine's own world, in the axes and the units of a recording: what's ahead of a player and on
    // their right is so in it, and a crate and a capsule stand as they stood
    const worlds = {
        Unity: ["", [2, 1, 5], [1, 2, 3], [0, 0, 0, 1], [1.5, 2, 1], [0, 0, 0]],
        Godot: ["rightHanded = true;", [2, 1, -5], [1, 2, 3], [0, 0, 0, 1], [1.5, 2, -1], [0, 180, 0]],
        Unreal: ["zUp = true; meter = 100;", [500, 200, 100], [300, 100, 200], [Math.SQRT1_2, 0, 0, Math.SQRT1_2], [1, 1.5, 2], [0, 0, 0]],
    };
    await Promise.all(Object.entries(worlds).map(async ([name, [settings, at, size, up, eye, angles]]) => {
        const big = name === "Unreal" ? 100 : 1, folder = join(root, `world-${name}`);
        mkdirSync(folder);
        writeFileSync(join(folder, "purr.packages"), "box3d\n");
        writeFileSync(join(folder, "game.purr"), `using Box3D;
settings { maxPlayers = 2; title = "World"; appId = "tests.world"; ${settings} }
scene Main { }
event(EarlySpawned) Setup(with Main)
{
    Spawn(Body { type = BodyType.Static, position = float3(${at}) }, Box { size = float3(${size}) });
    Spawn(Body { type = BodyType.Static }, Capsule { radius = ${0.5 * big}, height = ${2 * big}, rotation = quaternion(${up}) });
}
`);
        const id = await built(folder, "web", "--release"), file = await replay(folder, id);
        assert.equal(file.code, 0, file.said);
        const hand = byHand(file.bytes);
        hand.tell({ camera: { ...camera, position: eye, angles } });
        const { poses, shapes } = hand.tick(), said = stated(hand.file).PurrPlayerCamera, turn = ["x", "y", "z", "w"].map(n => said[`rotation.${n}`]);
        const box = shapes.find(s => s.kind === 1), pill = shapes.find(s => s.kind === 3), crate = poses.find(p => p.place.some(v => v));
        near(crate.place, [2, 1, 5], `${name}'s crate`);
        near(box.size, [1, 2, 3], `${name}'s crate's size`);
        near([...pill.size, ...turned(pill.turn, [0, 1, 0]).map(Math.abs)], [0.5, 2, 0, 0, 1, 0], `${name}'s capsule stands`);
        near(["x", "y", "z"].map(n => said[`position.${n}`]), [1.5, 2, 1], `${name}'s camera's place`);
        near([...turned(turn, [0, 0, 1]), ...turned(turn, [0, 1, 0])], [0, 0, 1, 0, 1, 0], `${name}'s camera looks ahead, up its up`);
        assert.deepEqual(hand.schema.world, { meter: big, zUp: name === "Unreal", rightHanded: name === "Godot", yDown: false });
    }));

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
