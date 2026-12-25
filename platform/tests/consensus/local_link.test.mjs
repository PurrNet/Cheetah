import assert from 'node:assert/strict';
import { once } from 'node:events';
import { createConnection, createServer } from 'node:net';
import test from 'node:test';
import { impairedLink } from './local_link.mjs';

const host = '127.0.0.1';

async function echo(t, profile) {
    const relay = createServer({ allowHalfOpen: true }, socket => {
        assert.equal(socket.remoteAddress, host);
        socket.setNoDelay(true);
        socket.on('data', data => socket.write(data));
        socket.once('end', () => socket.end('!'));
    });
    relay.listen(0, host);
    await once(relay, 'listening');
    let link, peer;
    t.after(async () => {
        peer?.destroy();
        relay.close();
        await link?.close().catch(() => {});
    });
    link = await impairedLink(relay.address().port, 1234, profile);
    peer = createConnection({ port: link.port, host, noDelay: true });
    await once(peer, 'connect');
    return {
        peer, link,
        // Wait for each echo so TCP cannot merge independent test reads.
        async ping(value) {
            const payload = Buffer.from([value]);
            peer.write(payload);
            assert.deepEqual((await once(peer, 'data'))[0], payload);
        },
        async finish() {
            peer.end();
            const [[trailer], stats] = await Promise.all([once(peer, 'data'), link.close()]);
            assert.equal(trailer.toString(), '!');
            return stats;
        }
    };
}

test('default link delays the 75th downlink read and drains the final trailer', { timeout: 30000 }, async t => {
    const { ping, finish } = await echo(t);
    for (let i = 1; i < 75; i++) await ping(i);
    const start = performance.now();
    await ping(75);
    assert.ok(performance.now() - start >= 130);
    assert.deepEqual(await finish(), { minDelayMs: 12, maxDelayMs: 36, stalls: 1 });
});

test('changing link keeps receiving promptly while the outbound path slows and recovers', { timeout: 30000 }, async t => {
    // Skip the idle periods between phases. Each scheduled read still waits its real delay.
    const clock = performance.now.bind(performance);
    let offset = 0;
    t.mock.method(performance, 'now', () => clock() + offset);
    const { ping, finish } = await echo(t, 'changing');
    await ping(1);
    offset = 2200;
    const start = clock();
    await ping(2);
    assert.ok(clock() - start >= 85); // Second outbound read for seed 1234.
    offset = 6200;
    for (let i = 3; i <= 75; i++) await ping(i);
    assert.deepEqual(await finish(), {
        minDelayMs: 1, maxDelayMs: 85, stalls: 0,
        upstream: { initial: { reads: 1, bytes: 1 }, slow: { reads: 1, bytes: 1 },
            recovered: { reads: 73, bytes: 73 } }
    });
});

test('a bulk transfer keeps its exact byte order across bounded queues and FIN', { timeout: 10000 }, async t => {
    const { peer, link } = await echo(t, 'changing');
    const payload = Buffer.alloc(1024 * 1024 + 17);
    for (let i = 0; i < payload.length; i++) payload[i] = i % 251;
    const received = [];
    peer.on('data', data => received.push(data));
    peer.end(payload);
    await once(peer, 'end');
    const { upstream } = await link.close();
    assert.ok(Buffer.concat(received).equals(Buffer.concat([payload, Buffer.from('!')])));
    const phases = Object.values(upstream);
    assert.equal(phases.reduce((n, p) => n + p.bytes, 0), payload.length);
    assert.ok(phases.reduce((n, p) => n + p.reads, 0) > 1);
});

test('a cut drops queued bytes, then a fresh connection drains the throttled snapshot in order',
    { timeout: 15000 }, async t => {
    const { peer, link, ping } = await echo(t, 'game');
    await ping(1);
    // Windows can return a reset for the pending write instead of EOF.
    const closed = new Promise(resolve => peer.once('close', resolve));
    peer.once('error', error => assert.equal(error.code, 'ECONNRESET'));
    peer.write(Buffer.from('old connection'));
    assert.ok(link.cut());
    await closed;
    assert.equal(link.cut(), false);
    const again = createConnection({ port: link.port, host, noDelay: true });
    t.after(() => again.destroy());
    const payload = Buffer.alloc(512 * 1024 + 17);
    for (let i = 0; i < payload.length; i++) payload[i] = i % 251;
    const received = [];
    again.on('data', data => received.push(data));
    const started = performance.now();
    again.end(payload);
    await once(again, 'end');
    const { game, minDelayMs, maxDelayMs } = await link.close();
    assert.ok(performance.now() - started >= 333, 'The sender must observe the throughput limit');
    assert.ok(Buffer.concat(received).equals(Buffer.concat([payload, Buffer.from('!')])));
    assert.equal(game.connections, 2);
    assert.equal(game.cuts, 1);
    assert.equal(game.bulkStalls, 1);
    assert.ok(game.down >= payload.length && game.up >= payload.length);
    assert.ok(minDelayMs >= 28 && minDelayMs < maxDelayMs && maxDelayMs <= 52);
});

test('invalid endpoints and profiles fail before listening, unused links close twice', async () => {
    await assert.rejects(impairedLink('example.com', 1), /port or seed/);
    await assert.rejects(impairedLink(65536, 1), /port or seed/);
    await assert.rejects(impairedLink(1, 0), /port or seed/);
    await assert.rejects(impairedLink(1, 1, 'other'), /profile/);
    const link = await impairedLink(1, 1);
    assert.deepEqual(await link.close(), { minDelayMs: 0, maxDelayMs: 0, stalls: 0 });
    assert.deepEqual(await link.close(), { minDelayMs: 0, maxDelayMs: 0, stalls: 0 });
});
