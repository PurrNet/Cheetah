// Two real sockets per room. Only the test driver has the tickets. No balancer, URLs or project keys.
import { createHash } from 'node:crypto';

const ticks = 600, rate = 60, lead = 5, inputBytes = 9;
const hex = value => typeof value === 'string' && /^[0-9a-f]+$/i.test(value);

// Verify the entire cr_append record for this input-only run. The two joins can arrive in either
// order. Checking all inputs on both sockets catches a frame copied to a different room or slot.
function checkRecord(record, room, tick) {
    let at = 0;
    // The expected tick fits in one or two canonical base-128 bytes.
    if (record[at++] !== (tick < 128 ? tick : 128 | (tick & 127)) ||
        (tick >= 128 && record[at++] !== (tick >> 7))) throw Error('out-of-order tick');
    if (record[at++] !== (tick === 0 ? 2 : 0)) throw Error('unexpected membership change');
    if (!tick) {
        const first = record[at + 1];
        if (record[at] !== 0 || first > 1 || record[at + 2] !== 0 || record[at + 3] !== 1 - first)
            throw Error('expected two distinct joins');
        at += 4;
    }
    const late = record[at++];
    if (late > 3) throw Error('invalid late mask');
    for (let player = 0; player < 2; player++) {
        if (late & (1 << player)) continue;
        if (record[at++] !== inputBytes || record.readUInt32LE(at) !== room ||
            record[at + 4] !== player || record.readUInt32LE(at + 5) !== tick)
            throw Error('incorrect room, player or tick in echoed input');
        at += inputBytes;
    }
    if (record[at++] !== 0 || at !== record.length) throw Error('unexpected command or trailing data');
    return late;
}

export async function stress(port, rooms, seed, build) {
    if (!Number.isInteger(port) || port < 1 || port > 65535) throw Error('invalid local PurrLay port');
    if (!Number.isInteger(seed) || seed < 0 || seed > 0xffffffff || !hex(build)) throw Error('invalid start');
    if (!Array.isArray(rooms) || !rooms.length ||
        rooms.some(r => !r || typeof r.room !== 'string' || !r.room || !Array.isArray(r.tickets) ||
            r.tickets.length !== 2 || !r.tickets.every(hex) || r.tickets[0] === r.tickets[1]) ||
        new Set(rooms.map(r => r.room)).size !== rooms.length) throw Error('expected distinct two-player rooms');

    const url = `ws://127.0.0.1:${port}/`;
    const peers = rooms.length * 2, samples = new Float64Array(peers * ticks);
    const sockets = [], started = performance.now();
    let frames = 0, accepted = 0, late = 0, bytesSent = 0, bytesReceived = 0, timeout;

    function connect(id, slot) {
        const { room, tickets } = rooms[id];
        const opened = performance.now();
        const ws = new WebSocket(url);
        sockets.push(ws);
        ws.binaryType = 'arraybuffer';
        const sent = new Float64Array(ticks), hash = createHash('sha256');
        let next = 0, submitted = 0, welcomed = false, finished = false, echoed = 0;

        function send(data) {
            ws.send(data);
            bytesSent += data.byteLength;
        }

        function fill() {
            while (submitted < ticks && submitted < next + lead) {
                const packet = Buffer.allocUnsafe(5 + inputBytes);
                packet[0] = 0x10;
                packet.writeUInt32LE(submitted, 1);
                packet.writeUInt32LE(id, 5);
                packet[9] = slot;
                packet.writeUInt32LE(submitted, 10);
                sent[submitted++] = performance.now();
                send(packet);
            }
        }

        return new Promise((resolve, reject) => {
            const fail = why => reject(Error(`stress room ${id} slot ${slot} tick ${next}: ${why}`));
            ws.onopen = () => {
                try {
                    send(Buffer.from(JSON.stringify({ protocol: 1, room, ticket: tickets[slot], build })));
                } catch { fail('failed to send hello'); }
            };
            ws.onerror = () => fail('WebSocket error');
            ws.onclose = () => { if (!finished) fail('disconnected before finish'); };
            ws.onmessage = ({ data }) => {
                try {
                    if (!(data instanceof ArrayBuffer)) throw Error('expected a binary message');
                    const packet = Buffer.from(data);
                    bytesReceived += packet.length;
                    if (!welcomed) {
                        if (packet.length !== 20 || packet[0] !== 0x80 || packet[1] !== 1 ||
                            packet[2] !== 2 || packet[3] !== slot || packet.readUInt32LE(4) !== seed ||
                            packet.readUInt32LE(8) !== ticks || packet.readUInt32LE(12) !== rate ||
                            packet.readUInt32LE(16) !== 0) throw Error('invalid welcome');
                        welcomed = true;
                        fill();
                    } else if (next < ticks) {
                        if (packet[0] !== 0x82) throw Error('expected live frame');
                        const record = packet.subarray(1);
                        const missing = checkRecord(record, id, next);
                        hash.update(record);
                        if (missing & (1 << slot)) late++;
                        else {
                            samples[accepted++] = performance.now() - sent[next];
                            echoed++;
                        }
                        frames++;
                        next++;
                        fill();
                    } else {
                        if (packet.length !== 33 || packet[0] !== 0x83) throw Error('expected finish');
                        const digest = hash.digest();
                        if (!packet.subarray(1).equals(digest)) throw Error('wrong archive digest');
                        if (!echoed) throw Error('no inputs reached the room');
                        if (performance.now() - opened < (ticks - 1) * 1000 / rate)
                            throw Error('room clock ran faster than real time');
                        finished = true;
                        resolve(digest);
                    }
                } catch (error) { fail(error.message); }
            };
        });
    }

    try {
        const run = Promise.all(rooms.map(async (_, i) => {
            const [a, b] = await Promise.all([connect(i, 0), connect(i, 1)]);
            if (!a.equals(b)) throw Error(`stress room ${i} has divergent histories`);
        }));
        await Promise.race([run, new Promise((_, reject) => {
            timeout = setTimeout(() => reject(Error(`stress timed out at ${frames}/${peers * ticks} frames`)), 30000);
        })]);
        const elapsedMs = Math.round(performance.now() - started);
        if (frames !== peers * ticks || accepted + late !== frames) throw Error('incomplete stress run');
        const values = samples.subarray(0, accepted).sort();
        const percentile = p => Math.round(values[Math.ceil(p * accepted) - 1] * 100) / 100;
        return { rooms: rooms.length, peers, ticks: ticks * rooms.length, frames, elapsedMs,
            accepted, late, p50Ms: percentile(0.5), p95Ms: percentile(0.95), bytesSent, bytesReceived };
    } finally {
        clearTimeout(timeout);
        for (const ws of sockets) ws.close();
    }
}
