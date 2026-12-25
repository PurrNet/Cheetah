// The two native games own their worlds and report each closed tick. Only
// the supervisor can request a seal, after a separate run from the seed.
import { spawnSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { on, once } from 'node:events';
import { createInterface } from 'node:readline';

const digest = bytes => createHash('sha256').update(bytes).digest('hex');
const limit = 600;

async function play({ port, room, seed, game, frames, start, hello }, slot, signal) {
    const child = start(game, [...frames, '--play-finish', String(slot), String(seed)], 20000);
    const exited = once(child, 'close');
    const lines = createInterface({ input: child.stdout })[Symbol.asyncIterator]();
    async function read() {
        const { done, value } = await lines.next();
        if (done) throw Error(`Player ${slot} stopped before finishing.`);
        return JSON.parse(value);
    }
    const { input } = await read();
    if (!/^(?:[a-f0-9]{2}){1,64}$/.test(input)) throw Error('Invalid generated input.');
    const sample = Buffer.concat([Buffer.alloc(5), Buffer.from(input, 'hex')]);
    sample[0] = 0x10;
    // Vary the start of the sprint. The actual finish depends on when its
    // input is accepted and on what the game does with that input.
    let next = 60 + seed % 120, sent = 0, received = 0;
    const socket = new WebSocket(`ws://127.0.0.1:${port}/`);
    socket.binaryType = 'arraybuffer';
    const messages = on(socket, 'message', { signal, close: ['close'] });
    const send = bytes => { socket.send(bytes); sent += bytes.length; };
    const records = [];
    try {
        await once(socket, 'open', { signal });
        send(Buffer.from(JSON.stringify(hello(room, slot))));
        let welcomed = false;
        for await (const [message] of messages) {
            const packet = Buffer.from(message.data);
            received += packet.length;
            if (!welcomed) {
                if (packet.length !== 20 || packet[0] !== 0x80 || packet[1] !== 1 || packet[2] !== 2 ||
                    packet[3] !== slot || packet.readUInt32LE(4) !== seed || packet.readUInt32LE(8) !== limit ||
                    packet.readUInt32LE(12) !== 60 || packet.readUInt32LE(16) !== 0)
                    throw Error('Invalid early-finish welcome.');
                welcomed = true;
                continue;
            }
            if (packet[0] !== 0x82 || records.length >= limit) throw Error('Expected a live tick before the room limit.');
            const record = packet.subarray(1);
            records.push(record);
            const size = Buffer.alloc(4);
            size.writeUInt32LE(record.length);
            child.stdin.write(Buffer.concat([size, record]));
            const result = await read();
            if (result.tick !== records.length - 1 || !/^[a-f0-9]{16}$/.test(result.hash))
                throw Error('Missing world hash or incorrect applied tick.');
            const report = Buffer.alloc(13);
            report[0] = 0x13;
            report.writeUInt32LE(result.tick, 1);
            report.writeBigUInt64LE(BigInt('0x' + result.hash), 5);
            send(report);
            if (result.digest) {
                const closed = once(socket, 'close', { signal });
                socket.close(1000);
                child.stdin.end();
                await closed;
                if (socket.bufferedAmount || (await exited)[0] !== 0 || !(await lines.next()).done)
                    throw Error('Incomplete final report or duplicate outcome.');
                return { result, records, sent, received };
            }
            while (next < limit && next < records.length + 8) {
                sample.writeUInt32LE(next++, 1);
                send(sample);
            }
        }
        throw Error('Connection lost before the game finished.');
    } finally {
        socket.close(1000);
        await messages.return();
    }
}

export async function finishRoom(context) {
    const { room, seed, build, game, frames, options, host, read } = context;
    const signal = AbortSignal.any([context.signal, AbortSignal.timeout(20000)]);
    const peers = await Promise.all([play(context, 0, signal), play(context, 1, signal)]);
    // A player's prefix is only a candidate. No claim about its length, the
    // winner or any world hash is passed to the independent simulation.
    const records = peers[0].records;
    const bytes = Buffer.concat(records);
    function replay(data, id = build, seal = digest(data)) {
        const header = Buffer.alloc(68);
        header.writeUInt32LE(seed);
        header.write(id, 4, 'hex');
        header.write(seal, 36, 'hex');
        return spawnSync(game, [...frames, '--verify-finish'], {
            ...options, input: Buffer.concat([header, data]), timeout: 10000
        });
    }
    const verified = replay(bytes);
    if (verified.status !== 0) throw Error('Independent replay could not establish the finish.');
    const { ticks, winner, score, hash, hashes } = JSON.parse(verified.stdout);
    const seal = digest(bytes);
    if (ticks !== records.length || ticks >= limit || hashes.length !== ticks || hash !== hashes.at(-1) ||
        winner !== 2 || score !== 5) throw Error('Unexpected game outcome.');
    for (const { result, records: seen } of peers) {
        if (seen.length !== ticks || result.hash !== hash || result.winner !== winner || result.score !== score ||
            result.digest !== seal || !bytes.equals(Buffer.concat(seen))) throw Error('Players disagree with replay.');
    }
    host.stdin.end(`finish ${ticks} ${seal}\n`);
    const row = await read('result');
    const reports = Buffer.from(row.reporters, 'base64'), first = Buffer.from(row.hashes, 'base64');
    if (row.room !== room.room || row.seed !== seed || row.build !== build || row.digest !== seal ||
        !Buffer.from(row.record, 'base64').equals(bytes) || row.dispute !== null || row.reports !== 2 * ticks ||
        reports.length !== ticks || first.length !== 8 * ticks || row.bytesIn !== peers[0].sent + peers[1].sent ||
        row.bytesOut < peers[0].received + peers[1].received)
        throw Error('PurrLay could not corroborate the verified prefix.');
    for (let t = 0; t < ticks; t++) {
        if (reports[t] !== 3 || first.readBigUInt64LE(t * 8) !== BigInt('0x' + hashes[t]))
            throw Error(`The reports at tick ${t} disagree with replay.`);
    }
    // Append a well-formed next tick with both players late. Neither this
    // extension nor a short record may pass, even with a recomputed digest.
    const number = ticks < 128 ? [ticks] : [(ticks & 127) | 128, ticks >>> 7];
    const extra = Buffer.from([...number, 0, 3, 0]);
    if (replay(Buffer.concat(records.slice(0, -1))).status !== 1 ||
        replay(Buffer.concat([bytes, extra])).status !== 1 ||
        replay(bytes, '0'.repeat(64)).status !== 1 || replay(bytes, build, '0'.repeat(64)).status !== 1)
        throw Error('The verifier accepted an invalid finish record.');
    return { players: 2, seed, ticks, limit, winner, score, hash, reports: row.reports, recordBytes: bytes.length };
}
