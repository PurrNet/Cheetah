// One peer per loopback link to PurrLay. Delay raw TCP reads in each
// direction without inspecting WebSocket frames, tickets or game messages.
import { once } from 'node:events';
import { createConnection, createServer } from 'node:net';

const host = '127.0.0.1';

function forward(source, target, seed, downlink, stats, started) {
    const queue = [];
    let timer, blocked = false, ended = false, reads = 0, bytes = 0, wire = 0, transferred = 0;
    const full = () => queue.length >= 128 || bytes >= 256 * 1024;
    function flush() {
        timer = undefined;
        if (target.destroyed) return;
        while (queue.length) {
            const wait = queue[0].due - performance.now();
            if (wait > 0) {
                timer = setTimeout(flush, Math.ceil(wait));
                break;
            }
            const { data } = queue.shift();
            bytes -= data.length;
            if (!target.write(data)) {
                blocked = true;
                target.once('drain', () => { blocked = false; flush(); });
                break;
            }
        }
        if (ended && !queue.length) target.end();
        else if (!ended && source.isPaused() && !full()) source.resume();
    }

    source.on('data', data => {
        const now = performance.now();
        seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
        let delay = 12 + seed % 25;
        let bulkStall = false;
        if (stats.game) {
            // Serialize the stream at 1.5 MiB/s each way. A stall inside a
            // snapshot must hold later bytes even when TCP merges many frames.
            delay = 28 + seed % 25;
            wire = Math.max(now, wire) + data.length * 1000 / (1536 * 1024);
            bulkStall = downlink && transferred < 65536 && transferred + data.length >= 65536;
            transferred += data.length;
            stats.game[downlink ? 'down' : 'up'] += data.length;
            if (bulkStall) stats.game.bulkStalls++;
        } else if (stats.upstream) {
            // Change only the outbound path so a client can still hear each
            // deadline promptly. Count the reads as scheduled, before FIFO drain.
            delay = 1;
            if (!downlink) {
                const elapsed = now - started;
                const phase = elapsed < 2000 ? 'initial' : elapsed < 6000 ? 'slow' : 'recovered';
                stats.upstream[phase].reads++;
                stats.upstream[phase].bytes += data.length;
                if (phase === 'slow') delay = 72 + seed % 29;
            }
        }
        stats.minDelayMs = Math.min(stats.minDelayMs, delay);
        stats.maxDelayMs = Math.max(stats.maxDelayMs, delay);
        // A lost TCP segment holds later bytes behind its retransmission. The
        // queue is FIFO even if a later read draws a shorter delay.
        const stall = bulkStall || (!stats.upstream && downlink && ++reads % 75 === 0);
        if (stall) stats.stalls++;
        queue.push({ data, due: (stats.game ? wire : now) + delay + (stall ? 130 : 0) });
        bytes += data.length;
        if (full()) source.pause();
        if (!timer && !blocked) flush();
    });
    source.once('end', () => {
        ended = true;
        if (!queue.length) target.end();
    });
    target.once('close', () => clearTimeout(timer));
}

export async function impairedLink(port, seed, profile) {
    if (!Number.isInteger(port) || port < 1 || port > 65535 ||
        !Number.isInteger(seed) || seed < 1 || seed > 0x7fffffff) throw Error('Invalid local link port or seed.');

    const stats = { minDelayMs: Infinity, maxDelayMs: 0, stalls: 0 };
    if (profile === 'game') {
        stats.game = { connections: 0, cuts: 0, bulkStalls: 0, up: 0, down: 0 };
    } else if (profile !== undefined) {
        if (profile !== 'changing') throw Error('Unknown local link profile.');
        stats.upstream = { initial: { reads: 0, bytes: 0 }, slow: { reads: 0, bytes: 0 },
            recovered: { reads: 0, bytes: 0 } };
    }
    const sockets = new Set(), relays = [];
    let failure, active;
    function fail(error) {
        failure ??= error;
        if (server.listening) server.close();
        for (const socket of sockets) socket.destroy();
    }

    // Keep the other direction open until its delayed tail and FIN have passed.
    const server = createServer({ allowHalfOpen: true }, client => {
        const started = performance.now();
        if (stats.game) {
            // A second socket is allowed only after an explicit cut.
            if (stats.game.connections !== stats.game.cuts || stats.game.connections >= 2) {
                client.destroy();
                fail(Error('Unexpected reconnect on the impaired link.'));
                return;
            }
            stats.game.connections++;
        } else server.close();
        const relay = createConnection({ host, port, allowHalfOpen: true });
        relays.push(new Promise(resolve => relay.once('close', resolve)));
        active = [client, relay];
        for (const socket of active) {
            sockets.add(socket);
            socket.once('close', () => sockets.delete(socket));
            socket.setNoDelay(true);
            socket.on('error', fail);
            socket.setTimeout(5000, () => fail(Error('Local link idle for five seconds.')));
        }
        forward(client, relay, seed, false, stats, started);
        forward(relay, client, ~seed, true, stats, started);
    });
    const closed = new Promise(resolve => server.once('close', resolve));
    server.listen(0, host);
    await once(server, 'listening');
    server.on('error', fail);
    return {
        port: server.address().port,
        cut() {
            if (!stats.game || stats.game.cuts || !active || active.some(s => s.destroyed)) return false;
            stats.game.cuts++;
            for (const socket of active) socket.destroy();
            return true;
        },
        async close() {
            if (server.listening) server.close();
            const limit = setTimeout(() => fail(Error('Local link did not drain in two seconds.')), 2000);
            try {
                await closed;
                await Promise.all(relays);
                if (failure) throw failure;
                if (!stats.maxDelayMs) stats.minDelayMs = 0;
                return stats;
            } finally { clearTimeout(limit); }
        }
    };
}
