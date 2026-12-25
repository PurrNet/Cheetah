import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { createHash, createHmac, randomBytes, timingSafeEqual } from "node:crypto";
import { closeSync, fstatSync, mkdtempSync, openSync, readFileSync, readSync, rmSync, statSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { checkedExecutable, retain } from "./artifact.mjs";

const root = resolve(import.meta.dirname, "../../..");
function check(command, args) {
    const result = spawnSync(command, args, { cwd: root, windowsHide: true, encoding: "utf8", timeout: 240000 });
    if (result.error) throw result.error;
    if (result.status !== 0) throw new Error(command + " failed\n" + result.stdout.slice(-3000) + result.stderr.slice(-3000));
    return result.stdout.trim();
}

// Compile a separate, headless program from the supervisor's local build.
// Direct trials select this program before playing. Routed trials can
// supply an existing sealed archive after the build becomes available.
export function verifier({ copy, work }, settings, sealedArchive, player) {
    const out = join(work, "verifier");
    const source = join(copy, "Library/Purr/gen").replaceAll("\\", "/");
    check("cmake", ["--preset", "release", "-B", out, "-DPURR_CONSENSUS_RACE:PATH=" + source]);
    check("cmake", ["--build", out, "--target", "purr_consensus_verify", "-j", "8"]);
    const exe = join(out, "bin", "purr_consensus_verify" + (process.platform === "win32" ? ".exe" : ""));
    const artifact = retain(work, exe);
    try {
        const build = check(checkedExecutable(artifact), ["--identity"]);
        assert.match(build, /^[0-9a-f]{64}$/);
        const worker = match(work, artifact, build, settings, sealedArchive);
        const replay = player ? async (record, decisions) => {
            // Both workers read the same authenticated handle
            const size = fstatSync(decisions).size;
            assert.ok(size > 0 && size <= record.ticks * 1189);
            const input = Buffer.alloc(size);
            assert.equal(readSync(decisions, input, 0, size, 0), size);
            const reference = worker.replay(record, decisions);
            const bundle = readFileSync(checkedExecutable(player));
            const job = { bundle, sha256: player.sha256, capacity: player.capacity, decisions: input, record };
            const scope = { projectId: "trial", ownerId: "owner", platform: "windows", build: record.build,
                sha256: job.sha256, capacity: job.capacity };
            const result = await player.wasm.runWasm({ ...job, recordingId: record.id });
            sameReplay(reference, result);
            assert.ok(result.recording);
            await checkReuse(reference, worker, player.wasm, scope, job);
            if (settings.bench) await benchmark(reference, () => worker.fromBytes(record, input), player.wasm, scope, job);
            if (settings.startContainer) await containerWorkload(reference, player.wasm, scope, job, settings.startContainer);
            return { state: { ...reference.state, ...result.state }, hashes: result.hashes, size,
                recording: result.recording };
        } : worker.replay;
        return { ...worker, replay, sha256: player?.sha256 ?? artifact.sha256, dispose() {
            try { worker.dispose(); } finally { artifact.dispose(); }
        } };
    } catch (error) {
        artifact.dispose();
        throw error;
    }
}

function sameReplay(reference, { state, hashes }) {
    assert.equal(state.applied, reference.state.applied);
    assert.equal(state.finished, reference.state.finished);
    assert.deepEqual(hashes, reference.hashes, "The private player disagrees with the linked race");
}

// Exercise two match identities and different input lengths under one build
// approval. The synthetic rows stay inside this check, outside the archive.
async function checkReuse(reference, worker, wasm, scope, job) {
    // v3: slot zero joins on the first row and has no input for all four ticks.
    const decisions = Buffer.from([0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0]);
    const record = { ...job.record, id: randomBytes(16).toString("hex"), ticks: 4,
        digest: createHash("sha256").update(decisions).digest("hex") };
    assert.notEqual(record.id, job.record.id);
    assert.notEqual(decisions.length, job.decisions.length);
    const neutral = worker.fromBytes(record, decisions);
    assert.equal(neutral.state.applied, record.ticks);
    const cache = wasm.createReplayWorker();
    try {
        const first = await cache.run(scope, job);
        assert.equal(first.reused, false);
        sameReplay(reference, first);
        const shorter = await cache.run(scope, { ...job, record, decisions });
        assert.equal(shorter.reused, true);
        sameReplay(neutral, shorter);
        const again = await cache.run(scope, job);
        assert.equal(again.reused, true);
        sameReplay(reference, again);
    } finally { await cache.close(); }
}

// After all clients and the build have exited. Alternate the order, compare
// every tick outside the timer, and keep process overhead separate.
async function benchmark(reference, native, wasm, scope, job) {
    const times = { native: [], wasm: [], nativeWall: [], wasmWall: [], wasmWarm: [], wasmWarmWall: [] };
    for (let i = 0; i < 20; i++) {
        for (const kind of i % 2 ? ["wasm", "native"] : ["native", "wasm"]) {
            const start = performance.now();
            const replay = kind === "wasm" ? await wasm.runWasm(job) : native();
            times[kind + "Wall"].push(performance.now() - start);
            times[kind].push(replay.state.ms);
            sameReplay(reference, replay);
        }
    }
    // Time separate jobs, including each round trip to the worker. Exclude
    // the first job that loads and compiles the approved module.
    const cache = wasm.createReplayWorker();
    try {
        const warmup = await cache.run(scope, job);
        assert.equal(warmup.reused, false);
        sameReplay(reference, warmup);
        for (let i = 0; i < 20; i++) {
            const start = performance.now();
            const replay = await cache.run(scope, job);
            times.wasmWarmWall.push(performance.now() - start);
            times.wasmWarm.push(replay.state.ms);
            assert.equal(replay.reused, true);
            sameReplay(reference, replay);
        }
    } finally { await cache.close(); }
    const report = Object.fromEntries(Object.entries(times).map(([name, values]) => [name, latency(values)]));
    console.log("Replay milliseconds for " + reference.state.applied + " ticks, 20 runs each " + JSON.stringify(report));
}

function latency(values) {
    const sorted = values.toSorted((a, b) => a - b);
    const n = sorted.length;
    const median = (sorted[Math.floor((n - 1) / 2)] + sorted[Math.floor(n / 2)]) / 2;
    return { median: +median.toFixed(3), p95: +sorted[Math.ceil(n * 0.95) - 1].toFixed(3) };
}

// Use the original authenticated race for each job. Keep process startup and
// recycling in the wall times. Total throughput includes every hash check and
// the last container's shutdown as well.
async function containerWorkload(reference, wasm, scope, job, startContainer) {
    assert.equal(job.record.protocol, 3);
    assert.equal(job.record.ticks, 3000);
    assert.equal(reference.state.applied, job.record.ticks);
    const jobs = 200, cold = [], warm = [];
    let starts = 0;
    const began = performance.now();
    const cache = wasm.createReplayWorker({ start(...args) {
        starts++;
        return startContainer(...args);
    } });
    try {
        for (let i = 0; i < jobs; i++) {
            const start = performance.now();
            const replay = await cache.run(scope, job);
            const ms = performance.now() - start;
            assert.equal(starts, Math.floor(i / 32) + 1, "Unexpected container launch count at job " + (i + 1));
            assert.equal(replay.reused, i % 32 !== 0, "Unexpected worker reuse at job " + (i + 1));
            sameReplay(reference, replay);
            (replay.reused ? warm : cold).push(ms);
        }
    } finally { await cache.close(); }
    const elapsed = performance.now() - began;
    const all = latency([...cold, ...warm]), reused = latency(warm);
    console.log("Container replay workload " + JSON.stringify({
        jobs, ticks: job.record.ticks, elapsedMs: +elapsed.toFixed(3), jobsPerSecond: +(jobs * 1000 / elapsed).toFixed(3),
        medianMs: all.median, p95Ms: all.p95, coldCount: cold.length, coldMedianMs: latency(cold).median,
        warmMedianMs: reused.median, warmP95Ms: reused.p95,
    }));
}

function match(work, artifact, build, { ticks, players, extended, seed, routed, prefix, name = "two-editors" }, existing) {
    const dir = existing?.directory ?? mkdtempSync(join(work, "sealed-"));
    const id = existing?.id ?? randomBytes(16).toString("hex");
    const key = existing ? Buffer.from(existing.key, "hex") : randomBytes(32);
    const archive = existing ?? (extended ? { directory: dir, id, key: key.toString("hex") } : undefined);
    const path = join(dir, id + ".bin"), receipt = join(dir, id + ".json");
    const room = routed ? "p:trial:" + name : name;
    const expected = { id, room, build, seed, players, rate: 60, protocol: 3,
        ...(prefix ? { kind: "finish", limit: ticks } : { ticks }) };

    function authenticate({ manifest, mac }, request) {
        assert.match(mac, /^[0-9a-f]{64}$/);
        const computed = createHmac("sha256", key).update(manifest, "utf8").digest();
        if (!timingSafeEqual(computed, Buffer.from(mac, "hex"))) throw new Error("Invalid relay receipt.");
        const { digest, ...settings } = JSON.parse(manifest);
        assert.deepEqual(settings, prefix ? { ...request, ticks: settings.ticks } : request,
            "The sealed record belongs to a different match.");
        assert.ok(Number.isInteger(settings.ticks) && settings.ticks > 0 && settings.ticks <= ticks);
        assert.match(digest, /^[0-9a-f]{64}$/);
        return { digest, count: settings.ticks };
    }

    function sealed() {
        if (statSync(receipt).size > 4096) throw new Error("Oversized relay receipt.");
        const proof = JSON.parse(readFileSync(receipt, "utf8"));
        const record = authenticate(proof, expected);
        assert.throws(() => authenticate({ ...proof, manifest: proof.manifest + " " }, expected), /Invalid relay receipt/);
        for (const field of Object.keys(expected))
            assert.throws(() => authenticate(proof, { ...expected, [field]: null }), /different match/);
        return record;
    }

    function run({ digest, count }, simulation, valid, input, exact = prefix, borrowed) {
        const fd = input ? undefined : borrowed ?? openSync(path, "r");
        try {
            const size = input ? input.length : fstatSync(fd).size;
            assert.ok(size > 0 && size <= count * (extended ? 1189 : 1198));
            const args = ["--frames", count, exact ? "--finish" : "--sealed", extended ? 3 : 2,
                players, seed, size, simulation, digest].map(String);
            const result = spawnSync(checkedExecutable(artifact), args, { cwd: root, windowsHide: true, input, stdio: [fd ?? "pipe", "pipe", "pipe"],
                maxBuffer: count * 8 + 4096, timeout: 240000 });
            if (result.error) throw result.error;
            assert.equal(result.status, valid ? 0 : 1, result.stderr.toString());
            if (!valid) {
                assert.equal(result.stdout.length, 0, "A rejected archive must not publish a result");
                return;
            }
            const end = result.stdout.indexOf(10);
            assert.ok(end > 0);
            const state = JSON.parse(result.stdout.subarray(0, end).toString());
            const hashes = result.stdout.subarray(end + 1);
            assert.equal(hashes.length, state.applied * 8);
            return { state, hashes, size };
        } finally { if (fd !== undefined && borrowed === undefined) closeSync(fd); }
    }

    // A copy from a participant's connection is a candidate only. Derive
    // the boundary with the game, then require the relay's own signed rows.
    function finishCommand(rows) {
        assert.ok(prefix && rows.length > 0 && rows.length <= ticks);
        const digest = input => createHash("sha256").update(input).digest("hex");
        const data = Buffer.concat(rows);
        const { state } = run({ digest: digest(data), count: rows.length }, build, true, data, false);
        assert.ok(state.finished && state.applied > 0 && state.applied <= rows.length);
        const count = state.applied, input = Buffer.concat(rows.slice(0, count));
        const record = { count, digest: digest(input) };
        run(record, build, true, input);
        return "finish " + count + " " + record.digest;
    }

    function checkBoundary(hashes, observed) {
        const retry = run(sealed(), build, true);
        assert.deepEqual(retry.hashes, hashes);
        // This fixture ends at 180 with both players present. Give the
        // game 179 rows, or append a valid neutral decision for tick 181.
        // Even fresh digests and correctly authenticated receipts cannot
        // turn either neighboring tick into a verified finish.
        const data = readFileSync(path);
        assert.equal(hashes.length, 180 * 8);
        const extra = Buffer.from([0xb4, 1, 0, 3, 0]);
        assert.deepEqual(data, Buffer.concat(observed.slice(0, 180)));
        for (const [count, input] of [[179, Buffer.concat(observed.slice(0, 179))], [181, Buffer.concat([data, extra])]]) {
            const digest = createHash("sha256").update(input).digest("hex");
            const manifest = JSON.stringify({ ...expected, ticks: count, digest });
            const mac = createHmac("sha256", key).update(manifest).digest("hex");
            const proof = authenticate({ manifest, mac }, expected);
            const full = run(proof, build, true, input, false);
            assert.equal(full.state.applied, Math.min(180, count));
            run(proof, build, false, input);
        }
    }

    // The relay supplies only the first reported hash and the first dispute.
    // This comparison is diagnostic. There is no path from it into run().
    function mismatches(actual, masks, reports) {
        let wrong = 0;
        for (let t = 0; t < masks.length; t++)
            if (masks[t] && (t * 8 >= actual.length || actual.readBigUInt64LE(t * 8) !== reports.readBigUInt64LE(t * 8)))
                wrong++;
        return wrong;
    }

    function verify(result, masks, { game, early, snapshot, late, solo, observed }, replayed) {
        assert.equal(result.room, name);
        assert.equal(result.seed, seed);
        assert.equal(result.build, build);
        const record = extended ? sealed() : { digest: result.digest, count: ticks };
        const { count } = record;
        if (extended) {
            assert.equal(result.record, null);
            assert.equal(record.digest, result.digest);
            assert.equal(result.ticks, count);
        } else {
            writeFileSync(path, Buffer.from(result.record, "base64"), { mode: 0o600, flag: "wx" });
        }
        const { state, hashes, size } = replayed ?? run(record, build, true);
        const wrong = hex => (hex[0] === "f" ? "0" : "f") + hex.substring(1);
        run(record, wrong(build), false);
        run({ count, digest: wrong(record.digest) }, build, false);
        if (prefix) checkBoundary(hashes, observed);
        assert.equal(state.applied, early ? 180 : ticks);
        assert.equal(state.finished, early);
        assert.equal(state.ticks, state.applied);
        assert.equal(state.ready, game ? 63 : snapshot ? 31 : late ? 15 : early ? 4 : solo ? 1 : 3);
        assert.equal(state.players, snapshot ? 4 : late || early ? 2 : 1);
        assert.equal(state.jumps, 0);
        if (game) {
            assert.equal(state.lastDriver, 1);
            assert.equal(state.racers, 4);
            assert.equal(state.speeds, 58);
            assert.ok(state.distance > 2 * ticks);
        }
        const reports = Buffer.from(result.hashes, "base64");
        assert.equal(reports.length, 8 * count);
        assert.equal(mismatches(hashes, masks, reports), 0);
        // Even a unanimous fake report on every simulated tick disagrees
        // with the independent result. No reports at all are needed to run.
        const falseReports = Buffer.alloc(reports.length);
        for (let t = 0; t < hashes.length; t++) falseReports[t] = hashes[t] ^ 255;
        const unanimous = Buffer.alloc(count, (1 << players) - 1);
        unanimous.fill(0, state.applied);
        assert.equal(mismatches(hashes, unanimous, falseReports), state.applied);
        return { ...state, bytes: size, hash: hashes.readBigUInt64LE(hashes.length - 8).toString(16) };
    }

    return {
        build, archive, verify, finishCommand,
        trial: settings => match(work, artifact, build, settings),
        replay: (record, decisions) => {
            assert.ok(existing && record.id === id && record.build === build && record.room === room);
            assert.ok(record.ticks === ticks && record.players === players && record.seed === seed);
            assert.ok(Number.isInteger(decisions));
            return run({ digest: record.digest, count: record.ticks }, build, true, undefined, false, decisions);
        },
        recover: () => run(sealed(), build, true),
        fromBytes: (record, data) => run({ digest: record.digest, count: record.ticks }, build, true, data),
        refuseCorrupt: () => run(sealed(), build, false),
        dispose: () => { if (!existing) rmSync(dir, { recursive: true, force: true }); },
    };
}
