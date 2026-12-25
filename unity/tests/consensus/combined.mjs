// Real browser data channels (Pion), Cheetah UDP, consensus WebSocket
// and a player-hosted pair on the same production listener, all loopback.
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { createSocket } from "node:dgram";
import { once } from "node:events";
import { join, resolve } from "node:path";
import { setTimeout as wait } from "node:timers/promises";
import { combinedRelay } from "./combined-relay.mjs";

const [site, purrnet, gateway, pion] = process.argv.slice(2);
assert.ok(pion && process.env.PURR_HIDDEN === "1" && !process.env.PURR_EXTERNAL_DIRS && !process.env.FLY_APP_NAME);
const project = join(import.meta.dirname, "mixed");
execFileSync("dotnet", ["build", project, "-c", "Release", "-p:PurrNet=" + resolve(purrnet),
    "-p:RelaySite=" + resolve(site), "-v:q"],
    { timeout: 90000, windowsHide: true, stdio: "inherit" });
const r = await combinedRelay({ site, gateway });
const clean = [], ticks = 240, build = "a".repeat(64), name = "mixed", rooms = 8;
const timeout = AbortSignal.timeout(35000);

function inbox() {
    const queue = [];
    let pending, failure;
    function fail(err) { failure = err; pending?.reject(err); pending = undefined; }
    timeout.addEventListener("abort", () => fail(Error("Timed out waiting for the combined relay.")), { once: true });
    return {
        push(data) {
            if (pending) { pending.resolve(data); pending = undefined; }
            else queue.push(data);
        },
        fail,
        async read() {
            if (queue.length) return queue.shift();
            if (failure) throw failure;
            assert.equal(pending, undefined);
            pending = Promise.withResolvers();
            return pending.promise;
        },
    };
}

async function web() {
    const s = new WebSocket("ws://127.0.0.1:" + r.webSocketsPort);
    const box = inbox();
    clean.push(() => s.close());
    s.binaryType = "arraybuffer";
    s.onmessage = e => box.push(Buffer.from(e.data));
    s.onclose = () => box.fail(Error("WebSocket closed"));
    s.onerror = () => box.fail(Error("WebSocket failed"));
    await once(s, "open", { signal: timeout });
    return { ...box, send: data => s.send(data), close: () => s.close() };
}

// Exercise retransmission on the authenticated link. Drop real datagrams,
// never decisions above the transport. Leave the initial handshake alone.
async function lossyPort() {
    const socket = createSocket("udp4"), ip = "127.0.0.1";
    socket.bind(0, ip);
    await once(socket, "listening");
    let client, closed = false;
    clean.push(() => { closed = true; socket.close(); });
    const traffic = { up: 0, down: 0, dropped: 0 };
    socket.on("message", (packet, remote) => {
        if (remote.address !== ip) return;
        if (remote.port !== r.udpPortV2) client ??= remote.port;
        if (remote.port !== r.udpPortV2 && remote.port !== client) return;
        const up = remote.port === client;
        if (++traffic[up ? "up" : "down"] % 53 === 0) { ++traffic.dropped; return; }
        setTimeout(() => {
            if (!closed) socket.send(packet, up ? r.udpPortV2 : client, ip);
        }, 20);
    });
    return { port: socket.address().port, traffic };
}

async function peer(udp, address, port = r.udpPortV2) {
    const p = spawn(udp ? "dotnet" : resolve(pion),
        udp ? [join(project, "bin/Release/net8.0/Peer.dll"), String(port)] : [], {
            windowsHide: true, stdio: ["pipe", "pipe", "inherit"], timeout: 40000,
            env: Object.fromEntries(Object.entries(process.env).filter(([key]) =>
                /^(PATH|SystemRoot|TEMP|TMP|DOTNET_ROOT|HOME|USERPROFILE|LOCALAPPDATA|PURR_HIDDEN|PURR_EXTERNAL_DIRS)$/i.test(key))),
        });
    const box = inbox(), label = udp ? "UDP" : "WebRTC";
    clean.push(() => p.kill());
    p.stdin.on("error", box.fail);
    p.on("exit", code => box.fail(Error(label + " exited " + code)));
    function frame(type, body) {
        const message = Buffer.alloc(9 + body.length);
        message[0] = type; message[1] = 1;
        message.writeUInt32LE(body.length, 5);
        Buffer.from(body).copy(message, 9);
        p.stdin.write(message);
    }
    let bytes = Buffer.alloc(0);
    p.stdout.on("data", data => {
        bytes = Buffer.concat([bytes, data]);
        while (bytes.length >= 9) {
            const n = bytes.readUInt32LE(5);
            if (bytes.length < 9 + n) return;
            const kind = bytes[0], body = bytes.subarray(9, 9 + n);
            if (kind === 1) box.push("connected");
            else if (kind === 2 && body[0] === 2) box.push(body.subarray(1));
            else box.fail(Error(label + " unexpected response " + kind + " code " + body[0]));
            bytes = bytes.subarray(n + 9);
        }
    });
    frame(1, Buffer.from(address));
    assert.equal(await box.read(), "connected");
    return { ...box, send: data => frame(2, Buffer.concat([Buffer.of(2), data])), close: () => frame(3, Buffer.of(0)) };
}

async function legacy() {
    const roomName = "p:trial:legacy";
    async function enter(create, socket) {
        const reply = await r.request(create ? "/allocate_ws" : "/getJoinDetails", "GET", { name: roomName, region: "france" });
        assert.equal(reply.status, 200);
        const { secret } = await reply.json();
        socket.send(Buffer.from(JSON.stringify({ roomName, clientSecret: secret })));
        assert.deepEqual(await socket.read(), Buffer.of(3));
        return socket;
    }
    const host = await enter(true, await web()), clients = [];
    for (const socket of [await web(), await peer(true, "legacy"), await peer(false, r.webRtcUrl)]) {
        await enter(false, socket);
        const header = await host.read();
        assert.equal(header[0], 0);
        clients.push({ client: socket, header });
    }
    return async function exchange(i) {
        const { client, header } = clients[i % clients.length];
        const payload = Buffer.alloc(128, i & 255);
        // Even a payload that resembles a consensus hello stays on the
        // authenticated legacy connection. Datagram clients prepend delivery.
        if (i % 3 === 0) payload.write('{"protocol":2,');
        client.send(i % 3 === 0 ? payload : Buffer.concat([Buffer.of(2), payload]));
        header[0] = 2;
        assert.deepEqual(await host.read(), Buffer.concat([header, payload]));
        header[0] = 1;
        host.send(Buffer.concat([header, payload]));
        assert.deepEqual(await client.read(), payload);
    };
}

const request = create => r.grant({ name, build, create, ticks, players: 3 });
async function enter(link, grant, create) {
    link.send(Buffer.from(JSON.stringify({ protocol: 2, recovery: 3, room: grant.roomName, build, create,
        capacity: 3, ticket: grant.ticket, margin: 1 })));
    const proof = await link.read();
    assert.ok(proof[0] === 0x84 && proof.length === 33);
    const welcome = await link.read();
    assert.equal(welcome[0], 0x80);
    assert.equal(welcome[1], 3);
    assert.equal(welcome[2], 3);
    const offset = welcome.readUInt32LE(16);
    return { link, slot: welcome[3], offset };
}

async function play({ link, slot, offset }) {
    function input(tick) {
        if (tick >= ticks) return;
        const packet = Buffer.of(0x10, 0, 0, 0, 0, 10 + slot);
        packet.writeUInt32LE(tick, 1);
        link.send(packet);
    }
    const records = [];
    if (offset > 0) {
        let target = offset, last = false;
        while (!last) {
            const pull = Buffer.alloc(5);
            pull[0] = 0x15;
            pull.writeUInt32LE(records.length, 1);
            link.send(pull);
            if (records.length === target) {
                const update = await link.read();
                assert.equal(update[0], 0x87);
                target = update.readUInt32LE(1);
                last = update[37] === 1;
            }
            const until = Math.min(target, records.length + 128);
            while (records.length < until) {
                const row = await link.read();
                assert.equal(row[0], 0x81);
                records.push(row.subarray(10));
            }
        }
    }
    const lead = 8, start = records.length;
    for (let t = start; t < start + lead; ++t) input(t);
    let known = 0;
    for (let t = start; t < ticks; ++t) {
        const decision = await link.read();
        assert.equal(decision[0], 0x8a);
        records.push(decision.subarray(2));
        if (decision[1] !== 255) ++known;
        input(t + lead);
        const report = Buffer.alloc(13, 7);
        report[0] = 0x13; report.writeUInt32LE(t, 1);
        link.send(report);
    }
    const seal = await link.read();
    assert.equal(seal[0], 0x83);
    assert.ok(known > 0, "No timed inputs reached the sequencer");
    link.close();
    return { records, seal, start, known, slot };
}

try {
    assert.equal((await fetch(r.control + "/consensus/allocate")).status, 403);
    const exchange = await legacy();
    await exchange(0);
    const rtc = await peer(false, r.webRtcUrl);
    const first = await request(true);
    const loss = await lossyPort();
    const udp = await peer(true, first.udpTlsSha256, loss.port);
    const creator = await enter(udp, first, true);
    assert.equal(creator.slot, 0);
    const host = play(creator);
    await wait(300); // Make both guests recover history over their own links.
    const browser = play(await enter(rtc, await request(false), false));
    const socket = play(await enter(await web(), await request(false), false));
    // Fill the default room limit. Independent rooms are allowed to finish
    // after drain, and cannot steal a live seat or impersonate another room.
    const others = await Promise.all(Array.from({ length: rooms - 1 }, async (_, i) => {
        const grant = await r.grant({ name: "extra-" + i, build, create: true, players: 3, ticks });
        return enter(await web(), grant, true);
    }));
    const extra = Promise.all(others.map(play));
    await assert.rejects(() => r.grant({ name: "excess", build, create: true, players: 2, ticks }), /503|429/);
    const admin = action => r.request("/admin/" + action, "POST", { relay_instance_id: r.instanceId });
    assert.equal((await admin("drain")).status, 200);
    assert.equal((await admin("retire")).status, 409);
    const during = await r.status();
    assert.equal(during.consensusSockets, rooms + 2);
    assert.equal(during.roomCount, 1);
    assert.equal(during.consensusRooms, rooms);
    await assert.rejects(() => r.grant({ name: "blocked", build, create: true, players: 2, ticks: 60 }), /503/);
    const load = (async () => { for (let i = 0; i < 80; ++i) await exchange(i); })();
    const [a, b, c, completed] = await Promise.all([host, browser, socket, extra, load]);
    for (const other of completed) assert.equal(other.records.length, ticks);
    for (const other of [b, c]) {
        assert.ok(other.start > 0);
        assert.deepEqual(other.records, a.records);
        assert.deepEqual(other.seal, a.seal);
    }
    await exchange(999);
    while (!r.usage.size || (await r.status()).consensusRegistrations) await wait(20, undefined, { signal: timeout });
    assert.equal(r.usage.size, rooms);
    for (const bytes of r.usage.values()) assert.ok(bytes.every(n => n > 0));
    const final = await r.status();
    assert.equal(final.consensusRooms, 0);
    assert.equal(final.consensusReservedBytes, 0);
    assert.ok(loss.traffic.dropped >= 2);
    console.log(JSON.stringify({ ticks, rooms, traffic: loss.traffic, links: ["UDP", "WebRTC", "WebSocket"], firstLive: [a.start, b.start, c.start],
        inputsOnTime: [a.known, b.known, c.known], legacyRoundTrips: 82, accounted: r.usage.size }));
} finally {
    for (const release of clean.reverse()) release();
    await r.close();
}
