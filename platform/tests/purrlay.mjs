// Rooms on PurrLay: desktop players (rooms_native.c) meet
// through a PurrLay on this machine (purrlay_local.mjs), its balancer and its
// relay, as they would through purrtransport.purrservers.com.
//
//   node purrlay.mjs <purr_platform_rooms> <purr_platform_gateway> [<part of a case's name>]
//
// Each case goes over WebRTC to the relay (gateway.c is its gateway), and those
// about the way there over WebSockets too, and with some players on each. A few
// run at once, each with a PurrLay of its own.
//
// With PURRLAY set to a balancer, like https://purrtransport.purrservers.com,
// the first case meets through that one instead, on its anonymous
// development relay, to check the deployed one.

import { AsyncLocalStorage } from 'node:async_hooks';
import { spawn } from 'node:child_process';

import { createPurrLay } from './purrlay_local.mjs';

const [program, gateway, only] = process.argv.slice(2);
const running = new AsyncLocalStorage(); // The case: what it says, and the programs it started

function player(args, name, env) {
    const { players, log } = running.getStore();
    const child = spawn(program, args, { env: { ...process.env, ...env }, stdio: ['pipe', 'pipe', 'pipe'] });
    players.push(child);
    child.stdin.on('error', () => {});
    const lines = [];
    const waiting = [];
    const take = () => {
        let buffer = '';
        return chunk => {
            buffer += chunk;
            let at;
            while ((at = buffer.indexOf('\n')) >= 0) {
                const line = buffer.slice(0, at).trim();
                buffer = buffer.slice(at + 1);
                log(`${name}: ${line}`);
                lines.push(line);
                for (const w of [...waiting]) {
                    if (w.test.test(line)) {
                        waiting.splice(waiting.indexOf(w), 1);
                        w.resolve(line);
                    }
                }
            }
        };
    };
    child.stdout.setEncoding('utf8').on('data', take());
    child.stderr.setEncoding('utf8').on('data', take());
    const exited = new Promise(resolve => child.on('exit', code => resolve(code)));
    const line = test => {
        const found = lines.find(l => test.test(l));
        if (found) return Promise.resolve(found);
        return new Promise(resolve => waiting.push({ test, resolve }));
    };
    const tell = what => child.stdin.write(`${what}\n`);
    return { child, line, exited, lines, tell };
}

const within = (promise, seconds, what) => Promise.race([
    promise,
    new Promise((_, reject) => setTimeout(() => reject(new Error(`${what} took over ${seconds} seconds`)), seconds * 1000)),
]);

const cases = [];
const WAYS = { WebRTC: () => () => 'answer', WebSocket: () => undefined, both: () => { // The host is on WebRTC, then every other one
    let asked = 0;
    return () => asked++ % 2 ? 'full' : 'answer';
} };
function test(name, options, run, ways = ['WebRTC']) {
    for (const way of ways) {
        const called = ways.length > 1 ? `${name} (${way})` : name;
        if (!only || called.includes(only)) cases.push({ name: called, way, options, run });
    }
}
const ALL_WAYS = Object.keys(WAYS);

// Whether it went well. `last`: it isn't tried again if not
async function runCase({ name, way, options, run }, last) {
    const lines = [], players = [];
    const began = Date.now();
    const log = line => lines.push(`${((Date.now() - began) / 1000).toFixed(2)} ${line}`);
    const purrlay = await createPurrLay({ webrtc: WAYS[way](), ...options });
    const carrier = way === 'WebSocket' ? null : spawn(gateway, [purrlay.relay], { stdio: 'inherit', env: { ...process.env, PURR_RTC_LOCAL: '1', ...options.gatewayEnv } });
    let result = 'ok';
    try {
        await running.run({ players, log }, () => run(purrlay, way, carrier));
        if (purrlay.hellos.some(h => h.hosting !== h.keepAlive)) throw new Error(`not only every host promised to keep alive: ${JSON.stringify(purrlay.hellos)}`);
        // A player whose WebRTC doesn't work goes over a WebSocket: only the relay knows
        const said = purrlay.hellos.map(h => h.webrtc);
        if (way === 'WebRTC' && !options.webrtc && said.includes(false)) throw new Error('someone was on a WebSocket');
        if (way === 'WebSocket' && said.includes(true)) throw new Error('someone was on WebRTC');
        if (way === 'both' && said.length && !(said.includes(true) && said.includes(false))) throw new Error('all were there the same way');
    } catch (error) {
        result = `${last ? 'FAILED' : 'not beside the others'}: ${error.message}`;
    }
    for (const child of players) child.kill();
    purrlay.close();
    carrier?.kill();
    console.log(`--- ${name}: ${result}, ${((Date.now() - began) / 1000).toFixed(1)} s`);
    if (result !== 'ok') console.log(lines.join('\n'));
    return result === 'ok';
}

// Two players in a match: the host's room code, the joiner's, and their inputs reach each other
async function meet(env) {
    const host = player(['host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const joiner = player(['join', code], 'joiner', env);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 45, 'meeting');
    return code;
}

const paths = purrlay => purrlay.asked.map(a => a.path);

test('two desktop players meet in a room, every byte through the relay', {}, async purrlay => {
    const live = process.env.PURRLAY;
    const code = await meet({ PURR_RELAY: live || purrlay.url });
    if (live) return; // Nothing more to see on a deployed one
    // The host asks its room's key (/migration/current) once it has the room, whenever the player joins
    const want = ['/servers', '/ping', '/join', '/allocate_ws', '/join'];
    if (paths(purrlay).filter(p => p !== '/migration/current').join(' ') !== want.join(' ')
        || paths(purrlay).filter(p => p === '/migration/current').length !== 1) throw new Error(`balancer calls: ${paths(purrlay).join(' ')}`);
    if (purrlay.asked.some(a => 'project_key' in a.headers)) throw new Error('a project key went with no project');
    const room = purrlay.rooms.get(code);
    if (!room) throw new Error(`no room named ${code}: ${[...purrlay.rooms.keys()].join(', ')}`);
    // A joiner reaches its host by the room's code alone, so whatever they played went through the relay: counted both ways
    if (!room.bytesIn || !room.bytesOut) throw new Error(`the relay counted ${room.bytesIn} bytes in, ${room.bytesOut} out`);
}, ALL_WAYS);

// Both regions have answered by its next frame, the one listed first after the other
test('a busy host is in the nearest region', { away: { far: 150 } }, async purrlay => {
    const host = player(['host'], 'host', { PURR_RELAY: purrlay.url, PURR_TEST_NAP: '500' });
    await within(host.line(/^room /), 15, 'hosting');
    const regions = purrlay.asked.filter(a => a.path === '/allocate_ws').map(a => a.headers.region).join();
    if (regions !== 'local') throw new Error(`asked for a room in ${regions}`);
}, ['WebSocket']);

test("a project's room is the project's", { projects: { pk_test_1: 'proj1' } }, async purrlay => {
    const code = await meet({ PURR_RELAY: purrlay.url, PURR_PROJECT_KEY: 'pk_test_1' });
    const room = purrlay.rooms.get(`p:proj1:${code}`);
    if (!room) throw new Error(`no room p:proj1:${code}: ${[...purrlay.rooms.keys()].join(', ')}`);
    const keyed = purrlay.asked.filter(a => a.path !== '/servers' && a.path !== '/ping');
    if (!keyed.length || keyed.some(a => a.headers.project_key !== 'pk_test_1')) throw new Error('a call went without the project key');
    if (!room.bytesIn || !room.bytesOut) throw new Error(`the relay counted ${room.bytesIn} bytes in, ${room.bytesOut} out`);
});

test('a host whose code is taken takes another', { takenJoins: 2 }, async purrlay => {
    await meet({ PURR_RELAY: purrlay.url });
    const probes = paths(purrlay).slice(0, paths(purrlay).indexOf('/allocate_ws')).filter(p => p === '/join');
    if (probes.length !== 3) throw new Error(`balancer calls: ${paths(purrlay).join(' ')}`);
    const codes = new Set(purrlay.asked.filter(a => a.path === '/join').slice(0, 3).map(a => a.headers.name));
    if (codes.size !== 3) throw new Error(`the codes tried: ${[...codes].join(', ')}`);
});

test('a host that wants a code waits for it, and takes no other', { takenJoins: 2 }, async purrlay => {
    const code = await meet({ PURR_RELAY: purrlay.url, PURR_TEST_ROOM: 'abc234' });
    if (code !== 'ABC234') throw new Error(`the room's code is ${code}`);
    const codes = new Set(purrlay.asked.filter(a => a.path === '/join').map(a => a.headers.name));
    if (codes.size !== 1) throw new Error(`the codes tried: ${[...codes].join(', ')}`);
});

test('a wanted code whose room has a host says so', { takenJoins: 100 }, async purrlay => {
    const host = player(['host'], 'host', { PURR_RELAY: purrlay.url, PURR_TEST_ROOM: 'ABC234' });
    await within(host.line(/another player hosts the room ABC234/), 20, 'the answer');
});

// A code the game gives its room (Session.Open(code: "ABC234"))
test("a host with a code of the game's own has it", {}, async purrlay => {
    const code = await meet({ PURR_RELAY: purrlay.url, PURR_TEST_CODE: 'ABC234' });
    if (code !== 'ABC234') throw new Error(`the room's code is ${code}`);
});

for (const [when, options] of [['has a host', { takenJoins: 100 }], ['another opens at the same time', { takenAllocations: 100 }]]) {
    test(`a code of the game's own that ${when} says so`, options, async purrlay => {
        const host = player(['host'], 'host', { PURR_RELAY: purrlay.url, PURR_TEST_CODE: 'ABC234' });
        await within(host.line(/Another room already has the code ABC234/), 10, 'the answer');
        const codes = new Set(purrlay.asked.filter(a => a.headers.name).map(a => a.headers.name));
        if (codes.size !== 1) throw new Error(`the codes tried: ${[...codes].join(', ')}`);
    });
}

test('a project key PurrLay refuses says so', { projects: {} }, async purrlay => {
    const host = player(['host'], 'host', { PURR_RELAY: purrlay.url, PURR_PROJECT_KEY: 'pk_nobodys' });
    await within(host.line(/PurrLay refused checking a room code \(401\): PurrBalancer: Invalid project key/), 15, 'the refusal');
});

test('a code no room has says so', {}, async purrlay => {
    const joiner = player(['join', 'ZZZZZZ'], 'joiner', { PURR_RELAY: purrlay.url });
    await within(joiner.line(/no room has the code ZZZZZZ/), 20, 'the answer');
});

test("a player's match ends when its host leaves", {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const joiner = player(['join', code], 'joiner', env);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 45, 'meeting');
    host.child.kill();
    await within(joiner.line(/the host left the room|FAIL: the match ended/), 15, 'the joiner hearing');
}, ALL_WAYS);

// Host migration on PurrLay: the host leaves once both players said they're
// in, and they carry on, one of them hosting the room now, each the same
// player as before. One claimed the room PurrLay kept for them (its
// generation counted up once); the other joined it.
test('a match on PurrLay changes hands when its host leaves', {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['handover-host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const a = player(['handover-join', code, '2'], 'a', env);
    const b = player(['handover-join', code, '3'], 'b', env);
    const before = await within(Promise.all([a.line(/^ok before/), b.line(/^ok before/)]), 45, 'meeting');
    host.tell('leave');
    if ((await within(host.exited, 15, 'the host leaving')) !== 0) throw new Error('the host failed');
    const after = await within(Promise.all([a.line(/^ok after/), b.line(/^ok after/)]), 45, 'the match changing hands');
    const player_of = line => line.match(/player (\d+)/)[1];
    for (let i = 0; i < 2; i++) {
        if (player_of(before[i]) !== player_of(after[i])) throw new Error(`another player after: ${before[i]}, ${after[i]}`);
    }
    if (after.filter(line => line.endsWith('hosting')).length !== 1) throw new Error('not one of them hosts');
    const claims = purrlay.asked.filter(q => q.path === '/migration/claim').length;
    const generation = purrlay.rooms.get(code)?.generation;
    if (generation !== 1) throw new Error(`the room's generation is ${generation} after ${claims} claims, not 1`);
}, ALL_WAYS);

// The host's machine loses its power or its network: its connection never closes, and PurrLay counts it as there. Its players
// lose it after 5 seconds and are refused its room, then have it once PurrLay gives it up: refused first, or, with a PurrLay
// that waits less than they do, at once.
// A PurrLay may wait longer than they do for a host elsewhere (ROOM_TIMEOUT) too.
for (const [silence, way] of [[8000, 'WebSocket'], [3000, 'WebSocket'], [8000, 'WebRTC'], [3000, 'WebRTC'], [23000, 'WebRTC']])
test(`a match on PurrLay goes on without a host that vanished${silence < 5000 ? ', given up already' : silence > 20000 ? ', given up late' : ''}`, { silence }, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['handover-host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const both = ['2', '3'].map(n => player(['handover-join', code, n], n === '2' ? 'a' : 'b', env));
    const before = await within(Promise.all(both.map(p => p.line(/^ok before/))), 45, 'meeting');
    purrlay.hush(code);
    const after = await within(Promise.all(both.map(p => p.line(/^ok after/))), 45, 'the match changing hands');
    const player_of = line => line.match(/player (\d+)/)[1];
    if (before.some((line, i) => player_of(line) !== player_of(after[i]))) throw new Error(`other players after: ${before}, ${after}`);
    if (after.filter(line => line.endsWith('hosting')).length !== 1) throw new Error('not one of them hosts');
    const room = purrlay.rooms.get(code);
    if (room?.generation !== 1) throw new Error(`the room's generation is ${room?.generation}, not 1`);
    if (!!room.refusedAt !== silence > 5000) throw new Error(`a player was ${room.refusedAt ? '' : 'never '}refused the room`);
}, [way]);

// It promised to, so that a player can have its room once it says nothing more
test('a host alone in its room keeps telling PurrLay it is there', {}, async purrlay => {
    const host = player(['host'], 'host', { PURR_RELAY: purrlay.url });
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const after = await purrlay.spoke(code);
    if (after > 13000) throw new Error(`it said something ${after / 1000} s after it was let in, and counts as lost after 15`);
}, ['WebRTC', 'WebSocket']);

// The host's game hangs, and its connection to the relay goes on by itself: it lets the room go, for its players
test('a match on PurrLay goes on without a host that hangs', {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['handover-host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const both = ['2', '3'].map(n => player(['handover-join', code, n], n === '2' ? 'a' : 'b', env));
    await within(Promise.all(both.map(p => p.line(/^ok before/))), 45, 'meeting');
    host.tell('hang');
    const after = await within(Promise.all(both.map(p => p.line(/^ok after/))), 45, 'the match changing hands');
    if (after.filter(line => line.endsWith('hosting')).length !== 1) throw new Error('not one of them hosts');
});

// The relay has no WebRTC session free, or the network lets none through
for (const how of ['full', 'silent'])
test(`players go over a WebSocket where WebRTC is ${how}`, { webrtc: () => how }, async purrlay => {
    await meet({ PURR_RELAY: purrlay.url });
    if (purrlay.hellos.some(h => h.webrtc) || purrlay.hellos.length !== 2) throw new Error(`they were there as ${JSON.stringify(purrlay.hellos)}`);
});

// One in ten datagrams is lost each way, and with it a hand-over's word now and then
test('a match over a WebRTC that loses datagrams changes hands', { gatewayEnv: { GATEWAY_LOSS: '0.1' } }, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['handover-host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const both = ['2', '3'].map(n => player(['handover-join', code, n], n === '2' ? 'a' : 'b', env));
    await within(Promise.all(both.map(p => p.line(/^ok before/))), 45, 'meeting');
    host.tell('leave');
    const after = await within(Promise.all(both.map(p => p.line(/^ok after/))), 45, 'the match changing hands');
    if (after.filter(line => line.endsWith('hosting')).length !== 1) throw new Error('not one of them hosts');
});

// Nothing comes from the relay any more, and nothing says that its connection is gone
test('a host whose WebRTC went quiet opens its room again', { webrtc: () => 'answer' }, async (purrlay, way, carrier) => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    if (!purrlay.hellos[0].webrtc) throw new Error('the host was on a WebSocket');
    carrier.kill('SIGKILL');
    await within(host.line(new RegExp(`room ${code} is open again`)), 25, 'the room opening again');
    const joiner = player(['join', code], 'joiner', env);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 30, 'meeting');
});

// How far a player's match is, asked until it's past `tick`: it goes on, with its host
async function past(p, tick) {
    for (;;) {
        const seen = p.lines.length;
        p.tell('say');
        const at = async () => { while (!p.lines.slice(seen).some(l => l.startsWith('at '))) await new Promise(r => setTimeout(r, 20)); };
        await within(at(), 15, 'a player saying how far the match is');
        const line = p.lines.slice(seen).find(l => l.startsWith('at '));
        if (Number(line.match(/^at (\d+)/)[1]) > tick) return line;
        await new Promise(r => setTimeout(r, 200));
    }
}
const far = async p => Number((await past(p, 0)).match(/^at (\d+)/)[1]);

// A host alone in its room, whose connection to the relay closes as a phone's does going from Wi-Fi to mobile data:
// PurrLay takes the room away, or still counts the host as there. Either way the match goes on, and a player joins
// with the code its host shared before.
for (const counted of [false, true])
test(`a host alone opens its room again under its code, ${counted ? 'PurrLay not having noticed' : 'the room gone'}`, {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    purrlay.cut(code, { counted });
    await within(host.line(new RegExp(`room ${code} is open again`)), 20, 'the room opening again');
    const names = purrlay.asked.filter(a => a.path === '/allocate_ws').map(a => a.headers.name);
    if (names.join(' ') !== (counted ? [code] : [code, code]).join(' ')) throw new Error(`rooms opened: ${names.join(', ')}`);
    const joiner = player(['join', code], 'joiner', env);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 30, 'meeting');
}, ALL_WAYS);

test('players stay in their room while its host changes networks', {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const joiner = player(['join', code], 'joiner', env);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 30, 'meeting');
    await new Promise(r => setTimeout(r, 3100)); // In its room long enough for the host to ask for it at once
    purrlay.cut(code, { counted: true });
    await within(host.line(/is open again/), 20, 'the room opening again');
    await within(past(joiner, await far(joiner) + 60), 20, 'the match going on');
    if (joiner.lines.filter(l => l === 'connected').length !== 1) throw new Error('the player had to connect again');
}, ALL_WAYS);

// PurrLay noticed, and sent its players away: whoever claims the room first has it, its host here, and they join it again
test('a host that lost its room has its players back', {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['handover-host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const both = ['2', '3'].map(n => player(['handover-join', code, n], n === '2' ? 'a' : 'b', env));
    await within(Promise.all(both.map(p => p.line(/^ok before/))), 30, 'meeting');
    const before = await Promise.all(both.map(far));
    await new Promise(r => setTimeout(r, 3100)); // In its room long enough for the host to ask for it at once
    purrlay.cut(code);
    await within(Promise.all([host.line(/is open again|took the match over/), ...both.map(p => p.line(/^joining the new host|^hosting now/))]),
                 30, 'the room opening again');
    const at = await within(Promise.all(both.map((p, i) => past(p, before[i] + 400))), 30, 'the match going on');
    const hosts = at.filter(l => l.endsWith('hosting')).length + (host.lines.some(l => /took the match over/.test(l)) ? 0 : 1);
    if (hosts !== 1) throw new Error(`${hosts} of them host the match`);
}, ALL_WAYS);

// Its room's secrets are others now. With players in it, one of them took the match over, and the host has the room no more. With
// none, it was the host's own claim, whose answer never came: it opens another room.
test('a host whose players took the match over says so', {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const joiner = player(['join', code], 'joiner', env);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 30, 'meeting');
    purrlay.rooms.get(code).hostSecret = purrlay.rooms.get(code).clientSecret = 'anothers';
    purrlay.cut(code);
    await within(host.line(/another player took the match over/), 20, 'the answer');
    await within(host.line(/the match continues without a room/), 10, 'the host losing the room, its port still there');
});

test('a host alone whose room has other secrets now opens another', {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    purrlay.rooms.get(code).hostSecret = purrlay.rooms.get(code).clientSecret = 'anothers';
    purrlay.cut(code, { counted: true });
    const other = (await within(host.line(/room \S+ is open again/), 25, 'another room opening')).match(/room (\S+) is/)[1];
    if (other === code) throw new Error('it has the same code');
    const joiner = player(['join', other], 'joiner', env);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 30, 'meeting');
});

// A match its host ended stays ended, even for a player who missed the
// goodbye: the host sends its players away before it goes, so PurrLay takes
// the room away rather than keep it for them, and a player going to it again
// hears the match ended rather than take it over.
// With a relay 400 ms away, every message to it that late:
// End returns at once, its goodbye going on in later frames, and the host
// that quits right after still finishes it as the program ends.
for (const latencyMs of [0, 400])
test(`a match on PurrLay its host ended isn't taken over${latencyMs ? ', its End not waiting on a slow relay' : ''}`,
           { latencyMs }, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['end-host'], 'host', env);
    const [, code, , key] = (await within(host.line(/^room \S+ key /), 15, 'hosting, with a key')).split(' ');
    if (!/^[0-9a-f]{32}$/.test(key)) throw new Error(`the room's key is "${key}", not its players' secret`);
    if (key !== purrlay.rooms.get(code)?.clientSecret) throw new Error("the room's key isn't the secret PurrLay gives its players");
    const bystander = player(['handover-join', code, '2'], 'bystander', env);
    await within(bystander.line(/^connected/), 45, 'a player joining');
    host.tell('end');
    const took = Number((await within(host.line(/^ended in \d+ ms/), 15, 'the host ending the match')).split(' ')[2]);
    if (took > 200) throw new Error(`End took ${took} ms: the host's frame waited on the relay`);
    if ((await within(host.exited, 15, 'the host ending the match')) !== 0) throw new Error('the host failed');
    const gone = async () => { while (!purrlay.removed.has(code)) await new Promise(r => setTimeout(r, 20)); };
    await within(gone(), 15, 'PurrLay taking the room away').catch(error => {
        const room = purrlay.rooms.get(code);
        throw new Error(`${error.message}: it was asked ${purrlay.asked.map(q => q.path).join(', ')}; the room has `
            + (room ? `${room.host ? 'a host' : 'no host'}, ${room.players.size} players, generation ${room.generation}` : 'gone'));
    });
    const late = player(['migrate', code, key], 'late', env);
    const answer = await within(late.line(/^migrated /), 30, 'PurrLay answering');
    if (answer !== 'migrated -2') throw new Error(`the late player heard ${answer}, not that the match ended`);
}, ALL_WAYS);

// Ticks that take most of their time come several in a frame. What's pressed goes before them: at the frame's end it would
// reach the host late by all they take
test('a player whose ticks take long sends its inputs first', {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['busy-host'], 'host', env);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const slow = player(['busy-join', code], 'slow', env);
    await within(slow.line(/^pressed/), 45, 'pressing');
    const said = (lines, what) => lines.filter(l => l.startsWith(what)).map(l => l.split(' ').slice(1).map(Number));
    const heard = new Map(said(host.lines, 'heard '));
    const long = said(slow.lines, 'press ').filter(([, from, to]) => to - from >= 50);
    const first = long.filter(([press, , to]) => heard.get(press) < to).length;
    if (long.length < 5 || first * 2 <= long.length) throw new Error(`the host heard ${first} of ${long.length} presses in long frames before their ticks were over`);
}, ['WebRTC', 'WebSocket']);

const AT_ONCE = 6; // Each is a few programs, which wait for each other most of the time...
const alone = [];  // ...but not all of it: one that ran out of time on a busy machine has it to itself then
await Promise.all(Array.from({ length: AT_ONCE }, async () => {
    for (let c; (c = cases.shift());) if (!await runCase(c, false)) alone.push(c);
}));
let failed = false;
for (const c of alone) failed = !await runCase(c, true) || failed;
console.log(failed ? 'FAILED' : 'ok: rooms on PurrLay');
process.exit(failed ? 1 : 0);
