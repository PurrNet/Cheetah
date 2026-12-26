// @purrnet/consensus, which a studio's servers check a match with: a match read from purrnet.dev (here a stand-in on this
// machine, held to its docs), checked there or run again here with the replay file `purr replay` makes, and what each kind
// of match comes to. Its command (purr-consensus) with it.
//
//   node web/tests/consensus_check.mjs --purr <an installed purr>
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { createHash, createHmac } from 'node:crypto';
import { once } from 'node:events';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { ConsensusError, ConsensusServer, Replay, readResult, readWebhook } from '../packages/consensus/dist/index.js';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const purr = resolve(process.argv[process.argv.indexOf('--purr') + 1]);
const root = join(web, 'tests', '.out', 'consensus-check');
rmSync(root, { recursive: true, force: true });
mkdirSync(join(root, 'game'), { recursive: true });

async function run(command, args, env = {}) {
    const child = spawn(command, args, { cwd: root, windowsHide: true, env: { ...process.env, PURR_HIDDEN: '1', ...env } });
    let said = '', out = '';
    child.stdout.on('data', text => { out += text; said += text; });
    child.stderr.on('data', text => { said += text; });
    const [code] = await once(child, 'close');
    return { code, said, out };
}
const sha = bytes => createHash('sha256').update(bytes).digest('hex');

// The game: the first to join wins as the score gets to 27, 9 a tick
writeFileSync(join(root, 'game', 'game.purr'), `settings { tickRate = 60; maxPlayers = 2; title = "Check"; appId = "tests.check"; }
struct Outcome { PlayerID winner; int score; Map<PlayerID, int> points; string said = "[\\"$player\\",2]"; }
singleton Ending { [MatchResult] Outcome outcome; }
singleton State { int score; }
scene Main { }
event(PlayerJoined joined) First(mut Ending ending) { ending.outcome.winner = joined.player; ending.outcome.points[joined.player] = 5; }
system Tick(mut State state) { state.score += 9; }
[After(Tick)] system End(mut Ending ending, State state) { if (state.score == 27) Scene.Finish(); ending.outcome.score = state.score; }
`);
const built = await run(purr, ['web', 'game', '-o', 'web', '--distribution']);
assert.equal(built.code, 0, built.said);
const build = /^ {4}simulation: "([0-9a-f]{64})",$/m.exec(readFileSync(join(root, 'web', 'game.js'), 'utf8'))?.[1];
const replayed = await run(purr, ['replay', 'game', '--simulation', build, '-o', 'game.prw']);
assert.equal(replayed.code, 0, replayed.said);
const prw = readFileSync(join(root, 'game.prw'));

// A room's closed ticks as the relay keeps them (protocol 3): the first player joins in the first
const row = (tick, ...said) => Buffer.from([tick & 255, tick >> 8, 1, said.length ? 1 : 0, ...said]);
const opened = Buffer.from([0, 1, 0, 0, 1, 0]);
const changes = tick => row(tick, 0, 1, 34, 0xff, 0xfe, ...Buffer.alloc(32, 7));
const matches = new Map();
function match(id, room, rows, more = {}) {
    const inputs = Buffer.concat(rows), whole = {
        id: id.repeat(32), name: null, players: null, room, status: 'ended', ending: 'farewell', build, seats: 2, seed: 37, startedAt: '2026-12-25T20:14:02.118Z',
        endedAt: '2026-12-25T20:26:40.902Z', ticks: rows.length, tickRate: 60,
        inputs: { format: 3, parts: Math.ceil(inputs.length / 8), bytes: inputs.length, sha256: sha(inputs) }, replayFile: true, check: null, ...more,
    };
    matches.set(whole.id, { whole, inputs });
    return whole;
}
const finished = match('a', 'ranked-1', [opened, row(1), row(2), row(3), row(4)]);
const short = match('b', 'ranked-2', [opened, row(1)], { ending: 'lost' });
const changed = match('c', 'ranked-3', [opened, changes(1), row(2)]);
const swapped = match('d', 'ranked-4', [opened, row(1), row(2)], { inputs: { format: 3, parts: 2, bytes: 14, sha256: sha('others') } });
const nonsense = match('e', 'ranked-5', [opened, row(1), row(9)]);
const another = match('f', 'ranked-6', [opened, row(1)], { build: '12'.repeat(32), replayFile: false });
const playing = match('1', 'ranked-7', [opened], { status: 'playing', ending: null, endedAt: null, ticks: null, tickRate: null, inputs: null });

const unplayed = { ending: null, seats: null, seed: null, startedAt: null, endedAt: null, ticks: null, tickRate: null, inputs: null, replayFile: false };

const key = 'sk_test';
let refuse = null, hook = null, looks = 0, stuck = false;
const settled = { status: 'finished', result: { winner: 'acc_1' }, ticks: 3, reason: null };
const signs = 'whsec_' + Buffer.alloc(32, 9).toString('base64');
const site = createServer((request, response) => {
    const url = new URL(request.url, 'http://site'), [, id, what] = /^\/api\/consensus\/matches(?:\/([^/]+))?(?:\/([^/]+))?$/.exec(url.pathname) ?? [];
    const say = (status, body) => response.writeHead(status, { 'content-type': 'application/json' }).end(JSON.stringify(body));
    if (refuse) return say(refuse, { error: 'Too many requests.' });
    if (request.headers.authorization !== `Bearer ${key}`) return say(401, { error: 'This key is unknown or revoked.' });
    if (url.pathname === '/api/consensus/webhook') {
        if (request.method === 'GET') return hook ? say(200, hook) : say(404, { error: 'This project has no webhook. PUT one here.' });
        if (request.method === 'DELETE') return hook = null, response.writeHead(204).end();
        let asked = '';
        return request.on('data', text => { asked += text; }).on('end', () => say(200, hook = { url: JSON.parse(asked).url, secret: signs, waiting: 0, lastDeliveredAt: null, lastFailure: null }));
    }
    if (url.pathname === '/api/consensus/usage') return say(200, { month: '2026-12', checks: 2, seconds: 1.5, limit: null, waiting: 0 });
    if (what === 'check') {
        // A machine takes it on the second look
        const { whole } = matches.get(id) ?? {};
        assert.equal(request.method, 'POST');
        if (!whole) return say(404, { error: 'This project has no such match.' });
        if (!whole.inputs) return say(409, { error: 'This match is still being played.' });
        const again = whole.check && whole.check.status !== 'failed';
        if (!again) whole.check = { status: 'waiting', result: null, ticks: null, reason: null, askedAt: whole.endedAt, checkedAt: null, seconds: null };
        looks = 0;
        return say(again ? 200 : 202, whole);
    }
    if (request.method === 'POST') {
        let asked = '';
        return request.on('data', text => { asked += text; }).on('end', () => {
            const { name, players, ...rest } = JSON.parse(asked);
            assert.equal(request.headers['content-type'], 'application/json');
            const made = match('2', `m_${'2'.repeat(32)}`, [], { ...unplayed, status: 'waiting', name, players, build: rest.build ?? null });
            say(201, { ...made, passes: Object.fromEntries(players.map((player, seat) => [player, `${made.room}_0${seat}_pass`])), rest });
        });
    }
    if (!id) {
        const all = [...matches.values()].map(m => m.whole), room = url.searchParams.get('room'), name = url.searchParams.get('name');
        if (name) return say(200, { matches: all.filter(m => m.name === name) });
        if (room) return say(200, { matches: all.filter(m => m.room === room) });
        const ended = all.filter(m => m.status === 'ended'), from = Number(url.searchParams.get('after') ?? 0), limit = Number(url.searchParams.get('limit') ?? 50);
        return say(200, { matches: ended.slice(from, from + limit), next: String(Math.min(from + limit, ended.length)), more: from + limit < ended.length });
    }
    const found = matches.get(id);
    if (!found) return say(404, { error: 'This project has no such match.' });
    if (!what) {
        if (found.whole.check?.status === 'waiting' && ++looks === 2 && !stuck) Object.assign(found.whole.check, settled, { checkedAt: found.whole.endedAt, seconds: 0.4 });
        return say(200, found.whole);
    }
    if (what === 'replay') return response.end(prw);
    const part = Number(url.searchParams.get('part'));
    response.end(found.inputs.subarray(part * 8, part * 8 + 8));
}).listen(0, '127.0.0.1');
await once(site, 'listening');
const address = `http://127.0.0.1:${site.address().port}`;

try {
    const replays = join(root, 'replays');
    const server = new ConsensusServer({ secretKey: key, replays, site: address });

    // Without a file of the build, a match counts for nothing: whoever plays a build of their own made it
    assert.deepEqual(await server.checkHere(finished), { status: 'unknown-build', result: null, ticks: 0, reason: null });
    const env = { PURRNET_SECRET_KEY: key, PURRNET_SITE: address }, command = join(web, 'packages', 'consensus', 'bin', 'purr-consensus.mjs');
    const added = await run(process.execPath, [command, 'add', 'ranked-1'], env);
    assert.equal(added.code, 0, added.said);
    assert.deepEqual(readFileSync(join(replays, `${build}.prw`)), prw, "the build's file is in the folder, and it's found while the server runs");

    const result = { winner: 1, score: 27, points: { 1: 5 }, said: '["$player",2]' };
    assert.deepEqual(await server.checkHere(finished), { status: 'finished', result, ticks: 3, reason: null });
    assert.deepEqual(await server.checkHere(short), { status: 'unfinished', result: { ...result, score: 18 }, ticks: 2, reason: null });
    assert.deepEqual(await server.checkHere(changed), { status: 'changed', result: null, ticks: 2, reason: null });
    for (const [bad, reason] of [[swapped, /aren't the ones the match says/], [nonsense, /refused these inputs/]]) {
        const { status, reason: said, result: none } = await server.checkHere(bad);
        assert.deepEqual([status, none], ['failed', null]);
        assert.match(said, reason);
    }
    assert.equal((await server.checkHere(another)).status, 'unknown-build');
    await assert.rejects(server.checkHere(playing), /still being played/);
    const slow = await new ConsensusServer({ secretKey: key, replays, site: address, seconds: 0.001 }).checkHere(finished);
    assert.deepEqual([slow.status, slow.reason], ['failed', 'The replay took longer than 0.001 seconds.']);
    const own = await new ConsensusServer({ secretKey: key, replays: id => id === build ? prw : null, site: address }).checkHere(finished);
    assert.equal(own.status, 'finished', 'the files can be kept anywhere');

    // A match for the players the studio names, whose result says them by those names
    const made = await server.create({ name: 'final 1', players: ['acc_1', 'acc_2'], region: 'france', expiresIn: 600 });
    assert.deepEqual(made.passes, { acc_1: `${made.room}_00_pass`, acc_2: `${made.room}_01_pass` });
    assert.deepEqual(made.rest, { region: 'france', expiresIn: 600 });
    assert.deepEqual([(await server.named('final 1')).id, await server.named('final 2')], [made.id, null]);
    await assert.rejects(server.checkHere(made), /hasn't been played/);
    const ranked = match('2', made.room, [opened, row(1), row(2), row(3), row(4)], { name: 'final 1', players: ['acc_1', 'acc_2'] });
    assert.deepEqual(await server.checkHere(ranked), { status: 'finished', result: { ...result, winner: 'acc_1', points: { acc_1: 5 } }, ticks: 3, reason: null });
    const byName = await run(process.execPath, [command, 'check', 'final 1', '--here'], env);
    assert.deepEqual([byName.code, JSON.parse(byName.out).result.winner], [0, 'acc_1']);
    matches.delete(ranked.id);

    const message = (type, data, { at = Date.now(), by = signs, id = finished.id } = {}) => {
        const body = JSON.stringify({ type, timestamp: new Date(at).toISOString(), data }), time = String(Math.floor(at / 1000));
        const mac = createHmac('sha256', Buffer.from(by.slice(6), 'base64')).update(`${id}.${time}.${body}`).digest('base64');
        return { body, headers: { 'webhook-id': id, 'webhook-timestamp': time, 'webhook-signature': `v1,${mac}` } };
    };
    // purrnet.dev runs it: asked and looked at again, or waited for
    const hosted = new ConsensusServer({ secretKey: key, site: `${address}//` });
    assert.equal((await hosted.askCheck(finished)).check.status, 'waiting');
    assert.equal((await hosted.match(finished.id)).check.status, 'waiting');
    assert.deepEqual(await hosted.check(finished.id), settled);
    assert.deepEqual(await hosted.check(finished), settled, 'one that is done is answered at once');
    assert.deepEqual((await hosted.match(finished.id)).check, { ...settled, askedAt: finished.endedAt, checkedAt: finished.endedAt, seconds: 0.4 });
    const checkedThere = message('match.checked', await hosted.match(finished.id));
    assert.equal(readWebhook(signs, checkedThere.headers, checkedThere.body).check.result.winner, 'acc_1');
    stuck = true;
    await assert.rejects(hosted.check(short, 1), error => error instanceof ConsensusError && error.again && /still waits/.test(error.message));
    stuck = false;
    await assert.rejects(hosted.check(playing), error => error.status === 409 && !error.again);
    await assert.rejects(hosted.check('9'.repeat(32)), error => error.status === 404);
    await assert.rejects(hosted.checkHere(finished), /set replays/);
    assert.equal((await hosted.usage()).seconds, 1.5);
    const there = await run(process.execPath, [command, 'check', 'ranked-1'], env);
    assert.deepEqual([there.code, JSON.parse(there.out)], [0, { id: finished.id, name: null, build, ...settled }]);
    for (const { whole } of matches.values()) whole.check = null;

    // The list, page by page, and a room's
    const seen = [];
    let after = null, more = true;
    while (more) {
        const page = await server.list({ after, limit: 4 });
        seen.push(...page.matches.map(m => m.room));
        ({ next: after, more } = page);
    }
    assert.deepEqual(seen, ['ranked-1', 'ranked-2', 'ranked-3', 'ranked-4', 'ranked-5', 'ranked-6']);
    assert.deepEqual(await server.ofRoom('ranked-2'), [short]);
    assert.deepEqual(await server.match(short.id), short);
    assert.equal(await server.match('9'.repeat(32)), null);

    // What is worth asking again, and what isn't
    const refused = async (from, status, again) => {
        const error = await from.list().then(() => null, e => e);
        assert(error instanceof ConsensusError);
        assert.deepEqual([error.status, error.again], [status, again]);
    };
    await refused(new ConsensusServer({ secretKey: 'sk_other', replays, site: address }), 401, false);
    await refused(new ConsensusServer({ secretKey: key, replays, site: 'http://127.0.0.1:1' }), 0, true);
    refuse = 429;
    await refused(server, 429, true);
    refuse = null;
    assert.throws(() => new ConsensusServer({ secretKey: 'pk_public', replays }), /starts with sk_/);
    await assert.rejects(Replay.load(Buffer.from('PRW1, but not one')), /no replay file/);
    assert.deepEqual(readResult('{"by":["$players",{"2":[["$player",2]]}],"text":["$player"],"map":{"$player":2}}', n => `account-${n}`),
        { by: { 'account-2': ['account-2'] }, text: ['$player'], map: { $player: 2 } });

    // Told of a match once it's over: Standard Webhooks' own example first, whose signature isn't of this code's making
    const now = Date.now;
    Date.now = () => 1614265330_000;
    const example = { 'webhook-id': 'msg_p5jXN8AQM9LWM0D4loKWxJek', 'webhook-timestamp': '1614265330',
        'webhook-signature': 'v1a,none v1,g0hM9SsE+OTPJTGt/tmIKtSyZlE3uFJELVlNIOLJ1OE=' };
    assert.throws(() => readWebhook('whsec_MfKQ9r8GKYqrTwjUPD8ILPZIo2LaLaSw', example, '{"test": 2432232314}'), TypeError, 'signed, and no message of ours');
    Date.now = now;
    assert.equal(await server.webhook(), null);
    const { secret } = await server.setWebhook('https://api.example.com/purrnet');
    assert.deepEqual([secret, (await server.webhook()).url], [signs, 'https://api.example.com/purrnet']);
    const told = message('match.ended', finished);
    assert.deepEqual(readWebhook(secret, told.headers, told.body), finished);
    assert.deepEqual(readWebhook(secret, new Headers(told.headers), Buffer.from(told.body)), finished);
    assert.equal((await server.checkHere(readWebhook(secret, told.headers, told.body))).status, 'finished');
    assert.equal(readWebhook(secret, ...Object.values(message('test', null)).reverse()), null);
    const forged = message('match.ended', finished, { by: 'whsec_' + Buffer.alloc(32, 8).toString('base64') });
    for (const [headers, body] of [[forged.headers, forged.body], [told.headers, told.body.replace('ranked-1', 'ranked-2')], [{ ...told.headers, 'webhook-id': short.id }, told.body],
        [{ ...told.headers, 'webhook-signature': '' }, told.body], [{}, told.body]]) assert.throws(() => readWebhook(secret, headers, body), /isn't signed/);
    const old = message('match.ended', finished, { at: now() - 600_000 });
    assert.throws(() => readWebhook(secret, old.headers, old.body), /too old/);
    assert.throws(() => readWebhook(key, told.headers, told.body), /starts with whsec_/);
    await server.removeWebhook();
    assert.equal(await server.webhook(), null);

    // The command, for a server in another language
    const checked = await run(process.execPath, [command, 'check', finished.id, '--here'], env);
    assert.equal(checked.code, 0, checked.said);
    assert.deepEqual(JSON.parse(checked.out).result, result);
    assert.equal((await run(process.execPath, [command, 'check', 'ranked-7'], env)).code, 3, "one that's still being played");
    assert.equal((await run(process.execPath, [command, 'check', 'nobodys'], env)).code, 3);
    assert.equal((await run(process.execPath, [command, 'check'], env)).code, 2);
    assert(!existsSync(join(replays, `${another.build}.prw`)));
    console.log('consensus_check: each kind of match comes to what it was, on a machine that never played it');
} finally {
    site.close();
}
