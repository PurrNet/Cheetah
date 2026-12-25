// Sustained local load on the integrated deployment executable.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { existsSync, readFileSync } from "node:fs";
import { basename } from "node:path";
import { monitorEventLoopDelay } from "node:perf_hooks";
import { setTimeout as wait } from "node:timers/promises";
import { combinedRelay } from "./combined-relay.mjs";
import { legacyPair, legacyTraffic, room, lead, inputBytes, checkpointBytes } from "./capacity-clients.mjs";

const [binary, mode, ...extra] = process.argv.slice(2);
assert.ok(binary && ["PurrRelay.dll", "PurrLay.dll"].includes(basename(binary)) && existsSync(binary) && !extra.length &&
    [undefined, "--smoke", "--limits", "--load", "--startup"].includes(mode),
    "Pass the published PurrRelay.dll and optionally --smoke, --limits, --load or --startup.");
const startup = mode === "--startup", smoke = mode === "--smoke" || startup;
const cpus = process.env.PURR_TEST_RELAY_CPUS;
const affinity = pid => process.platform === "linux"
    ? readFileSync("/proc/" + pid + "/status", "utf8").match(/^Cpus_allowed_list:\s*(.+)$/m)[1] : undefined;
if (cpus) {
    assert.ok(process.platform === "linux" && /^\d+,\d+$/.test(cpus), "Use two Linux CPU numbers, e.g. 0,2.");
    const [a, b] = cpus.split(",").map(Number);
    assert.ok(a < b);
    for (const range of affinity("self").split(",")) {
        const [low, high = low] = range.split("-").map(Number);
        assert.ok([a, b].every(cpu => cpu < low || cpu > high), "Pin the driver to disjoint CPUs first.");
    }
}
const cpuStat = ["/sys/fs/cgroup/cpu.stat", "/sys/fs/cgroup/cpu/cpu.stat"].find(existsSync);
function throttles() {
    if (!cpuStat) return;
    const field = readFileSync(cpuStat, "utf8").match(/^nr_throttled\s+(\d+)$/m);
    return field ? Number(field[1]) : undefined;
}
const MiB = 1048576, rooms = 8, maxTicks = 216000, loadMiB = 512;
const round = value => Math.round(value * 1000) / 1000;
const reservation = players => MiB + players * 32 * 1024; // The relay's RegionRooms.Reservation: two steps of growth and the seats
const spec = (name, players, ticks) => ({ name, players, ticks, create: true,
    build: createHash("sha256").update(players + "/" + ticks).digest("hex") });
const print = data => console.log(JSON.stringify(data));

async function until(relay, test, timeout = 10000) {
    const deadline = Date.now() + timeout;
    for (;;) {
        const status = await relay.status();
        assert.ok(status.ready);
        if (test(status)) return status;
        if (Date.now() > deadline) throw Error("Unexpected relay state: " + JSON.stringify(status));
        await wait(50);
    }
}

const empty = s => !s.consensusRooms && !s.consensusRegistrations && !s.consensusPending &&
    !s.consensusSockets && !s.consensusReservedBytes;
// A full relay declines all allocation (503). A larger room's bytes can
// also exceed what is left before the relay is full (429).
const reject = (r, players, ticks, code) =>
    assert.rejects(() => r.grant(spec("excess", players, ticks)),
        e => e.message.startsWith("Consensus admission returned " + code + "."));

// Older deployments expose only rooms and reserved bytes. A missing limit
// is unknown, never a zero-capacity measurement.
function counters(status, historyMiB, seats, refusals, seatLimit = 32) {
    if (status.consensusByteLimit === undefined) return false;
    assert.equal(status.consensusRoomLimit, rooms);
    assert.equal(status.consensusSeatLimit, seatLimit);
    assert.equal(status.consensusReservedSeats, seats);
    assert.equal(status.consensusFinalizing, 0);
    assert.equal(status.consensusByteLimit, historyMiB * MiB);
    assert.equal(status.consensusCapacityRefusals, refusals);
    const remaining = status.consensusByteLimit - status.consensusReservedBytes;
    const fit = players => Math.min(rooms - status.consensusRooms,
        Math.floor((seatLimit - seats) / players), Math.floor(remaining / reservation(players)));
    assert.equal(status.consensusAdditionalTwoSeatRooms, fit(2));
    assert.equal(status.consensusAdditionalEightSeatRooms, fit(8));
    return true;
}

// Fills a relay with rooms of a size until its seats run out, or its bytes for one more of them but not for a pair
async function probe(kind, historyMiB, seats, players) {
    const r = await combinedRelay({ binary, mib: historyMiB, seats, capacityProbe: { heartbeat() {}, traffic() {} } });
    try {
        const size = reservation(players), memory = kind === "memory";
        const check = async (rooms, refusals, status) => counters(status ?? await r.status(), historyMiB, rooms * players, refusals, seats);
        const detailed = await check(0, 0);
        const count = memory ? Math.floor(historyMiB * MiB / size) : seats / players;
        for (let i = 0; i < count; i++) await r.grant(spec("limit-" + i, players, maxTicks));
        const left = historyMiB * MiB - count * size;
        assert.ok(left >= reservation(2) && (memory === left < size));
        if (memory) await reject(r, players, maxTicks, 429);
        else await reject(r, 2, 600, 503);
        const held = await r.status(), refusals = memory ? 1 : 0;
        assert.equal(await check(count, refusals, held), detailed);
        assert.equal(held.consensusRooms, count);
        assert.equal(held.consensusReservedBytes, count * size);
        assert.equal(held.consensusSockets, 0);
        // Expired, unredeemed grants must return names, seats and all bytes.
        assert.equal(await check(0, refusals, await until(r, empty, 25000)), detailed);
        await r.grant(spec("limit-0", players, maxTicks));
        assert.equal((await r.status()).consensusReservedBytes, size);
        print({ admission: kind, historyMiB, seats, players, detailed, rooms: count, roomBytes: size, released: true });
    } finally { await r.close(); }
}

function distribution(values) {
    assert.ok(values.length);
    values.sort((a, b) => a - b);
    const p = n => round(values[Math.ceil(n * values.length) - 1]);
    return { n: values.length, p50: p(.5), p95: p(.95), p99: p(.99), max: p(1) };
}

async function phase(r, pairs, beats, players, seconds) {
    const ticks = 60 * seconds;
    const lag = monitorEventLoopDelay({ resolution: 1 });
    const initial = new Set(r.usage.keys());
    const before = throttles();
    lag.enable();
    async function full() {
        const status = await until(r, s => s.consensusSockets === rooms * players);
        assert.equal(status.roomCount, pairs.length);
        assert.equal(status.consensusRooms, players ? rooms : 0);
        const loaded = beats.length;
        if (players) await reject(r, 2, ticks, 503);
        if (!players) return { status, loaded };
        await wait(seconds * 500);
        const halfway = await r.status();
        assert.equal(halfway.consensusSockets, rooms * players);
        // A room is charged for what it holds: its last ticks and checkpoints, not its whole length.
        assert.ok(halfway.consensusReservedBytes < rooms * 4 * MiB, "A room holds " + halfway.consensusReservedBytes / rooms + " bytes.");
        return { status, loaded, halfway };
    }
    const [legacy, games, { status, loaded, halfway }, firstSecond] = await Promise.all([
        legacyTraffic(pairs, ticks),
        Promise.all(Array.from({ length: players ? rooms : 0 }, async (_, i) => {
            await wait(i * 35);
            return room(r, spec("load-" + i, players, ticks));
        })),
        full(),
        wait(1000).then(throttles),
    ]);
    lag.disable();
    // Exclude the first, partial heartbeat interval and any teardown.
    const steady = beats.slice(loaded + 1).filter(b => b.at <= legacy.end);
    if (!smoke) assert.ok(steady.length, "No full 15-second heartbeat interval during load.");
    for (const { load, full } of steady) {
        assert.equal(full, !!players);
        assert.equal(load.rooms, pairs.length + games.length);
        assert.equal(load.connections, pairs.length * 2 + games.length * players);
        assert.ok(load.bytesPerSecond > 0 && load.memoryMb > 0);
    }
    const stats = { players, seconds, legacyRoundTripMs: distribution(legacy.roundTrips),
        ...(before === undefined ? {} : { quotaThrottles: throttles() - before, firstSecondThrottles: firstSecond - before }),
        driverSendLagMs: distribution(legacy.lag), driverMaxDelayMs: round(lag.max / 1e6),
        heartbeats: steady.map(({ load: { cpuPercent, memoryMb, bytesPerSecond } }) =>
            ({ cpuPercent, memoryMiB: memoryMb, bytesPerSecond })) };
    if (players) {
        await until(r, empty);
        const usage = [...r.usage].filter(([id]) => !initial.has(id));
        assert.equal(usage.length, rooms);
        let received = 0, sent = 0;
        for (const [, [up, down]] of usage) {
            assert.ok(up > 0 && down > 0);
            received += up;
            sent += down;
        }
        const clients = games.flatMap(game => game.results);
        const samples = clients.length * ticks;
        const slack = clients.flatMap(p => p.lateSendSlack);
        Object.assign(stats, { samples, missed: slack.length, reservedMiB: round(status.consensusReservedBytes / MiB),
            firstSecondMissed: clients.reduce((sum, p) => sum + p.firstSecondMissed, 0),
            alreadyLateAtSend: slack.filter(ms => ms < -1).length,
            missedSendSlackMs: slack.length ? distribution(slack) : undefined,
            halfwayMiB: round(halfway.consensusReservedBytes / MiB),
            joinMs: distribution(games.flatMap(game => game.joins)),
            confirmationMs: distribution(clients.flatMap(p => p.times)),
            checkpoints: clients.reduce((sum, p) => sum + p.uploads, 0),
            consensusBytesIn: received, consensusBytesOut: sent,
            outboundMBPerPlayerHour: round(sent * 3600 / (seconds * clients.length * 1e6)) });
    }
    print(stats);
}

async function load() {
    const beats = [], reported = new Set();
    const r = await combinedRelay({ binary, mib: loadMiB, capacityProbe: {
        cpus,
        heartbeat(load, full) { beats.push({ at: performance.now(), load, full }); },
        traffic(entries) {
            for (const entry of entries) {
                assert.ok(entry.bytesIn > 0 && entry.bytesOut > 0);
                reported.add(entry.name);
            }
        },
    } });
    try {
        print({ driverCpus: affinity("self"), relayCpus: affinity(r.pid), capacityPlayers: beats[0].load.capacityPlayers });
        const pairs = await Promise.all(Array.from({ length: rooms }, (_, i) => legacyPair(r, i)));
        await phase(r, pairs, beats, 0, smoke ? 2 : 35);
        if (startup) await phase(r, pairs, beats, 2, 3);
        else for (const players of [2, 4]) await phase(r, pairs, beats, players, smoke ? 6 : 60);
        if (!smoke) assert.equal(reported.size, pairs.length);
        const admin = action => r.request("/admin/" + action, "POST", { relay_instance_id: r.instanceId });
        assert.equal((await admin("drain")).status, 200);
        assert.equal((await admin("retire")).status, 409);
        await Promise.all(pairs.map(pair => pair.close()));
        await until(r, s => empty(s) && s.canRetire);
        assert.equal((await admin("retire")).status, 200);
        print({ accounted: r.usage.size, legacyReports: reported.size, retired: true });
    } finally { await r.close(); }
}

print({ platform: process.platform, arch: process.arch,
    node: process.version, rooms, lead, inputBytes, checkpointBytes });
if (mode !== "--load" && !startup) {
    const cases = [probe("seats", 64, 32, 8), probe("memory", 8, 64, 12)];
    for (const attempt of await Promise.allSettled(cases)) if (attempt.status === "rejected") throw attempt.reason;
}
if (mode !== "--limits") await load();
