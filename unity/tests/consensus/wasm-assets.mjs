// From the Framework root, using an installed CLI and a local website checkout:
// node unity/tests/consensus/wasm-assets.mjs --purr <bin/purr> --site <website> --work build/wasm-assets
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { parseArgs } from "node:util";

const { values } = parseArgs({ options: {
    purr: { type: "string" }, site: { type: "string" }, work: { type: "string" },
    container: { type: "boolean" }, hour: { type: "boolean" },
    arena: { type: "boolean" }, ticks: { type: "string" },
} });
assert.ok(values.purr && values.site && values.work, "Supply --purr, --site and --work");
const purr = resolve(values.purr), work = resolve(values.work), site = resolve(values.site);
process.chdir(site); // Its replay worker is started from the website's own folder
const { runWasm, createReplayWorker } = await import(pathToFileURL(resolve(site, "src/lib/server/consensus-wasm.mjs")));
const { replayMemoryBytes } = await import(pathToFileURL(resolve(site, "src/lib/server/consensus-wasm-format.mjs")));
const { readRecording, worldPoseAt } = await import(pathToFileURL(resolve(site, "static/recordings-viewer/purrrec.js")));
const start = values.container
    ? (await import(pathToFileURL(resolve(site, "scripts/consensus-container.mjs")))).startContainer : undefined;
const sha = bytes => createHash("sha256").update(bytes).digest("hex");
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "private-"));
const assets = join(root, "Assets");
const put = (file, text) => writeFileSync(join(assets, file), text);
const visual = "UNRELATED_PRESENTATION_06d0c365";
const secret = "PRIVATE_SOURCE_COMMENT_48b3a373";
const source = `// ${secret}
settings { tickRate = 60; maxPlayers = 4; title = "PRIVATE_TITLE"; appId = "tests.private.app"; }
asset string rules = "rules.txt";
asset string visual = "visual.txt";
singleton State { int score; int resumed; }
local singleton Hud { int localScore; }
scene Main { }
async void Resume(mut State state) {
    await Wait.Ticks(1);
    state.resumed++;
}
system Tick(mut State state) {
    Resume(state);
    Debug.Log("tick");
    state.score += rules.length;
    if (state.score >= 24) Scene.Finish();
}
view Show() { Debug.Assert(visual.length > 0); }
`;

function compile(out, build, refused = false) {
    const args = build ? ["replay", "Assets", "--simulation", build, "-o", join(out, "replay.prw")] : ["unity", "Assets", "--release", "-o", out];
    const result = spawnSync(purr, [...args, "--assets", "Assets"], {
        cwd: root, windowsHide: true, timeout: 240000, encoding: "utf8",
        env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "",
            PURR_CONSENSUS_PLAYER: undefined,
            PURR_CONSENSUS_PUBLISHER_TOKEN: undefined, DATABASE_URL: undefined, DATABASE_DIRECT_URL: undefined },
    });
    if (result.error) throw result.error;
    assert.equal(result.status, refused ? 1 : 0, result.stdout + result.stderr);
    if (refused) assert.match(result.stderr, /no replay file was written|error:/);
}

function refuses(build) {
    const out = mkdtempSync(join(root, "refused-"));
    compile(out, build, true);
    assert.deepEqual(readdirSync(out), [], "A refused build must leave nothing to publish");
}

function player(most = 4) {
    const out = mkdtempSync(join(root, "player-"));
    compile(out);
    const [build, seats, producer, ...rest] = readFileSync(join(out, "player.simulation"), "utf8").split("\n");
    assert.match(build, /^[0-9a-f]{64}$/);
    assert.notEqual(build, "0".repeat(64));
    assert.equal(seats, String(most));
    assert.equal(rest.length, 0);
    assert.ok(producer && producer === readFileSync(join(out, "made-by"), "utf8"));
    const full = readFileSync(join(out, "pack-1"));
    assert.ok(full.includes(readFileSync(join(assets, "visual.txt"))), "Player must include the current view asset");
    return build;
}

function replay(build, rules) {
    const out = mkdtempSync(join(root, "replay-"));
    compile(out, build);
    assert.deepEqual(readdirSync(out), ["replay.prw"]);
    const file = readFileSync(join(out, "replay.prw"));
    const wasm = file.subarray(12, 12 + file.readUInt32LE(4)), pack = file.subarray(12 + wasm.length);
    assert.ok(file.equals(bundle({ wasm, pack })));
    if (!rules) assert.equal(pack.length, 0);
    if (rules) {
        assert.equal(pack.readUInt32LE(12), 1, "Only the simulation asset should remain");
        assert.ok(pack.includes(rules));
    }
    // Inspect only this test's own compiler output. Execution belongs to the isolated worker.
    const module = new WebAssembly.Module(wasm);
    assert.deepEqual(WebAssembly.Module.exports(module).map(entry => entry.name).sort(),
        ["memory", "purr_play_begin", "purr_play_command", "purr_play_error", "purr_play_input", "purr_play_open",
            "purr_play_row", "purr_play_schema", "purr_play_seat", "purr_play_state", "purr_play_text", "purr_play_tick",
            "purr_replay_begin", "purr_replay_next", "purr_replay_rate",
            "purr_replay_schema", "purr_replay_state", "purr_replay_verify"]);
    for (const section of ["name", ".debug_info", ".debug_line", "sourceMappingURL"])
        assert.equal(WebAssembly.Module.customSections(module, section).length, 0, section);
    for (const marker of [secret, visual, "PRIVATE_TITLE", "tests.private.app", ".purr", "visual.txt", root, root.replaceAll("\\", "/")])
        assert.ok(!wasm.includes(marker) && !pack.includes(marker), "Unexpected private content: " + marker);
    return { build, wasm, pack };
}

function bundle({ wasm, pack }) {
    const header = Buffer.alloc(12);
    header.write("PRW1");
    header.writeUInt32LE(wasm.length, 4);
    header.writeUInt32LE(pack.length, 8);
    return Buffer.concat([header, wasm, pack]);
}

// Tick zero joins the creator. Input stays late for the four closed ticks.
// The 18-byte stream also exercises the pack's alignment after the final row.
const decisions = Buffer.from([0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0]);
function job(artifact) {
    const bytes = bundle(artifact);
    return { bundle: bytes, sha256: sha(bytes), capacity: 4, decisions,
        record: { protocol: 3, ticks: 4, seed: 37, players: 2, build: artifact.build, digest: sha(decisions) } };
}

// Exercise the real distribution compiler, permission-restricted worker and
// website reader together. The second player rejoins in the same interval.
async function recordingTrial() {
    put("PrivateFixture.purr", `
settings { tickRate = 60; maxPlayers = 4; }
asset string visual = "visual.txt";
scene Main { }
input Controls { byte move; }
component Runner { }
singleton Track { Entity child; int count; float seconds; }
event(EarlySpawned) Setup(with Main, mut Track track) {
    var root = Spawn(Transform, Runner, Owner { player = PlayerID(0) });
    track.child = Spawn(Transform { localPosition = float3(2, 1, -3) });
    track.child.SetParent(root);
}
system Move(Controls controls, mut Transform t, with Runner) {
    t.localPosition.x += float(controls.move);
}
system Race(Time time, mut Track track) {
    track.count++;
    track.seconds += time.dt;
    if (track.count == 122) track.child.Destroy();
    if (track.count == 125) Scene.Finish();
}
view Show() { Debug.Assert(visual.length > 0); }
`);
    const artifact = replay(player());
    const input = [0, 3, ...Array(12).fill(0)]; // Whole and not a difference, Controls and the embed's camera input.
    const bytes = [0, 2, 0, 0, 0, 1, 2, input.length, ...input, 0, 1, 2, 1, 1, 0, 1, 3, 0];
    for (let t = 2; t < 130; ++t) bytes.push(...(t < 128 ? [t] : [t | 128, 1]), 0, 3, 0);
    const rows = Buffer.from(bytes);
    const request = job(artifact);
    request.decisions = rows;
    request.record = { ...request.record, ticks: 130, digest: sha(rows) };
    const recordingId = "abcdef01".repeat(4);
    const reference = await runWasm(request);
    const captured = await runWasm({ ...request, recordingId }, { start });
    assert.deepEqual(captured.hashes, reference.hashes);
    assert.equal(captured.state.applied, 125);
    assert.equal(captured.state.finished, true);
    const file = captured.recording;
    assert.ok(file && !file.includes(visual));
    const rec = await readRecording(file);
    assert.equal(rec.checksumErrors, 0);
    assert.equal(rec.header.recordingId, recordingId);
    assert.equal(rec.header.labels.build, artifact.build);
    assert.equal(rec.header.tickRate, 60);
    assert.equal(rec.firstTick, 0);
    assert.equal(rec.lastTick, 124);
    assert.equal(rec.footer.chunks, 2);
    assert.equal(rec.footer.streams, rec.streams.size);
    assert.equal(rec.footer.entities, 4); // Two in the world, the scene and the match, whose components its singletons are
    assert.deepEqual(rec.players.map(p => [p.tick, p.player, p.event]),
        [[0, 1, "joined"], [0, 2, "joined"], [1, 2, "left"], [1, 2, "joined"]]);
    const root = [...rec.entities.values()].find(e => e.owner === 1);
    const child = [...rec.entities.values()].find(e => e.owner === null && e.transform !== undefined);
    assert.equal(rec.despawns.get(child.entity), 121);
    const data = sample => [...rec.data.values()].find(d => d.stream.sample === sample);
    assert.deepEqual(Buffer.from(data("cheetahHash").rows), reference.hashes);
    assert.equal(data("cheetahInput").value(119, "byte0"), 3);
    for (const reader of [rec, await readRecording(file, { lazy: true, sparse: true })]) {
        await reader.ensureTick(120);
        assert.deepEqual(worldPoseAt(reader, reader.data.get(root.transform), 120).position, [363, 0, 0]);
        assert.deepEqual(worldPoseAt(reader, reader.data.get(child.transform), 120).position, [365, 1, -3]);
        assert.equal(reader.checksumErrors, 0);
        // The game's own state, by its names, whichever chunk said it last
        const held = s => { const d = reader.data.get(s.id); return d.row(d.heldAt(120), reader.types); };
        const state = name => held([...reader.streams.values()].find(s => s.componentType === name));
        const track = state("Track");
        assert.deepEqual([track.child, track.count], [child.entity, 121]);
        assert.ok(Math.abs(track.seconds - 121 / 60) < 0.001);
        assert.equal(root.name, "Runner");
        assert.deepEqual(held([...reader.streams.values()].find(s => s.sample === "inputFields" && s.player === 1)), { move: 3 });
    }
    // A room opened at another rate than the game's is replayed at it: its ticks are longer, and its worlds others
    const at = rate => runWasm({ ...request, record: { ...request.record, rate }, recordingId }, { start });
    assert.deepEqual((await at(60)).hashes, reference.hashes);
    const slow = await at(30);
    assert.equal(slow.state.applied, 125);
    assert.notDeepEqual(slow.hashes, reference.hashes);
    assert.equal((await readRecording(slow.recording)).header.tickRate, 30);
    writeFileSync(join(work, "race.purrrec"), file);
    console.log(`Read back ${file.length} bytes, 125 matching hashes and two world transforms across two chunks.`);
}

// The last seat and the last input byte must both survive an isolated replay.
async function wideTrial() {
    const most = 64, fields = Array.from({ length: 37 }, (_, i) => "wide" + i);
    put("PrivateFixture.purr", `
settings { tickRate = 60; maxPlayers = ${most}; }
asset string visual = "visual.txt";
scene Main { }
input Controls { byte move; ${fields.map(name => `int ${name};`).join(" ")} }
component Runner { }
event(EarlySpawned) Setup(with Main) {
    for (var i = 0; i < ${most}; ++i) Spawn(Transform, Runner, Owner { player = PlayerID(i) });
}
system Move(Controls controls, mut Transform t, with Runner) {
    t.localPosition.x += float(controls.move) + float(controls.wide36 & 1);
}
view Show() { Debug.Assert(visual.length > 0); }
`);
    const artifact = replay(player(most));
    // The game declares 254 bytes at worst, including camera and delta overhead.
    const input = move => [move, ...fields.flatMap(() => [255, 255, 255, 255, 15]), ...Array(12).fill(0)];
    const row = last => {
        const bytes = [0, most];
        for (let p = 0; p < most; ++p) bytes.push(0, p);
        bytes.push(...Array(most / 8).fill(0)); // Nobody late, a bit a seat
        for (let p = 0; p < most; ++p) {
            const whole = input(p === most - 1 ? last : 3);
            bytes.push(whole.length + 1, 0, ...whole);
        }
        bytes.push(0, 1, 0, ...Array(most / 8).fill(255), 0);
        return Buffer.from(bytes);
    };
    const program = bundle(artifact);
    const request = decisions => ({
        bundle: program, sha256: sha(program), capacity: most, decisions,
        record: { protocol: 3, ticks: 2, seed: 37, players: most, build: artifact.build, digest: sha(decisions) },
    });
    const job = request(row(3)), recordingId = "fa".repeat(16);
    const one = await runWasm(job, { start }), other = await runWasm(request(row(4)), { start });
    assert.equal(one.state.applied, 2);
    assert.ok(!one.hashes.subarray(0, 8).equals(other.hashes.subarray(0, 8)), "The last seat's input must reach the match");
    const result = await runWasm({ ...job, recordingId }, { start });
    assert.deepEqual(result.hashes, one.hashes);
    const rec = await readRecording(result.recording);
    assert.equal(rec.checksumErrors, 0);
    assert.equal(rec.players.length, most);
    const inputs = [...rec.data.values()].filter(d => d.stream.sample === "cheetahInput");
    assert.equal(inputs.length, most);
    const last = inputs.find(d => d.stream.player === most);
    const expected = input(3);
    assert.equal(last.type.rowSize, 255);
    assert.equal(last.value(0, "size"), expected.length);
    assert.deepEqual([...last.rows.subarray(1, 1 + expected.length)], expected);
    const dir = join(work, "wide");
    mkdirSync(dir, { recursive: true });
    writeFileSync(join(dir, "arena.prw"), program);
    writeFileSync(join(dir, "decisions.bin"), job.decisions);
    writeFileSync(join(dir, "match.json"), JSON.stringify({ sha256: job.sha256, capacity: most, record: job.record, recordingId }));
    writeFileSync(join(dir, "arena.purrrec"), result.recording);
    console.log(`Recorded all ${most} seats with full-width input slots and matching hashes.`);
}

// A real physics step, animated compound collider, and an asset reached
// only through a data row. The same files also drive the offline browser.
async function arenaTrial() {
    const clip = readFileSync(resolve(import.meta.dirname, "../../../packages/animator/test/clips/Jab.clip"));
    put("Jab.clip", clip);
    put("PrivateFixture.purr", readFileSync(join(import.meta.dirname, "arena.purr")));
    const packages = readdirSync(resolve(import.meta.dirname, "../../../packages"), { withFileTypes: true })
        .filter(d => d.isDirectory() && d.name !== "test").map(d => d.name).sort();
    // Chunks enables per-player state. All packages must compile, even
    // when the resulting game needs server authority instead of consensus.
    put("purr.packages", packages.join("\n") + "\n");
    const full = replay(player(), clip);
    await assert.rejects(runWasm(job(full)), /rejected/);
    put("purr.packages", packages.filter(p => p !== "chunks").join("\n") + "\n");
    const game = replay(player(), clip);
    const changed = Buffer.from(clip);
    changed[changed.length - 4] ^= 1;
    put("Jab.clip", changed);
    assert.notEqual(player(), game.build, "Changing the clip must change the player identity");
    const ticks = Number(values.ticks ?? 600);
    assert.ok(Number.isInteger(ticks) && ticks >= 120 && ticks <= 216000);
    const bytes = Buffer.alloc(6 * ticks + 4);
    let at = 0;
    for (let t = 0; t < ticks; ++t) {
        let n = t;
        while (n >= 128) { bytes[at++] = n | 128; n >>>= 7; }
        bytes[at++] = n;
        bytes[at++] = t ? 0 : 2;
        if (!t) for (let i = 0; i < 2; ++i) { bytes[at++] = 0; bytes[at++] = i; }
        bytes[at++] = 3;
        bytes[at++] = 0;
    }
    const request = job(game);
    request.decisions = bytes.subarray(0, at);
    request.record = { ...request.record, ticks, digest: sha(request.decisions) };
    const reference = await runWasm(request);
    const recordingId = "ad".repeat(16);
    const result = await runWasm({ ...request, recordingId }, { start });
    assert.deepEqual(result.hashes, reference.hashes);
    const rec = await readRecording(result.recording);
    assert.equal(rec.checksumErrors, 0);
    assert.equal(rec.lastTick, ticks - 1);
    assert.equal([...rec.entities.values()].filter(e => e.transform !== undefined).length, 36);
    assert.equal(rec.colliders.length, 36);
    const streams = [...rec.data.values()];
    assert.deepEqual(Buffer.from(streams.find(d => d.stream.sample === "cheetahHash").rows), reference.hashes);
    const hands = streams.filter(d => d.stream.sample === "cheetahBone" && d.stream.index === 1);
    assert.equal(hands.length, 2);
    for (const hand of hands) {
        assert.equal(hand.stream.parent, 0);
        const entity = hand.stream.entity;
        const shapes = rec.colliders.find(c => c.entity === entity).colliders;
        assert.deepEqual(shapes.map(c => c.shape).sort(), ["capsule", "sphere"]);
        const glove = shapes.find(c => c.shape === "sphere");
        const hit = streams.find(d => d.stream.kind === "collider" && d.stream.entity === entity && d.stream.collider === glove.id);
        for (const [t, z] of [[0, 1 / 15], [14, 1], [30, 1 / 15]]) {
            const sample = hand.value(t, "position.z");
            assert.ok(Math.abs(sample - z) < 0.00001);
            assert.equal(t ? hit.value(hit.heldAt(t), "position.z") : glove.pose.p[2], sample);
        }
    }
    const dir = join(work, "arena");
    mkdirSync(dir, { recursive: true });
    const { bundle: program, decisions: rows, ...meta } = request;
    writeFileSync(join(dir, "arena.prw"), program);
    writeFileSync(join(dir, "decisions.bin"), rows);
    writeFileSync(join(dir, "match.json"), JSON.stringify({ ...meta, recordingId }));
    writeFileSync(join(dir, "arena.purrrec"), result.recording);
    console.log(`Arena: ${ticks} matching ticks (${sha(result.hashes)}), ${result.recording.length} bytes, ` +
        `${result.state.ms.toFixed(1)} ms in worker. Preview files in ${dir}.`);
}

async function hourTrial() {
    put("PrivateFixture.purr", `
settings { tickRate = 60; maxPlayers = 4; }
asset string visual = "visual.txt";
scene Main { }
event(EarlySpawned) Setup(with Main) {
    for (var i = 0; i < 4; ++i) Spawn(Transform { localPosition = float3(0, float(i), 0) });
}
system Move(mut Transform t) { t.localPosition.x += 1; }
view Show() { Debug.Assert(visual.length > 0); }
`);
    const request = job(replay(player()));
    const ticks = 216000, bytes = Buffer.alloc(6 * ticks + 8);
    let at = 0;
    for (let t = 0; t < ticks; ++t) {
        let n = t;
        while (n >= 128) { bytes[at++] = n | 128; n >>>= 7; }
        bytes[at++] = n;
        bytes[at++] = t ? 0 : 4;
        if (!t) for (let i = 0; i < 4; ++i) { bytes[at++] = 0; bytes[at++] = i; }
        bytes[at++] = 15;
        bytes[at++] = 0;
    }
    request.decisions = bytes.subarray(0, at);
    request.record = { ...request.record, ticks, players: 4, digest: sha(request.decisions) };
    const reference = await runWasm(request);
    const result = await runWasm({ ...request, recordingId: "bc".repeat(16) }, { start });
    assert.deepEqual(result.hashes, reference.hashes);
    assert.equal(result.state.finished, false);
    const rec = await readRecording(result.recording);
    assert.equal(rec.checksumErrors, 0);
    assert.equal(rec.footer.chunks, 1800);
    assert.equal(rec.footer.entities, 5); // And the scene
    assert.equal(rec.lastTick, ticks - 1);
    const hashes = [...rec.data.values()].find(d => d.stream.sample === "cheetahHash");
    assert.deepEqual(Buffer.from(hashes.rows), reference.hashes);
    for (const entity of [...rec.entities.values()].filter(e => e.transform !== undefined))
        assert.equal(worldPoseAt(rec, rec.data.get(entity.transform), ticks - 1).position[0], ticks);
    console.log(`Hour: ${ticks} matching hashes and four movers, ${result.recording.length} bytes, ${result.state.ms.toFixed(1)} ms in worker.`);
}

try {
    mkdirSync(assets);
    mkdirSync(join(root, "ProjectSettings"));
    writeFileSync(join(root, "ProjectSettings/ProjectVersion.txt"), "m_EditorVersion: 6000.0.0f1\n");
    put("PrivateFixture.purr", source);
    put("visual.txt", visual);
    put("rules.txt", "rules-v1");
    const first = replay(player(), "rules-v1");
    assert.equal(replayMemoryBytes(first.wasm), 2 ** 32, "Replay can grow to the wasm32 address limit");
    // The full player's pack changes, but a view-only edit must leave the
    // registered simulation and its immutable private bytes alone.
    put("visual.txt", visual + "-updated");
    put("PrivateFixture.purr", source.replace("PRIVATE_TITLE", "CHANGED_TITLE").replace("tests.private.app", "tests.private.alt")
        .replace("int localScore;", "int localScore; float position;"));
    assert.equal(player(), first.build);
    assert.ok(bundle(first).equals(bundle(replay(first.build, "rules-v1"))));

    put("rules.txt", "rules-v2-yes");
    refuses(first.build);
    const second = replay(player(), "rules-v2-yes");
    assert.notEqual(first.build, second.build);
    // Reuse the same compiler cache after removing the last simulation
    // dependency. A stale pack must never accompany this version.
    put("PrivateFixture.purr", source.replace("rules.length", "4"));
    const bare = replay(player());
    await recordingTrial();
    await wideTrial();
    if (values.hour) await hourTrial();
    // Project packages compile to wasm32 as well. A match can call pure
    // C arithmetic. A dependency on host files cannot run in either host.
    put("PrivateFixture.purr", source.replace("rules.length", "local_extension()") +
        "\nextern int local_extension();\n");
    mkdirSync(join(root, "native"));
    put("purr.packages", "../native\n");
    writeFileSync(join(root, "native/purr.packages"), "package Local\n");
    const extension = join(root, "native/custom.c");
    writeFileSync(extension, "int local_extension(void) { return 12; }\n");
    const arithmetic = replay(player());
    const exported = await runWasm({ ...job(arithmetic), recordingId: "ef".repeat(16) }, { start });
    assert.equal(exported.state.applied, 2);
    assert.equal(exported.state.finished, true);
    writeFileSync(extension, '#include <stdio.h>\nint local_extension(void) { FILE *f = fopen("local-only.dat", "rb"); return f ? fgetc(f) : 0; }\n');
    const forbidden = replay(player());
    assert.notEqual(forbidden.build, arithmetic.build);
    assert.ok(WebAssembly.Module.imports(new WebAssembly.Module(forbidden.wasm)).some(i => i.name === "path_open"));
    await assert.rejects(runWasm({ ...job(forbidden), recordingId: "ef".repeat(16) }, { start }), /rejected/);
    if (values.arena) await arenaTrial();

    const approved = job(first);
    const result = await runWasm(approved, { samples: 2 });
    assert.equal(result.state.applied, 3);
    assert.equal(result.state.finished, true);
    assert.equal(result.hashes.length, 24);
    const changed = await runWasm(job(second));
    assert.equal(changed.state.applied, 2);
    assert.equal(changed.state.finished, true);
    assert.ok(!changed.hashes.subarray(0, 8).equals(result.hashes.subarray(0, 8)));
    const without = await runWasm(job(bare));
    assert.equal(without.state.applied, 4);
    assert.equal(without.state.finished, false);

    // Reload assets even when two matches use the same compiled game. A
    // change of rules, a removed pack or an old project must start fresh.
    const worker = createReplayWorker();
    try {
        for (const [artifact, expected] of [[first, result], [second, changed], [bare, without], [first, result]]) {
            const input = job(artifact);
            const scope = { projectId: "trial", ownerId: "author", platform: "windows", build: artifact.build,
                capacity: input.capacity, sha256: input.sha256 };
            for (const warm of [false, true]) {
                const replayed = await worker.run(scope, input);
                assert.equal(replayed.reused, warm);
                assert.equal(replayed.state.finished, expected.state.finished);
                assert.equal(replayed.state.applied, expected.state.applied);
                assert.deepEqual(replayed.hashes, expected.hashes);
            }
        }
    } finally { await worker.close(); }

    // Independent checks of approval, metadata and digest, then malformed
    // inputs with valid outer digests so they reach the reactor itself.
    const altered = Buffer.from(approved.bundle);
    altered[12 + first.wasm.length + first.pack.indexOf("rules-v1")] ^= 1;
    await assert.rejects(runWasm({ ...approved, bundle: altered }), /digest/);
    await assert.rejects(runWasm({ ...approved, capacity: 3 }));
    await assert.rejects(runWasm(job({ ...first, build: second.build })));
    await assert.rejects(runWasm(job({ ...first, pack: Buffer.alloc(0) })));
    await assert.rejects(runWasm(job({ ...bare, pack: first.pack })));
    const damaged = Buffer.from(first.pack);
    damaged[0] ^= 1;
    await assert.rejects(runWasm(job({ ...first, pack: damaged })));
    const badRows = Buffer.from(decisions);
    badRows[14] = 2; // The tick after the game finishes is still part of the proof.
    await assert.rejects(runWasm({ ...approved, decisions: badRows }), /digest/);
    await assert.rejects(runWasm({ ...approved, decisions: badRows, record: { ...approved.record, digest: sha(badRows) } }));
    await assert.rejects(runWasm({ ...approved, recordingId: "ab".repeat(16), decisions: badRows,
        record: { ...approved.record, digest: sha(badRows) } }));
    console.log("Consensus replay passed with simulation assets, changed rules and no simulation pack.");
} finally {
    rmSync(root, { force: true, recursive: true });
}
