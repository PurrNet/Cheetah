// Measuring driver for Part 1 (unchanged inputs omitted) and Part 2 (rooms of up to 256 players).
// Runs against the relay's own binary on loopback, pinned to two logical CPUs (0,2 on Linux).
//
//   node capacity-large-rooms.mjs <PurrRelay.dll> <spec>...
//   spec: <rooms>x<players>x<inputBytes>[@<unchangedPct>[:omit][:delta]]
//
// Examples:
//   8x64x14 8x64x14@60:omit 8x64x14@90:omit 4x128x14 2x256x14 2x256x14@90:omit
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { createHash, randomBytes } from "node:crypto";
import { createSocket } from "node:dgram";
import { once } from "node:events";
import { mkdtempSync, readFileSync, rmSync } from "node:fs";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { setTimeout as wait } from "node:timers/promises";
import { isMainThread, parentPort, Worker, workerData } from "node:worker_threads";

const RATE = 60, LEAD = 3, SETTLE = 6, SECONDS = 12, WORLD = 65536, WORKERS = 8, MiB = 1048576, ip = "127.0.0.1";

// ---- Worker thread: simulated room players ----

if (!isMainThread) {
    const { url, rooms } = workerData;
    let heard = 0, bytes = 0, missed = 0, maxDecision = 0, counting = false;
    const enter = async (room, ticket, create, seatHint) => {
        const socket = new WebSocket(url);
        socket.binaryType = "arraybuffer";
        await new Promise((resolve, reject) => Object.assign(socket, { onopen: resolve, onerror: reject }));
        const { players, size, unchangedPct, omit, delta } = room;
        const changeThreshold = 100 - unchangedPct;
        const deltaZero = Buffer.of(4, 0);
        const currentPayload = Buffer.alloc(size, 7);
        currentPayload[0] = seatHint & 255;
        const batchBuf = Buffer.alloc(18 + size);
        let tick = 0, history = 0, page = 0, world = 0, long = [], isWelcomed = false;
        let given = -1, slot = seatHint;

        const pull = () => {
            const ask = Buffer.of(0x15, 0, 0, 0, 0);
            ask.writeUInt32LE(tick, 1);
            page = Math.min(tick + 128, history);
            socket.send(ask);
        };
        socket.onclose = e => {
            throw Error(`Relay closed connection (${e.code}) at tick ${tick}/${history}, world=${world}, room=${room.name}.`);
        };
        const hashPct = (t, s) => {
            let x = Math.imul(t ^ Math.imul(s + 1, 0x9e3779b1), 0x85ebca6b) >>> 0;
            x = Math.imul(x ^ (x >>> 13), 0xc2b2ae35) >>> 0;
            return ((x ^ (x >>> 16)) >>> 0) % 100;
        };
        const send = (t, report) => {
            const changed = hashPct(t, slot) < changeThreshold;
            let payload;
            if (changed) {
                currentPayload.writeUInt32LE(t, 1);
                payload = currentPayload;
            } else {
                payload = delta ? deltaZero : currentPayload;
            }
            const len = payload.length;
            batchBuf[0] = 0x17;
            batchBuf[1] = 2;
            batchBuf[2] = 0;
            batchBuf.writeUIntLE(report, 3, 3);
            batchBuf.writeBigUInt64LE(BigInt(report) * 0x9e3779b97f4a7c15n & 0xffffffffffffffffn, 6);
            batchBuf[14] = len;
            batchBuf.writeUIntLE(t, 15, 3);
            payload.copy(batchBuf, 18, 0, len);
            socket.send(batchBuf.subarray(0, 18 + len));
        };
        const closed = message => {
            if (message[0] === 0x85) {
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
                page = Math.min(tick + 128, message[37] === 1 ? Infinity : history);
                return;
            }
            if (message[0] !== 0x8a) return;
            if (counting) {
                heard++;
                if (message.length > maxDecision) maxDecision = message.length;
                if (message[1] === 255) missed++;
            }
            send(tick + LEAD, tick);
            tick++;
        };
        const welcomed = new Promise(resolve => {
            const handleWhole = message => {
                if (!isWelcomed && message[0] === 0x80) {
                    isWelcomed = true;
                    const gotPlayers = message[2] === 0 ? 256 : message[2];
                    assert.equal(gotPlayers, players);
                    slot = message[3];
                    history = message.readUInt32LE(16);
                    tick = message.readUInt32LE(52);
                    if (tick) world = message.readUInt32LE(97 + 3 * Math.ceil(players / 8) + 4 * players);
                    else if (history) pull();
                    else for (let t = 0; t < LEAD; t++) socket.send(Buffer.concat([Buffer.of(0x10, t, 0, 0, 0), delta ? deltaZero : currentPayload]));
                    resolve();
                } else closed(message);
            };
            socket.onmessage = ({ data }) => {
                const message = Buffer.from(data);
                if (counting) bytes += message.length + (message.length < 126 ? 2 : 4);
                if (message[0] === 0x8c) long.push(message.subarray(1));
                else if (message[0] === 0x8d) {
                    const whole = Buffer.concat([...long, message.subarray(1)]);
                    long = [];
                    handleWhole(whole);
                } else handleWhole(message);
            };
        });
        socket.send(Buffer.from(JSON.stringify({
            protocol: 2, recovery: 3, room: room.name, build: room.build, create, capacity: players,
            inline: 255, rate: RATE, ticket, margin: 1, batch: 1, snapshotBytes: 8388608, worlds: 1,
            ...(omit ? { omit: 1 } : {})
        })));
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
            if (!counting) parentPort.postMessage({ heard, bytes, missed, maxDecision });
        }
        if (m.leave) {
            for (const s of sockets) s.leave();
            parentPort.close();
        }
    });
    await Promise.all(rooms.map(async room => {
        sockets.push(await enter(room, await ask({ ...room, create: true }), true, 0));
        for (let i = 1; i < room.players; i++) sockets.push(await enter(room, await ask(room), false, i));
    }));
    parentPort.postMessage({ playing: true });
} else await main();

// ---- Relay launcher (supports PURR_MEASURE_MAX_PLAYERS=256) ----

async function ports(udp) {
    const sockets = Array.from({ length: 4 }, () => udp ? createSocket("udp4") : createServer());
    try {
        for (const socket of sockets) {
            socket[udp ? "bind" : "listen"](0, ip);
            await once(socket, "listening");
        }
        return sockets.map(s => s.address().port);
    } finally { for (const socket of sockets) socket.close(); }
}

async function launchRelay({ binary, rooms, seats, mib }) {
    assert.ok(process.env.PURR_HIDDEN === "1" && !process.env.PURR_EXTERNAL_DIRS && !process.env.FLY_APP_NAME);
    const dir = mkdtempSync(join(tmpdir(), "large-rooms-relay-"));
    const secret = randomBytes(32).toString("hex");
    const headers = { internal_key_secret: secret };
    const deploymentId = "local-combined";
    const registration = randomBytes(16).toString("hex");
    let heartbeat, child, exited, logs = "", closed = false, fault;
    const directory = createServer(async (req, res) => {
        try {
            const bytes = [];
            for await (const part of req) bytes.push(part);
            let result = {};
            switch (req.url) {
                case "/registerServer":
                    heartbeat = JSON.parse(Buffer.concat(bytes));
                    result = { registration, deploymentId, acceptingRooms: true, instanceId: heartbeat.instanceId };
                    break;
                case "/registerRoom":
                case "/registerRoomAgain": result = { held: true }; break;
                case "/unregisterRoom": result = { closed: true }; break;
                default: break;
            }
            res.setHeader("Content-Type", "application/json");
            res.end(JSON.stringify(result));
        } catch (e) { fault = e; res.writeHead(500).end(); }
    });
    async function close() {
        if (closed) return;
        closed = true;
        try {
            if (child?.pid && child.exitCode == null && !child.signalCode) {
                if (process.platform === "win32") {
                    try { execFileSync("taskkill.exe", ["/PID", String(child.pid), "/T", "/F"], { windowsHide: true, stdio: "ignore", timeout: 5000 }); }
                    catch { child.kill(); }
                } else child.kill();
                await exited;
            }
        } finally {
            directory.closeAllConnections();
            directory.close();
            rmSync(dir, { recursive: true, force: true, maxRetries: 3 });
        }
        if (fault) throw fault;
    }
    try {
        const env = Object.fromEntries(Object.entries(process.env).filter(([key]) =>
            /^(PATH|SystemRoot|TEMP|TMP|DOTNET_ROOT|HOME|USERPROFILE|LOCALAPPDATA|PURR_HIDDEN|PURR_EXTERNAL_DIRS)$/i.test(key)));
        directory.listen(0, ip);
        await once(directory, "listening");
        const [port, webSocketsPort, bridge, signal] = await ports(false);
        const [v1, udpPortV2, ice] = await ports(true);
        const control = "http://" + ip + ":" + port;
        const registry = "http://" + ip + ":" + directory.address().port;
        child = spawn("dotnet", [resolve(binary)], {
            cwd: dir, windowsHide: true, timeout: 600000, stdio: ["ignore", "pipe", "pipe"],
            env: {
                ...env, HOST: ip, HOST_DOMAIN: ip, HOST_ENDPOINT: control,
                HOST_REGION: "france", HOST_SSL: "false", PORT: port, SECRET: secret, BALANCER_URL: registry,
                RELAY_CONSENSUS_INTEGRATED: "1", RELAY_LISTEN_LOOPBACK: "true", RELAY_DEPLOYMENT_ID: deploymentId,
                RELAY_CONSENSUS_ROOMS: rooms, RELAY_CONSENSUS_SEATS: seats, RELAY_CONSENSUS_MIB: mib,
                PURR_MEASURE_MAX_PLAYERS: "256",
                WEBSOCKETS_PORT: webSocketsPort, UDP_PORT: v1, UDP_PORT_V2: udpPortV2, WEBRTC_UDP_PORT: ice,
                WEBRTC_BIND_ADDRESS: ip, WEBRTC_ENABLED: "false",
                PURR_WEBRTC_BRIDGE_ADDRESS: ip + ":" + bridge, WEBRTC_HTTP_ADDRESS: ip + ":" + signal
            }
        });
        for (const stream of [child.stdout, child.stderr])
            stream.on("data", data => { logs = (logs + data).slice(-4096).replaceAll(secret, "[redacted]"); });
        exited = once(child, "close");
        const request = (path, method, extra = {}) => fetch(control + path, {
            method, headers: { ...headers, ...extra }, redirect: "error", signal: AbortSignal.timeout(10000)
        });
        const status = async () => (await request("/admin/status", "GET")).json();
        const deadline = Date.now() + 25000;
        while (true) {
            if (fault) throw fault;
            if (child.exitCode != null || Date.now() > deadline) throw Error("Relay did not start. " + logs);
            if (heartbeat && (await status().catch(() => null))?.ready) break;
            await wait(100);
        }
        return {
            webSocketsPort, pid: child.pid, close, status,
            async grant({ name, build, create, players = 8, ticks = 216000 }) {
                const reply = await request("/consensus/" + (create ? "allocate" : "join"), "GET", {
                    name: "p:trial:" + name, build, region: "france", protocol: "3",
                    max_players: String(players), max_ticks: String(ticks)
                });
                if (reply.status !== 200) throw Error("Admission returned " + reply.status + ". " + logs);
                return await reply.json();
            }
        };
    } catch (e) { await close(); throw e; }
}

function cpuSeconds(pid) {
    if (process.platform === "linux") {
        const fields = readFileSync(`/proc/${pid}/stat`, "utf8").split(") ")[1].split(" ");
        return (Number(fields[11]) + Number(fields[12])) / 100;
    }
    return Number(execFileSync("powershell", ["-NoProfile", "-Command", `(Get-Process -Id ${pid}).TotalProcessorTime.TotalSeconds`],
        { windowsHide: true, encoding: "utf8" }));
}

function parseSpec(raw) {
    const [shape, rest] = raw.split("@");
    const [count, players, size] = shape.split("x").map(Number);
    let unchangedPct = 0, omit = false, delta = false;
    if (rest) {
        const parts = rest.split(":");
        unchangedPct = Number(parts[0]);
        for (const flag of parts.slice(1)) {
            if (flag === "omit") omit = true;
            else if (flag === "delta") delta = true;
            else throw Error(`Unknown flag ${flag} in ${raw}`);
        }
    }
    assert.ok(Number.isInteger(count) && count >= 1 && Number.isInteger(players) && players >= 2 && players <= 256 &&
        Number.isInteger(size) && size >= 4 && size <= 255 && Number.isInteger(unchangedPct) && unchangedPct >= 0 && unchangedPct <= 100,
        `Invalid spec: ${raw}`);
    return { raw, count, players, size, unchangedPct, omit, delta };
}

async function play(relay, spec) {
    const { raw, count, players, size, unchangedPct, omit, delta } = spec;
    const build = createHash("sha256").update(raw + "/" + Math.random()).digest("hex");
    const rooms = Array.from({ length: count }, (_, i) => ({
        name: `m${count}-${players}-${size}-${unchangedPct}-${omit ? 1 : 0}-${delta ? 1 : 0}-${i}`,
        build, players, size, unchangedPct, omit, delta
    }));
    const url = "ws://127.0.0.1:" + relay.webSocketsPort;
    const workerCount = Math.min(WORKERS, count);
    const workers = Array.from({ length: workerCount }, (_, w) =>
        new Worker(new URL(import.meta.url), { workerData: { url, rooms: rooms.filter((_, i) => i % workerCount === w) } }));
    let failure, done = false;
    const hear = (worker, key) => new Promise((resolve, reject) => {
        worker.on("error", reject).on("message", m => key in m && resolve(m));
    });
    let granted = Promise.resolve();
    for (const worker of workers) {
        worker.on("error", e => failure = e);
        worker.on("message", m => {
            if (m.grant) granted = granted.then(async () => worker.postMessage({
                name: m.grant.name, ticket: (await relay.grant({ ...m.grant, ticks: 216000 })).ticket
            })).catch(e => failure = e);
        });
    }
    const fails = (async () => { while (!failure && !done) await wait(100); if (failure) throw failure; })();
    try {
        await Promise.race([Promise.all(workers.map(w => hear(w, "playing"))), fails]);
        await wait(SETTLE * 1000);
        const before = cpuSeconds(relay.pid), began = performance.now();
        const counted = workers.map(w => hear(w, "heard"));
        for (const w of workers) w.postMessage({ count: true });
        await Promise.race([wait(SECONDS * 1000), fails]);
        const status = await relay.status();
        for (const w of workers) w.postMessage({ count: false });
        const cpu = cpuSeconds(relay.pid) - before, seconds = (performance.now() - began) / 1000;
        const sums = (await Promise.all(counted)).reduce((a, b) => ({
            heard: a.heard + b.heard, bytes: a.bytes + b.bytes, missed: a.missed + b.missed,
            maxDecision: Math.max(a.maxDecision, b.maxDecision)
        }));
        for (const w of workers) w.postMessage({ leave: true });
        const seats = count * players;
        console.log(JSON.stringify({
            spec: raw, rooms: count, players, inputBytes: size, unchangedPct, omit, delta,
            cpuPercent: Math.round(1000 * cpu / seconds) / 10,
            cpuPercentPerRoom: Math.round(1000 * 100 * cpu / seconds / count) / 1000,
            ticksHeard: Math.round(1000 * sums.heard / (seats * RATE * SECONDS)) / 1000,
            missedPercent: Math.round(10000 * sums.missed / Math.max(1, sums.heard)) / 100,
            chargedMiBPerRoom: Math.round(100 * status.consensusReservedBytes / MiB / count) / 100,
            maxDecisionBytes: sums.maxDecision,
            kilobytesPerSecondPerPlayer: Math.round(sums.bytes / seats / SECONDS / 10) / 100,
            megabytesPerPlayerHour: Math.round(sums.bytes / seats / SECONDS * 3600 / 1e6)
        }));
        await wait(1500);
    } finally {
        done = true;
        await Promise.all(workers.map(w => w.terminate()));
    }
}

async function main() {
    const [binary, ...rawSpecs] = process.argv.slice(2);
    const specs = (rawSpecs.length ? rawSpecs : ["8x64x14", "8x64x14@60:omit"]).map(parseSpec);
    const maxSeats = Math.max(512, ...specs.map(s => s.count * s.players));
    const relay = await launchRelay({ binary, rooms: 200, seats: maxSeats, mib: 1024 });
    try {
        if (process.platform === "win32") execFileSync("powershell", ["-NoProfile", "-Command",
            `(Get-Process -Id ${relay.pid}).ProcessorAffinity = 5`], { windowsHide: true });
        else execFileSync("taskset", ["-a", "-p", "-c", "0,2", String(relay.pid)], { stdio: "ignore" });
        for (const spec of specs) await play(relay, spec);
    } finally { await relay.close(); }
}
