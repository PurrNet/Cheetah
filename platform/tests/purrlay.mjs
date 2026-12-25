// Rooms on PurrLay: desktop players (rooms_native.c) meet
// through a PurrLay on this machine (purrlay_local.mjs), its balancer and its
// relay, as they would through purrtransport.purrservers.com.
//
//   node purrlay.mjs <purr_platform_rooms>
//
// With PURRLAY set to a balancer, like https://purrtransport.purrservers.com,
// the first case meets through that one instead, on its anonymous
// development relay, to check the deployed one.

import { spawn } from 'node:child_process';

import { createPurrLay } from './purrlay_local.mjs';

const [program] = process.argv.slice(2);

function player(args, name, env) {
    const child = spawn(program, args, { env: { ...process.env, ...env }, stdio: ['pipe', 'pipe', 'pipe'] });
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
                console.log(`${name}: ${line}`);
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

let failed = false;
const players = [];
async function test(name, options, run) {
    console.log(`--- ${name}`);
    const purrlay = await createPurrLay(options);
    try {
        await run(purrlay);
        console.log(`--- ${name}: ok`);
    } catch (error) {
        console.log(`--- ${name}: FAILED: ${error.message}`);
        failed = true;
    }
    for (const p of players.splice(0)) p.child.kill();
    purrlay.close();
}

// Two players in a match: the host's room code, the joiner's, and their inputs reach each other
async function meet(env) {
    const host = player(['host'], 'host', env);
    players.push(host);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const joiner = player(['join', code], 'joiner', env);
    players.push(joiner);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 45, 'meeting');
    return code;
}

const paths = purrlay => purrlay.asked.map(a => a.path);

await test('two desktop players meet in a room, every byte through the relay', {}, async purrlay => {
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
});

await test("a project's room is the project's", { projects: { pk_test_1: 'proj1' } }, async purrlay => {
    const code = await meet({ PURR_RELAY: purrlay.url, PURR_PROJECT_KEY: 'pk_test_1' });
    const room = purrlay.rooms.get(`p:proj1:${code}`);
    if (!room) throw new Error(`no room p:proj1:${code}: ${[...purrlay.rooms.keys()].join(', ')}`);
    const keyed = purrlay.asked.filter(a => a.path !== '/servers' && a.path !== '/ping');
    if (!keyed.length || keyed.some(a => a.headers.project_key !== 'pk_test_1')) throw new Error('a call went without the project key');
    if (!room.bytesIn || !room.bytesOut) throw new Error(`the relay counted ${room.bytesIn} bytes in, ${room.bytesOut} out`);
});

await test('a host whose code is taken takes another', { takenJoins: 2 }, async purrlay => {
    await meet({ PURR_RELAY: purrlay.url });
    const probes = paths(purrlay).slice(0, paths(purrlay).indexOf('/allocate_ws')).filter(p => p === '/join');
    if (probes.length !== 3) throw new Error(`balancer calls: ${paths(purrlay).join(' ')}`);
    const codes = new Set(purrlay.asked.filter(a => a.path === '/join').slice(0, 3).map(a => a.headers.name));
    if (codes.size !== 3) throw new Error(`the codes tried: ${[...codes].join(', ')}`);
});

await test('a host that wants a code waits for it, and takes no other', { takenJoins: 2 }, async purrlay => {
    const code = await meet({ PURR_RELAY: purrlay.url, PURR_TEST_ROOM: 'abc234' });
    if (code !== 'ABC234') throw new Error(`the room's code is ${code}`);
    const codes = new Set(purrlay.asked.filter(a => a.path === '/join').map(a => a.headers.name));
    if (codes.size !== 1) throw new Error(`the codes tried: ${[...codes].join(', ')}`);
});

await test('a wanted code whose room has a host says so', { takenJoins: 100 }, async purrlay => {
    const host = player(['host'], 'host', { PURR_RELAY: purrlay.url, PURR_TEST_ROOM: 'ABC234' });
    players.push(host);
    await within(host.line(/another player hosts the room ABC234/), 20, 'the answer');
});

await test('a project key PurrLay refuses says so', { projects: {} }, async purrlay => {
    const host = player(['host'], 'host', { PURR_RELAY: purrlay.url, PURR_PROJECT_KEY: 'pk_nobodys' });
    players.push(host);
    await within(host.line(/PurrLay refused checking a room code \(401\): PurrBalancer: Invalid project key/), 15, 'the refusal');
});

await test('a code no room has says so', {}, async purrlay => {
    const joiner = player(['join', 'ZZZZZZ'], 'joiner', { PURR_RELAY: purrlay.url });
    players.push(joiner);
    await within(joiner.line(/no room has the code ZZZZZZ/), 20, 'the answer');
});

await test("a player's match ends when its host leaves", {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['host'], 'host', env);
    players.push(host);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const joiner = player(['join', code], 'joiner', env);
    players.push(joiner);
    await within(Promise.all([host.line(/^ok/), joiner.line(/^ok/)]), 45, 'meeting');
    host.child.kill();
    await within(joiner.line(/the host left the room|FAIL: the match ended/), 15, 'the joiner hearing');
});

// Host migration on PurrLay: the host leaves once both players said they're
// in, and they carry on, one of them hosting the room now, each the same
// player as before. One claimed the room PurrLay kept for them (its
// generation counted up once); the other joined it.
await test('a match on PurrLay changes hands when its host leaves', {}, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['handover-host'], 'host', env);
    players.push(host);
    const code = (await within(host.line(/^room /), 15, 'hosting')).split(' ')[1];
    const a = player(['handover-join', code, '2'], 'a', env);
    const b = player(['handover-join', code, '3'], 'b', env);
    players.push(a, b);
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
});

// A match its host ended stays ended, even for a player who missed the
// goodbye: the host sends its players away before it goes, so PurrLay takes
// the room away rather than keep it for them, and a player going to it again
// hears the match ended rather than take it over.
// With a relay 400 ms away, every message to it that late:
// End returns at once, its goodbye going on in later frames, and the host
// that quits right after still finishes it as the program ends.
for (const latencyMs of [0, 400])
await test(`a match on PurrLay its host ended isn't taken over${latencyMs ? ', its End not waiting on a slow relay' : ''}`,
           { latencyMs }, async purrlay => {
    const env = { PURR_RELAY: purrlay.url };
    const host = player(['end-host'], 'host', env);
    players.push(host);
    const [, code, , key] = (await within(host.line(/^room \S+ key /), 15, 'hosting, with a key')).split(' ');
    if (!/^[0-9a-f]{32}$/.test(key)) throw new Error(`the room's key is "${key}", not its players' secret`);
    if (key !== purrlay.rooms.get(code)?.clientSecret) throw new Error("the room's key isn't the secret PurrLay gives its players");
    const bystander = player(['handover-join', code, '2'], 'bystander', env);
    players.push(bystander);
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
    players.push(late);
    const answer = await within(late.line(/^migrated /), 30, 'PurrLay answering');
    if (answer !== 'migrated -2') throw new Error(`the late player heard ${answer}, not that the match ended`);
});

console.log(failed ? 'FAILED' : 'ok: rooms on PurrLay');
process.exit(failed ? 1 : 0);
