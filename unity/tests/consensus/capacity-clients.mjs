// Synthetic players for the combined relay capacity check. Open only local
// sockets, with private grants issued by the fixture's control endpoint.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { once } from "node:events";
import { setTimeout as wait } from "node:timers/promises";

const now = () => performance.now();
export const lead = 3, inputBytes = 16, checkpointBytes = 8192;

async function connect(relay) {
    const socket = new WebSocket("ws://127.0.0.1:" + relay.webSocketsPort);
    socket.binaryType = "arraybuffer";
    const queue = [];
    let reader, failure;
    socket.onmessage = ({ data }) => {
        const packet = Buffer.from(data);
        if (reader) { reader.resolve(packet); reader = null; }
        else queue.push(packet);
    };
    socket.onerror = socket.onclose = () => {
        failure = Error("Local relay connection lost");
        reader?.reject(failure);
    };
    await once(socket, "open", { signal: AbortSignal.timeout(5000) });
    return {
        read() {
            if (queue.length) return queue.shift();
            if (failure) throw failure;
            assert.ok(!reader);
            reader = Promise.withResolvers();
            return reader.promise;
        },
        send: data => socket.send(data),
        close: () => socket.close(),
    };
}

export async function legacyPair(relay, id) {
    const roomName = "p:trial:legacy-" + id;
    async function enter(create) {
        const reply = await relay.request(create ? "/allocate_ws" : "/getJoinDetails", "GET",
            { name: roomName, region: "france" });
        assert.equal(reply.status, 200);
        const { secret } = await reply.json();
        const peer = await connect(relay);
        peer.send(Buffer.from(JSON.stringify({ roomName, clientSecret: secret })));
        assert.deepEqual(await peer.read(), Buffer.of(3));
        return peer;
    }
    const host = await enter(true), client = await enter(false);
    const header = await host.read();
    assert.equal(header[0], 0);
    header[0] = 2;
    function payload(sequence) {
        const packet = Buffer.alloc(128, id);
        packet.writeUInt32LE(sequence);
        return packet;
    }
    return {
        send: sequence => client.send(payload(sequence)),
        async echo(ticks) {
            for (let i = 0; i < ticks; i++) {
                const packet = await host.read();
                assert.deepEqual(packet.subarray(0, header.length), header);
                assert.deepEqual(packet.subarray(header.length), payload(i));
                packet[0] = 1;
                host.send(packet);
            }
        },
        async receive(sent, times) {
            for (let i = 0; i < sent.length; i++) {
                const packet = await client.read();
                times.push(now() - sent[i]);
                assert.deepEqual(packet, payload(i));
            }
        },
        async close() {
            // Let the host observe departure before it closes. Closing both
            // at once can deliberately hold the room for host migration.
            client.close();
            header[0] = 1;
            assert.deepEqual(await host.read(), header);
            host.close();
        },
    };
}

export async function legacyTraffic(pairs, ticks) {
    const start = now(), roundTrips = [], lag = [];
    const sent = new Float64Array(ticks);
    async function send() {
        // Keep sending at 60 Hz even if an earlier echo is still in flight.
        for (let i = 0; i < ticks; i++) {
            const due = start + i * 1000 / 60;
            if (now() < due) await wait(due - now());
            sent[i] = now();
            lag.push(Math.max(0, sent[i] - due));
            for (const pair of pairs) pair.send(i);
        }
    }
    await Promise.all([send(), ...pairs.flatMap(pair => [pair.echo(ticks), pair.receive(sent, roundTrips)])]);
    return { roundTrips, lag, end: sent.at(-1) };
}

// Each payload carries its tick and its seat. Reconstruct the active inputs
// independently on each link, including the late mask and per-socket margin.
function check(packet, tick, players, slot) {
    assert.equal(packet[0], 0x8a);
    const record = packet.subarray(2);
    let at = 0, number = 0;
    do { number |= (record.readUInt8(at) & 127) << (at * 7); } while (record[at++] & 128);
    assert.equal(number, tick);
    const joins = record[at++];
    assert.equal(joins, tick === 0 ? players : 0);
    for (let i = 0; i < joins; i++) {
        assert.equal(record[at++], 0);
        assert.equal(record[at++], i);
    }
    const late = record[at++];
    assert.ok(late < (1 << players));
    for (let i = 0; i < players; i++) {
        if (late & (1 << i)) continue;
        assert.equal(record[at++], inputBytes);
        assert.equal(record.readUInt32LE(at), tick);
        assert.equal(record[at + 4], i);
        at += inputBytes;
    }
    assert.equal(record[at++], 0);
    assert.equal(at, record.length);
    const missed = !!(late & (1 << slot));
    assert.equal(packet[1] === 255, missed);
    return { missed, record };
}

async function play(link, slot, { ticks, players }) {
    const sent = new Float64Array(ticks), times = [], checkpoints = new Map(), late = [];
    function input(tick) {
        const payload = Buffer.alloc(inputBytes, slot);
        payload.writeUInt32LE(tick);
        sent[tick] = now();
        return payload;
    }
    for (let t = 0; t < lead; t++) link.send(Buffer.concat([Buffer.of(0x10, t, 0, 0, 0), input(t)]));
    let chain = Buffer.alloc(32), firstClose = Infinity;
    const uploads = [];
    for (let t = 0; t < ticks;) {
        const packet = await link.read();
        const received = now();
        if (packet[0] === 0x85) {
            const boundary = packet.readUInt32LE(1);
            assert.ok(boundary > 0 && boundary <= t && boundary % 300 === 0);
            assert.deepEqual(packet.subarray(5, 13), checkpoints.get(boundary));
            for (let offset = 0; offset < checkpointBytes; offset += 1024) {
                const part = Buffer.alloc(13 + 1024, slot);
                part[0] = 0x14;
                part.writeUInt32LE(boundary, 1);
                part.writeUInt32LE(checkpointBytes, 5);
                part.writeUInt32LE(offset, 9);
                link.send(part);
            }
            uploads.push(boundary);
            continue;
        }
        const result = check(packet, t, players, slot);
        // Both local processes share one monotonic clock. The earliest
        // observed arrival phase is an upper bound on the close phase.
        // A send after that bound was already late before it reached I/O.
        firstClose = Math.min(firstClose, received - t * 1000 / 60);
        if (result.missed) late.push(t);
        else if (t >= lead) times.push(received - sent[t]); // Exclude the opening countdown.
        chain = createHash("sha256").update(chain).update(result.record).digest();
        if ((t + 1) % 300 === 0) checkpoints.set(t + 1, chain.subarray(0, 8));
        // A report and the next input share a negotiated protocol 3 batch.
        if (t + lead < ticks) {
            const batch = Buffer.alloc(18 + inputBytes);
            batch[0] = 0x17;
            batch[1] = 2;
            batch.writeUIntLE(t, 3, 3);
            chain.copy(batch, 6, 0, 8);
            batch[14] = inputBytes;
            batch.writeUIntLE(t + lead, 15, 3);
            input(t + lead).copy(batch, 18);
            link.send(batch);
        } else {
            const report = Buffer.alloc(13);
            report[0] = 0x13;
            report.writeUInt32LE(t, 1);
            chain.copy(report, 5, 0, 8);
            link.send(report);
        }
        t++;
    }
    assert.deepEqual(await link.read(), Buffer.concat([Buffer.of(0x83), chain]));
    link.close();
    const lateSendSlack = late.map(t => firstClose + t * 1000 / 60 - sent[t]);
    return { chain, lateSendSlack, firstSecondMissed: late.filter(t => t < 60).length, times, uploads };
}

export async function room(relay, spec) {
    const { name, build, players, ticks } = spec;
    const slots = new Set(), joins = [];
    let seed;
    async function enter(create) {
        const start = now();
        const { ticket } = await relay.grant({ ...spec, create });
        const link = await connect(relay);
        link.send(Buffer.from(JSON.stringify({ protocol: 2, recovery: 3, room: name, build, create,
            capacity: players, ticket, margin: 1, ready: 1, batch: 1, snapshotBytes: 8388608 })));
        const proof = await link.read();
        assert.ok(proof[0] === 0x84 && proof.length === 34 && proof[33] === 1);
        const welcome = await link.read();
        joins.push(now() - start);
        assert.deepEqual(welcome.subarray(0, 3), Buffer.of(0x80, 3, players));
        const slot = welcome[3];
        assert.ok(slot < players && !slots.has(slot) && (slot === 0) === create);
        slots.add(slot);
        seed ??= welcome.readUInt32LE(4);
        assert.equal(welcome.readUInt32LE(4), seed);
        assert.equal(welcome.readUInt32LE(8), ticks);
        assert.equal(welcome.readUInt32LE(12), 60);
        assert.equal(welcome.readUInt32LE(16), 0, "A guest missed warmup. Check driver or relay saturation.");
        return { link, slot };
    }
    const host = await enter(true);
    const results = await Promise.all([play(host.link, host.slot, spec),
        ...Array.from({ length: players - 1 }, async () => {
            const guest = await enter(false);
            return play(guest.link, guest.slot, spec);
        })]);
    for (const result of results) assert.deepEqual(result.chain, results[0].chain);
    // The relay asks one player for a world at a mark, and none while the seed and the ticks since are all
    // a late player needs (relay/CONSENSUS-INTEGRATED.md), so a short room may be asked for none.
    const marks = results.flatMap(r => r.uploads);
    assert.equal(new Set(marks).size, marks.length, `The relay asked two players for one world: marks ${marks.join(", ")}.`);
    assert.ok(marks.length <= Math.floor((ticks - 1) / 300), `The relay asked for ${marks.length} worlds in ${ticks} ticks.`);
    return { joins, results };
}
