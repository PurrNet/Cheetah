// How many Consensus rooms one relay plays, on this machine: rooms of a size and an input length at 60 ticks a second
// against the relay's own program on loopback, held to two logical CPUs (RELAY_CPUS on Linux), and what it cost.
//
//   node capacity-rooms.mjs <PurrRelay.dll> [<rooms>x<players>x<input bytes>[@<early sends>]]...
//
// With early sends, players hear each other's inputs before their tick closes, so many times a second at most (the
// relay's RELAY_CONSENSUS_EARLY_SENDS); without, only the closed ticks. A line of JSON a size: the relay's CPU (100 is
// one core), its memory, the inputs it missed, what a player hears, how many ticks before its tick closed an input
// came, and what the relay came down to by its own load, which it goes by on Linux, where it has those two CPUs alone.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { readFileSync } from "node:fs";
import { setTimeout as wait } from "node:timers/promises";
import { isMainThread, parentPort, Worker, workerData } from "node:worker_threads";

const RATE = 60, LEAD = 3, SETTLE = 6, SECONDS = 12, WORLD = 65536, WORKERS = 8, MiB = 1048576;

// ---- The players: rooms of them on a thread each ----

if (!isMainThread) {
    const { url, rooms, early } = workerData;
    let heard = 0, bytes = 0, packets = 0, missed = 0, ahead = 0, counting = false;
    // Players send at a moment of their own in each tick: every one is this loop's, a millisecond apart
    const due = [];
    const wheel = setInterval(() => {
        for (const now = performance.now(); due.length && due[0].at <= now;) due.shift().send();
    }, 1);
    const later = (at, send) => {
        let i = due.length;
        while (i && due[i - 1].at > at) i--;
        due.splice(i, 0, { at, send });
    };
    const enter = async (room, ticket, create) => {
        const socket = new WebSocket(url);
        socket.binaryType = "arraybuffer";
        await new Promise((resolve, reject) => Object.assign(socket, { onopen: resolve, onerror: reject }));
        const { players, size } = room, input = Buffer.alloc(18 + size, 7);
        let tick = 0, history = 0, page = 0, world = 0, long = []; // `tick`: how many it has, closed before it came or since
        let given = -1; // A world that passed through, all of it sent
        const phase = Math.random() * 1000 / RATE;
        const pull = () => {
            const ask = Buffer.of(0x15, 0, 0, 0, 0);
            ask.writeUInt32LE(tick, 1);
            page = Math.min(tick + 128, history);
            socket.send(ask);
        };
        socket.onclose = e => {
            throw Error(`The relay closed a player's connection (${e.code}), at tick ${tick} of ${history}, ${world} bytes of a world to come.`);
        };
        const send = (t, report) => {
            // A frame's hash report and next input, as one message
            input[0] = 0x17;
            input[1] = 2;
            input[2] = 0;
            input.writeUIntLE(report, 3, 3);
            input.writeBigUInt64LE(BigInt(report) * 0x9e3779b97f4a7c15n & 0xffffffffffffffffn, 6);
            input[14] = size;
            input.writeUIntLE(t, 15, 3);
            input.writeUInt32LE(t, 18);
            socket.send(input);
        };
        const closed = message => {
            if (message[0] === 0x85) {
                // One that passes through says how far to go, which is past WORLD at once: nothing is a stop or the
                // relay's end to one all sent, and more of one all sent isn't a new ask
                const boundary = message.readUInt32LE(1), passing = message.length === 21;
                if (passing && !message.readUInt32LE(17)) return void (given = -1);
                if (passing && boundary === given) return;
                given = passing ? boundary : -1;
                for (let offset = 0; offset < WORLD; offset += 1024) {
                    const part = Buffer.alloc(13 + 1024, boundary & 255);
                    part[0] = 0x14;
                    [boundary, WORLD, offset].forEach((n, i) => part.writeUInt32LE(n, 1 + 4 * i));
                    socket.send(part);
                }
                return;
            }
            if (message[0] === 0x86) {
                world -= message.length - 9;
                if (!world) pull();
                return;
            }
            if (message[0] === 0x81) return void (++tick === page && pull());
            if (message[0] === 0x87) {
                history = message.readUInt32LE(1);
                page = Math.min(tick + 128, message[37] === 1 ? Infinity : history); // 1: live from there, with no more asking
                return;
            }
            if (message[0] !== 0x8a && message[0] !== 0x92) return;
            if (counting) {
                heard++;
                if (message[1] === 255) missed++;
                else ahead += message[1] / 16;
            }
            const t = tick++;
            later(performance.now() + phase + Math.random() * 2, () => send(t + LEAD, t));
        };
        const welcomed = new Promise(resolve => {
            socket.onmessage = ({ data }) => {
                const message = Buffer.from(data);
                if (counting) bytes += message.length + (message.length < 126 ? 2 : 4);
                if (counting) packets++;
                if (message[0] === 0x80) {
                    assert.equal(message[2], players);
                    history = message.readUInt32LE(16);
                    tick = message.readUInt32LE(52);
                    if (tick) world = message.readUInt32LE(97 + 3 * Math.ceil(players / 8) + 4 * players); // From a checkpoint
                    else if (history) pull();
                    else for (let t = 0; t < LEAD; t++) socket.send(Buffer.concat([Buffer.of(0x10, t, 0, 0, 0), Buffer.alloc(size, 7)]));
                    resolve();
                } else if (message[0] === 0x8c) long.push(message.subarray(1));
                else if (message[0] === 0x8d) {
                    closed(Buffer.concat([...long, message.subarray(1)]));
                    long = [];
                } else closed(message);
            };
        });
        socket.send(Buffer.from(JSON.stringify({ protocol: 2, recovery: 3, room: room.name, build: room.build, create, capacity: players,
            inline: 255, rate: RATE, ticket, margin: 1, batch: 1, snapshotBytes: 8388608, worlds: 1, omit: 1, early: early ? 1 : 0 })));
        await welcomed;
        socket.leave = () => { socket.onclose = null; socket.send(Buffer.of(0x19)); socket.close(); };
        return socket;
    };
    const sockets = [];
    const asked = new Map();
    const ask = room => new Promise(resolve => {
        asked.set(room.name, resolve);
        parentPort.postMessage({ grant: room });
    });
    parentPort.on("message", m => {
        if (m.ticket) asked.get(m.name)(m.ticket);
        if (m.count !== undefined) {
            counting = m.count;
            if (!counting) parentPort.postMessage({ heard, bytes, packets, missed, ahead });
        }
        if (m.leave) {
            clearInterval(wheel);
            for (const s of sockets) s.leave();
            parentPort.close();
        }
    });
    await Promise.all(rooms.map(async room => {
        sockets.push(await enter(room, await ask({ ...room, create: true }), true));
        // One after another: a room's tickets are answered by its name
        for (let i = 1; i < room.players; i++) sockets.push(await enter(room, await ask(room), false));
    }));
    parentPort.postMessage({ playing: true });
} else await main();

// ---- The relay and the sums ----

function cpuSeconds(pid) {
    if (process.platform === "linux") {
        const fields = readFileSync(`/proc/${pid}/stat`, "utf8").split(") ")[1].split(" ");
        return (Number(fields[11]) + Number(fields[12])) / 100;
    }
    return Number(execFileSync("powershell", ["-NoProfile", "-Command", `(Get-Process -Id ${pid}).TotalProcessorTime.TotalSeconds`],
        { windowsHide: true, encoding: "utf8" }));
}

async function play(relay, [count, players, size], early) {
    const build = createHash("sha256").update(`${count}/${players}/${size}/${early}`).digest("hex");
    const rooms = Array.from({ length: count }, (_, i) => ({ name: `r${count}-${players}-${size}-${i}`, build, players, size }));
    const url = "ws://127.0.0.1:" + relay.webSocketsPort;
    const workers = Array.from({ length: Math.min(WORKERS, count) }, (_, w) =>
        new Worker(new URL(import.meta.url), { workerData: { url, early, rooms: rooms.filter((_, i) => i % Math.min(WORKERS, count) === w) } }));
    let failure, done = false;
    const hear = (worker, key) => new Promise((resolve, reject) => {
        worker.on("error", reject).on("message", m => key in m && resolve(m));
    });
    let granted = Promise.resolve(); // One at a time: this measures play, and a relay turns a crowd at its door away
    for (const worker of workers) {
        worker.on("error", e => failure = e);
        worker.on("message", m => {
            if (m.grant) granted = granted.then(async () => worker.postMessage({ name: m.grant.name,
                ticket: (await relay.grant({ ...m.grant, ticks: 216000 })).ticket })).catch(e => failure = e);
        });
    }
    // Ends with the run, so no timer keeps the process alive after the results.
    const fails = (async () => { while (!failure && !done) await wait(100); if (failure) throw failure; })();
    try {
    await Promise.race([Promise.all(workers.map(w => hear(w, "playing"))), fails]);
    await wait(SETTLE * 1000); // Past the first checkpoint, at tick 300
    const before = cpuSeconds(relay.pid), began = performance.now();
    const counted = workers.map(w => hear(w, "heard"));
    for (const w of workers) w.postMessage({ count: true });
    await Promise.race([wait(SECONDS * 1000), fails]);
    const status = await relay.status();
    for (const w of workers) w.postMessage({ count: false });
    const cpu = cpuSeconds(relay.pid) - before, seconds = (performance.now() - began) / 1000;
    const sums = (await Promise.all(counted)).reduce((a, b) => Object.fromEntries(Object.keys(a).map(k => [k, a[k] + b[k]])));
    for (const w of workers) w.postMessage({ leave: true });
    const seats = count * players;
    console.log(JSON.stringify({ rooms: count, players, inputBytes: size, earlySends: early, cpuPercent: Math.round(1000 * cpu / seconds) / 10,
        cpuPercentPerRoom: Math.round(1000 * 100 * cpu / seconds / count) / 1000, ticksHeard: Math.round(1000 * sums.heard / (seats * RATE * SECONDS)) / 1000,
        packetsPerSecondPerPlayer: Math.round(sums.packets / seats / SECONDS), ticksAhead: Math.round(100 * sums.ahead / sums.heard) / 100,
        earlySendsAtTheEnd: status.consensusEarlySends,
        missedPercent: Math.round(10000 * sums.missed / Math.max(1, sums.heard)) / 100, chargedMiBPerRoom: Math.round(100 * status.consensusReservedBytes / MiB / count) / 100,
        kilobytesPerSecondPerPlayer: Math.round(sums.bytes / seats / SECONDS / 10) / 100,
        megabytesPerPlayerHour: Math.round(sums.bytes / seats / SECONDS * 3600 / 1e6) }));
    await wait(1500);
    } finally {
        done = true;
        await Promise.all(workers.map(w => w.terminate()));
    }
}

async function main() {
    const [binary, ...sizes] = process.argv.slice(2);
    const plays = (sizes.length ? sizes : ["32x4x14", "16x16x14", "16x16x44"]).map(s => s.split(/[x@]/).map(Number));
    assert.ok(binary && plays.every(p => (p.length === 3 || p.length === 4) && p.every(Number.isInteger) && p[1] >= 2 && p[1] <= 64 && p[2] >= 4 && p[2] <= 255),
        "Say the PurrRelay.dll, then sizes as <rooms>x<players>x<input bytes>, with @<early sends> behind for players who hear early.");
    // A relay sends as often in all its rooms
    for (const sends of new Set(plays.map(p => p[3] ?? 0))) await measure(binary, sends, plays.filter(p => (p[3] ?? 0) === sends));
}

async function measure(binary, sends, plays) {
    const { combinedRelay } = await import("./combined-relay.mjs");
    const cpus = process.env.RELAY_CPUS ?? "0,2";
    const relay = await combinedRelay({ binary, rooms: 200, seats: Math.max(400, ...plays.map(([r, p]) => r * p)), mib: 1024, early: sends,
        ...(process.platform === "linux" && { capacityProbe: { cpus, heartbeat() {}, traffic() {} } }) });
    try {
        if (process.platform === "win32") execFileSync("powershell", ["-NoProfile", "-Command",
            `(Get-Process -Id ${relay.pid}).ProcessorAffinity = 5`], { windowsHide: true });
        for (const size of plays) await play(relay, size, sends);
    } finally { await relay.close(); }
}
