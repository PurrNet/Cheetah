// The players of consensus_rooms.mjs on PurrLay itself, on this machine: the website's own handler for a Consensus room
// and a relay built from its repository, everything on 127.0.0.1. For a machine that has them; no test runs it. Each
// player's WebSocket goes through a proxy here, which reads what was said both ways and can lose a connection.
//
//   node consensus_purrlay.mjs <purrnet-website> <purr_platform_consensus_rooms> [--links | --udp | --seats | --web <browser> <gateway>]
//
// With --links it plays rooms of two instead, all at once, whose guest is on a slow, uneven or lossy link: the proxy holds
// what they say and hear. It prints how many of each guest's inputs the relay had too late, and fails where most
// still are at the end, or where one too far to play isn't told so. With --udp the tickets name the relay's UDP port, and
// two players meet, leave and come back over that, with nothing said on a WebSocket. With --web they do so over WebRTC, as
// pages in that Chrome or Edge, the program being the web's (.html), on the relay's own gateway (built with Go).
// With --seats the program is one of consensus_rooms.purr with maxPlayers = 3, whose rooms run out of seats: whoever comes
// then has the seat of a player who left.

import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { randomBytes } from 'node:crypto';
import { once } from 'node:events';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { connect, createServer as createTcp } from 'node:net';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { createInterface } from 'node:readline';
import { pathToFileURL } from 'node:url';

import { combinedRelay } from '../../unity/tests/consensus/combined-relay.mjs';
import { openPlayers } from './consensus_page.mjs';

const [site, program, mode, browser, gateway] = process.argv.slice(2), links = mode === '--links', udp = mode === '--udp', web = mode === '--web', seats = mode === '--seats';
const { handleConsensus } = await import(pathToFileURL(resolve(site, 'src/lib/server/relay-balancer/consensus.ts')));
const project = 'pk_pub_' + randomBytes(32).toString('hex'), rooms = new Set();
const children = [], servers = [];
let relay;
const page = web ? await openPlayers(browser, program, join(tmpdir(), 'purrlay-players')) : null;
const deadline = setTimeout(() => { console.log('FAILED: it took over a minute and a half'); stop(1); }, 90000);

async function stop(code) {
    clearTimeout(deadline);
    for (const child of children) child.kill();
    await page?.close();
    await relay?.close();
    for (const server of servers) server.close();
    process.exit(code);
}

async function serve(answer) {
    const server = createServer((request, response) => {
        // A page asks from another address than this one's
        if (web) response.setHeader('access-control-allow-origin', '*').setHeader('access-control-allow-headers', '*');
        return request.method === 'OPTIONS' ? response.end() : answer(request, response);
    });
    servers.push(server);
    server.listen(0, '127.0.0.1');
    await once(server, 'listening');
    return 'http://127.0.0.1:' + server.address().port;
}

function player(name, url, args, steps, quiet, more = []) {
    args = ['--hosting', 'consensus', ...args, ...more, '--', ...steps];
    const child = page ? page.player(args, url, project) : spawn(program, args,
        { stdio: ['ignore', 'pipe', 'inherit'], env: { ...process.env, PURR_RELAY: url, PURR_PROJECT_KEY: project } });
    children.push(child);
    const lines = [], waiting = [];
    createInterface({ input: child.stdout }).on('line', line => {
        if (!quiet || line.startsWith('FAIL')) console.log(`${name}: ${line}`);
        lines.push(line);
        for (const w of waiting) w(line);
        if (line.startsWith('FAIL')) stop(1);
    });
    return Object.assign(pattern => new Promise(found => {
        const test = line => {
            const m = pattern.exec(line);
            if (m) found(m);
        };
        lines.forEach(test);
        waiting.push(test);
    }), { lines, child });
}

// The build's number, which the relay of a test is started for: a room it isn't registered in says it
const unknown = await serve((request, response) => response.writeHead(428).end());
const [, build] = await player('build', unknown, ['--region', 'local'], ['registers', 'open', 'register:No.', 'gone'])(/^register (\w{64})/);

// The binary messages of one way of a WebSocket, after its upgrade
function messages(heard) {
    let bytes = Buffer.alloc(0), upgraded = false;
    return chunk => {
        bytes = Buffer.concat([bytes, chunk]);
        if (!upgraded) {
            const end = bytes.indexOf('\r\n\r\n');
            if (end < 0) return;
            bytes = bytes.subarray(end + 4);
            upgraded = true;
        }
        while (bytes.length >= 2) {
            let size = bytes[1] & 127, at = 2;
            if (size === 126) [size, at] = bytes.length < 4 ? [Infinity, 4] : [bytes.readUInt16BE(2), 4];
            else if (size === 127) [size, at] = bytes.length < 10 ? [Infinity, 10] : [Number(bytes.readBigUInt64BE(2)), 10];
            const key = at, masked = (bytes[1] & 128) !== 0;
            if (masked) at += 4;
            if (bytes.length < at + size) return;
            const message = Buffer.from(bytes.subarray(at, at + size));
            if (masked) for (let i = 0; i < size; i++) message[i] ^= bytes[key + (i & 3)];
            if ((bytes[0] & 15) === 2) heard(message);
            bytes = bytes.subarray(at + size);
        }
    };
}

relay = await combinedRelay({ site, gateway, seats: links ? 1024 : 128, rooms: 16, mib: links ? 1024 : 384 }); // A room of the game takes 64 seats
const secret = relay.secret;
const connections = []; // In the order the players connected: what each said, what it heard, and how to lose it
const proxy = createTcp(player => {
    const toRelay = connect(relay.webSocketsPort, '127.0.0.1');
    const c = { said: [], heard: [], lose: () => { player.destroy(); toRelay.destroy(); } };
    connections.push(c);
    if (links) return onLink(c, player, toRelay);
    player.on('data', messages(m => c.said.push(m)));
    toRelay.on('data', messages(m => c.heard.push(m)));
    player.pipe(toRelay).on('error', c.lose);
    toRelay.pipe(player).on('error', c.lose);
    player.on('close', c.lose);
    toRelay.on('close', c.lose);
});
servers.push(proxy);
proxy.listen(0, '127.0.0.1');
await once(proxy, 'listening');
const server = { apiEndpoint: relay.control, host: '127.0.0.1', region: 'france', consensusPort: proxy.address().port,
    consensusProtocol: 3, draining: false };
let offers = 0, lookups = 0; // The first finds no such build: the opener registers it, and asks again
const url = await serve(async (request, response) => {
    if (request.method === 'POST') { // A page's offer, for the relay's gateway
        const said = [];
        for await (const part of request) said.push(part);
        const reply = await fetch(relay.webRtcUrl, { method: 'POST', headers: { 'content-type': 'application/json' }, body: Buffer.concat(said) });
        offers++;
        return response.writeHead(reply.status).end(await reply.text());
    }
    if (request.url === '/servers') {
        return response.end(JSON.stringify({ servers: ['elsewhere', 'france'].map(region => ({ region, host: '127.0.0.1',
            webSocketsPort: region === 'france' ? proxy.address().port : 9, apiEndpoint: `http://${request.headers.host}/at/${region}` })) }));
    }
    const ping = /^\/at\/(\w+)\/ping$/.exec(request.url);
    if (ping) return void (ping[1] === 'elsewhere' ? response.end('{}') : setTimeout(() => response.end('{}'), 300));
    const reply = await handleConsensus(new Request('http://127.0.0.1' + request.url, { headers: request.headers }), {
        relaySecret: secret, timeoutMs: 3000,
        resolveTenant: async r => r.headers.get('project_key') === project ? { tenant: 'trial' } : { status: 401, error: 'Unknown project.' },
        admit: async () => ({ usage: { currentPlayers: 0 } }),
        registeredBuild: async (tenant, id) => id === build && (mode || ++lookups > 1) ? { maxPlayers: seats ? 3 : 64, maxTicks: 216000 } : null,
        pickServer: async region => region === 'france' ? server : null,
        roomServer: async name => rooms.has(name) ? server : null,
        countTenant: async () => {},
        control: () => ({ secret, send: fetch, player: { host: '127.0.0.1', webSocketsPort: proxy.address().port,
            ...(udp && { udpPortV2: relay.udpPortV2 }),
            ...(web && { webRtcUrl: `http://${request.headers.host}/relay/${'ab'.repeat(16)}/webrtc/offer` }) } }),
    });
    if (request.url === '/consensus/allocate' && reply.status === 200) rooms.add('p:trial:' + request.headers.name);
    console.log(`balancer: ${request.url} ${request.headers.region ?? ''} ${reply.status}`);
    response.writeHead(reply.status, Object.fromEntries(reply.headers)).end(Buffer.from(await reply.arrayBuffer()));
});

// Each way of a guest's connection, in order as TCP is: `ping` ms there and back, up to `jitter` more, and of a hundred
// pieces `loss` sent again, a round trip and 50 ms on, with everything after one waiting for it
const slow = new Map(); // By room
function onLink(c, player, toRelay) {
    const way = (from, to, hears) => {
        let last = 0;
        const parsed = messages(m => hears.push(m));
        from.on('data', chunk => {
            parsed(chunk);
            if (!c.link && c.said[0]) {
                const hello = JSON.parse(c.said[0].toString('utf8'));
                c.link = !hello.create && slow.get(hello.room) || { ping: 0, jitter: 0, loss: 0 };
                if (!hello.create) slow.get(hello.room).guest = c;
            }
            const { ping, jitter, loss } = c.link ?? { ping: 0, jitter: 0, loss: 0 };
            if (!ping) return to.write(chunk);
            const lost = Math.random() * 100 < loss ? ping + 50 : 0;
            last = Math.max(last, performance.now() + ping / 2 + Math.random() * jitter + lost);
            queue.push({ at: last, send: () => to.destroyed || to.write(chunk) });
        });
    };
    way(player, toRelay, c.said);
    way(toRelay, player, c.heard);
    for (const end of [player, toRelay]) end.on('error', c.lose).on('close', c.lose);
}
// Node's timers are a millisecond's at best and 15 on some Windows machines, so what's due is looked for all the time
const queue = [];
function pump() {
    const now = performance.now();
    for (let i = 0; i < queue.length;) {
        if (queue[i].at > now) i++;
        else queue.splice(i, 1)[0].send();
    }
    setImmediate(pump);
}

// A closed tick, with how early the player's own input came after its kind (0x8a, and 0x92 where inputs are told early)
const closed = m => [0x82, 0x8a, 0x92].includes(m[0]);

// Of the ticks the guest heard live, whether its own input was late, in order
function lateOf(c) {
    const slot = c.heard.find(m => m[0] === 0x80)[2];
    return c.heard.filter(closed).map(m => {
        let at = m[0] === 0x82 ? 1 : 2;
        while (m[at++] & 0x80) {}
        const flags = m[at++];
        if (flags & 1) at += 1 + 2 * m[at];
        return Boolean(flags & 2 && m[at + (slot >> 3)] >> (slot & 7) & 1);
    });
}

async function playLinks() {
    pump();
    const cases = [[0, 0, 0], [60, 0, 0], [120, 0, 0], [150, 0, 0], [200, 0, 0], [300, 0, 0], [390, 0, 0], [200, 40, 0], [60, 10, 1], [200, 10, 1], [900, 0, 0]];
    let failed = 0;
    // Four rooms at a time: a relay of this machine's, and nothing else late on it
    for (let from = 0; from < cases.length; from += 4) await Promise.all(cases.slice(from, from + 4).map(async ([ping, jitter, loss], i) => {
        const name = `${ping} ms, ${jitter} ms jitter, ${loss}% lost`, id = from + i;
        const opener = player('opener ' + id, url, [], ['open', 'in', 'players:2', 'stay'], true);
        const [, code] = await opener(/^room (\w{6})/);
        const link = { ping, jitter, loss };
        slow.set(code, link);
        const guest = player('guest ' + id, url, ['--join', code], ['in', 'hold', 'stay'], true);
        await guest(/^did hold/);
        await new Promise(done => setTimeout(done, 15000));
        const late = lateOf(link.guest), end = late.slice(-300), count = list => list.filter(Boolean).length;
        const warned = guest.lines.some(line => /reach the Consensus room too late/.test(line));
        // Past 400 ms nothing can be in time, and the player is told why they are put back
        const ok = ping > 400 ? warned : count(end) < 150 && !warned;
        if (!ok) failed++;
        console.log(`${ok ? 'ok' : 'FAILED'}: ${name}: ${count(late)} of ${late.length} inputs too late, ${count(end)} of the last 300${warned ? ', warned' : ''}`);
        opener.child.kill();
        guest.child.kill();
    }));
    await stop(failed ? 1 : 0);
}
if (links) await playLinks();
if (udp || web) {
    const opener = player('opener', url, [], ['open', 'in', 'players:2', 'talks:40', 'bump', 'bumps:2', 'players:1', 'players:2', 'players:1', 'leave']);
    const [, code] = await opener(/^room (\w{6})/);
    const joiner = player('joiner', url, ['--join', code], ['in', 'players:2', 'talks:40', 'bump', 'hold', 'held:340', 'leave', 'join:' + code, 'in',
        'players:2', 'bumps:2', 'leave']);
    await Promise.all([opener(/^done/), joiner(/^done/)]);
    const numbers = joiner.lines.filter(line => line.startsWith('room ')).map(line => line.split(' ')[3]);
    assert.ok(numbers.length === 2 && numbers[0] === numbers[1], 'The joiner came back as another player: ' + numbers);
    assert.ok(connections.every(c => !c.said.length), 'A player was on a WebSocket');
    if (web) assert.ok(offers >= 3, `${offers} offers were made of 3 players`);
    console.log('ok: Consensus rooms on PurrLay over ' + (web ? 'WebRTC' : 'UDP'));
    await stop(0);
}

if (seats) {
    const folder = mkdtempSync(join(tmpdir(), 'purrlay-seats-')), go = name => join(folder, name), say = name => writeFileSync(go(name), 'go');
    const number = p => p.lines.filter(line => line.startsWith('room ')).map(line => line.split(' ')[3]).join();
    const opener = player('opener', url, [], ['open', 'in', 'players:3', 'stay']);
    const [, code] = await opener(/^room (\w{6})/);
    const again = ['join:' + code, 'in', 'players:3'];
    const first = player('first', url, [], [...again, 'bump', 'bumps:1', 'leave', 'until:' + go('back'), ...again, 'bump', 'bumps:2',
        'leave', ...again, 'bump', 'bumps:3', 'leave', 'until:' + go('late'), 'join:' + code, 'gone', 'leave']);
    await first(/^room/);
    const third = player('third', url, ['--join', code], ['in', 'players:3', 'until:' + go('leave'), 'leave']);
    await first(/^did leave/);
    const fourth = player('fourth', url, ['--join', code], ['in', 'players:3', 'stay']);
    await fourth(/^did players:3/);
    say('leave');
    await third(/^done/);
    say('back');
    await first(/^did bumps:3/);
    while (first.lines.filter(line => line === 'did leave').length < 3) await new Promise(done => setTimeout(done, 20));
    const fifth = player('fifth', url, ['--join', code], ['in', 'players:3', 'stay']);
    await fifth(/^did players:3/);
    say('late');
    await first(/^gone \d+, server \d: The seat this player had is gone: .* another player has the seat/);
    await first(/^done/);
    rmSync(folder, { recursive: true, force: true });
    assert.equal([first, third, fourth, fifth].map(number).join('; '), '2,3,3; 3; 2; 3');
    console.log('ok: seats of players who left on PurrLay');
    await stop(0);
}

const host = player('opener', url, [], ['ticks:30', 'registers', 'open', 'opening', 'register', 'in', 'players:2', 'hold', 'held:60',
    'players:3', 'bump', 'bumps:3', 'players:1', 'players:2', 'players:1', 'leave']); // The room goes with its last player
const [, code] = await host(/^room (\w{6})/);
const joiner = player('joiner', url, ['--join', code], ['in', 'players:2', 'bump', 'hold', 'held:340', 'ticks:330', 'gone',
    'join:' + code, 'in', 'players:3', 'bumps:3', 'leave', 'join:' + code, 'in', 'players:2', 'held:340', 'bumps:3', 'leave']);
await joiner(/^did ticks:330/); // Past the first checkpoint, at tick 300: the ones who come now start from it
connections[1].lose();
const late = player('late', url, [], ['join:' + code, 'in', 'held:120', 'players:3', 'bump', 'bumps:3', 'leave']);
await Promise.all([host(/^done/), joiner(/^done/), late(/^done/)]);
const numbers = joiner.lines.filter(line => line.startsWith('room ')).map(line => line.split(' ')[3]);
assert.ok(numbers.length === 3 && new Set(numbers).size === 1, 'The joiner came back as another player: ' + numbers);
// Back from the lost connection, the joiner said the world it had at tick 300, and started from it: the relay welcomes it
// again for that, and sends none after. A piece of the relay's own copy may have gone before it heard of the joiner's.
// Its connections are the ones of its seat's token.
const seat = c => c.heard.find(m => m[0] === 0x84)?.subarray(1, 33).toString('hex');
const [opener, first] = connections.map(seat), mine = connections.filter(c => seat(c) === first);
assert.ok(mine.length === 3, `The joiner had ${mine.length} connections of its seat`);
const [, back, again] = mine, late_ = connections.find(c => ![opener, first].includes(seat(c)));
const welcomes = back.heard.filter(m => m[0] === 0x80);
assert.ok(back.said.some(m => m[0] === 0x1a && m.length === 45), 'The joiner came back without its world');
// (one may be on its way before the relay hears that, and is let go with the last welcome)
assert.ok(welcomes.at(-1)?.readUInt32LE(52) >= 300 && !back.heard.slice(back.heard.lastIndexOf(welcomes.at(-1))).some(m => m[0] === 0x86),
    'The joiner was given a world when it came back with its own');
// The late player's world is one the relay asked another player for: as it was needed (21 bytes), or to keep, as the
// joiner was lost and the two had agreed on it (17)
assert.ok(late_.heard.some(m => m[0] === 0x86) && connections.some(c => c.heard.some(m => m[0] === 0x85 && [17, 21].includes(m.length))),
    "The late player wasn't given the world the two had agreed on");
assert.ok(!again.said.some(m => m[0] === 0x1a), 'The joiner left and still came back with a world');
// Every player advertised "omit":1 and "early":1 in Hello, received the confirmation of both (trailing 3 in Welcome),
// and the relay actually emitted compact decisions with same_mask set alongside whole/changed inputs.
for (const c of connections) {
    const hello = JSON.parse(c.said[0].toString('utf8'));
    assert.equal(hello.omit, 1, 'Hello did not advertise omit: 1');
    assert.equal(hello.early, 1, 'Hello did not advertise early: 1');
    const welcome = c.heard.find(m => m[0] === 0x80);
    assert.ok(welcome && welcome.at(-1) === 3, 'Welcome did not confirm compact decisions and early inputs');
}
const flags = c => c.heard.filter(closed).map(m => {
    let at = m[0] === 0x82 ? 1 : 2;
    while (m[at++] & 0x80) {}
    return m[at];
});
const compactFlags = flags(connections[0]);
assert.ok(compactFlags.some(f => (f & 4) !== 0), 'No compact decision omitted unchanged inputs (same_mask)');
assert.ok(compactFlags.some(f => (f & 4) === 0), 'No compact decision carried full/changed inputs without same_mask');
assert.ok(connections.some(c => c.said.some(m => m[0] === 0x1d || m[0] === 0x1e)), 'No player said that an input is what the others guess');

// Four players who press and let go every few frames. The relay tells their inputs before their ticks, behind a closed
// tick or on their own (0x93), and those ticks then leave out what was told where that's worth its mask
const taps = [...Array.from({ length: 60 }, (_, i) => ['hold', 'wait:20', 'release', 'wait:20']).flat(), 'leave'];
const taps1 = player('taps 1', url, [], ['open', 'in', 'players:4', ...taps], true);
const [, tapped] = await taps1(/^room (\w{6})/);
await Promise.all([taps1(/^did leave/), ...[2, 3, 4].map(n => player('taps ' + n, url, ['--join', tapped], ['in', 'players:4', ...taps], true)(/^did leave/))]);
const tapping = connections.slice(-4);
assert.ok(tapping.every(c => c.heard.some(m => m[0] === 0x93) || flags(c).some(f => (f & 32) !== 0)), 'No input was told before its tick');
assert.ok(tapping.some(c => flags(c).some(f => (f & 16) !== 0)), 'No closed tick left out an input that was told before it');

// What they tell each other outside the match (0x20), which comes from the relay as 0x94, after a late player's seat too
const talks = ['in', 'players:3', 'talks:40', 'bump', 'bumps:3', 'leave'];
const talks1 = player('talks 1', url, [], ['open', ...talks]);
const [, talked] = await talks1(/^room (\w{6})/);
await Promise.all([talks1(/^did leave/), ...[2, 3].map(n => player('talks ' + n, url, ['--join', talked], talks)(/^did leave/))]);
for (const c of connections.slice(-3)) {
    assert.equal(JSON.parse(c.said[0].toString('utf8')).packets, 1, 'Hello did not say it takes packets');
    assert.equal(c.heard[0][0], 0x84, 'Something came before the seat');
    assert.ok(c.heard.filter(m => m[0] === 0x94 && m.length === 126).length >= 40, 'The packets did not come through the relay');
}

// How each says it joins a match under way: with one player there, all but "never" run its ticks themselves, and with
// more, "always" still does. Past tick 300, where players say the first world others can start from
const alone = player('alone', url, [], ['open', 'in', 'ticks:330', 'stay']);
const [, long] = await alone(/^room (\w{6})/);
await alone(/^did ticks/);
for (const [how, replays] of [['20', true], ['never', false], ['always', true]]) {
    const joins = player(how, url, ['--late-joiners', how, '--join', long], ['in', 'progress:100', 'stay']);
    await joins(/^did progress/);
    assert.ok(joins.lines.includes('progress 100, never back'), `The join of "${how}" went back`);
    const c = connections.at(-1), worlds = c.heard.some(m => m[0] === 0x86);
    assert.equal(JSON.parse(c.said[0].toString('utf8')).late, { always: -1, never: 0 }[how] ?? Number(how));
    assert.equal(!worlds, replays, `"${how}" was ${worlds ? '' : 'not '}given a player's world`);
}

// A program that stands still for longer than its room's timeout is out of the match until it goes on, on the connection
// it had: its player leaves for the others and is back, and what it says from then on is in the match
const waits = player('waits', url, [], ['open', 'in', 'players:2', 'bumps:1', 'players:1', 'players:2', 'bumps:2', 'bump', 'bumps:3', 'players:1', 'leave'],
    false, ['--timeout', '3']);
const [, waited] = await waits(/^room (\w{6})/);
const before = connections.length, still = player('still', url, ['--join', waited], ['in', 'players:2', 'bump', 'bumps:1',
    'frames:4500', 'frames:0', 'players:2', 'bump', 'bumps:3', 'leave']);
await Promise.all([waits(/^done/), still(/^done/)]);
assert.equal(connections.length, before + 1, 'It joined again');
console.log('ok: Consensus rooms on PurrLay');
await stop(0);
