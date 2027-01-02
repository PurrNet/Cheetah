// Consensus rooms of the embed's own: players (consensus_rooms.c), a process each, meet
// through a balancer and a relay of PurrLay's protocol on this machine (consensus_local.mjs).
//
//   node consensus_rooms.mjs <purr_platform_consensus_rooms> [part of a case's name]
//   node consensus_rooms.mjs --web <browser> <purr_platform_consensus_rooms.html> <scratch folder> [part of a case's name]
//
// With --web each player is a frame of one page (consensus_rooms.html), in headless Chrome or Edge.

import { spawn } from 'node:child_process';
import { createSocket } from 'node:dgram';
import { appendFileSync, existsSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

import { createConsensus } from './consensus_local.mjs';
import { openPlayers } from './consensus_page.mjs';

const web = process.argv[2] === '--web';
const [program, only] = web ? [null, process.argv[6]] : process.argv.slice(2);
if (web && !existsSync(process.argv[3] ?? '')) {
    console.log('SKIPPED: no Chrome or Edge found. Set PURR_BROWSER to run web tests.');
    process.exit(0);
}
const page = web ? await openPlayers(...process.argv.slice(3, 6)) : null;
const KEY = 'pk_pub_' + 'a1'.repeat(32);

const within = (promise, seconds, what) => Promise.race([promise,
    new Promise((_, reject) => setTimeout(() => reject(new Error(`${what} took over ${seconds} seconds`)), seconds * 1000).unref())]);

function check(is, what) {
    if (!is) throw new Error(what);
}

// Several cases at once: each has a PurrLay of its own. One with a player who holds up their program is by itself on the
// web, after the others (`alone`): it would hold up all of the page
const cases = [], last = [];
const test = (name, { alone, ...options }, run) => (!only || name.includes(only)) && (web && alone ? last : cases).push(async () => {
    const lay = await createConsensus({ projects: [KEY], ...options });
    const log = [], players = [];
    const player = (who, args, steps, env = {}) => {
        const own = { PURR_RELAY: lay.url, PURR_PROJECT_KEY: KEY, ...env };
        const child = page ? page.player([...args, '--', ...steps], own.PURR_RELAY, own.PURR_PROJECT_KEY, own.unlinked)
            : spawn(program, [...args, '--', ...steps], { stdio: ['ignore', 'pipe', 'pipe'], env: { ...process.env, ...own } });
        const p = { child, lines: [], waiting: [], exited: new Promise(resolve => child.on('exit', resolve)) };
        for (const stream of [child.stdout, child.stderr]) {
            let rest = '';
            stream.setEncoding('utf8').on('data', chunk => {
                const lines = (rest + chunk).split(/\r?\n/);
                rest = lines.pop();
                for (const line of lines) {
                    log.push(`${who}: ${line}`);
                    p.lines.push(line);
                    p.waiting = p.waiting.filter(w => !w(line));
                }
            });
        }
        p.line = (pattern, seconds = 40) => within(new Promise((resolve, reject) => {
            const found = line => {
                const m = pattern.exec(line);
                if (m) resolve(m);
                else if (line.startsWith('FAIL')) reject(new Error(`${who}: ${line}`));
                return Boolean(m);
            };
            if (!p.lines.some(found)) p.waiting.push(found);
        }), seconds, `${who}: ${pattern}`);
        p.done = async () => {
            await p.line(/^done$/);
            check(await within(p.exited, 40, who + ' ending') === 0, who + ' failed'); // (A busy Windows takes over ten seconds to end one)
        };
        players.push(p);
        return p;
    };
    try {
        await run(lay, player);
        check(lay.apart === undefined, `the world came out differently for ${lay.apart}`);
        check(lay.unknown === undefined, `the relay heard a message of kind ${lay.unknown}`);
        console.log(`ok: ${name}`);
        return true;
    } catch (error) {
        console.log(`FAILED: ${name}: ${error.message}\n    ${log.join('\n    ')}`);
        console.log(`    asked: ${lay.asked.map(a => [a.path, a.headers.name, a.headers.region].filter(Boolean).join(' ')).join(', ')}`);
        return false;
    } finally {
        for (const p of players) p.child.kill();
        lay.close();
    }
});

const mode = ['--hosting', 'consensus'], hosts = ['--hosting', 'player'];
// Ports of this run's own: another checkout may run the same test at the same time
const ports = 20000 + process.pid % 10000 * 2;
const paths = lay => lay.asked.map(a => a.path);
const levels = p => p.lines.filter(l => l.startsWith('level ')).join('; ');
const to = (lay, key = KEY, regions = ['local']) => 'route:' + [lay.url, key, ...regions].join('|');
const network = ['--network', '1200', '--consensus'];

for (const beside of web ? [false] : [false, true]) test('two players meet, a third comes late, and each hears the others' + (beside ? ', each with a thread for the match' : ''),
    { regions: ['far', 'local'], slow: ['far'] }, async (lay, player) => {
    const env = beside ? { PURR_TEST_BESIDE: '1' } : {};
    // From a solo match that has run a while: the room's match is a fresh one. Each bumps once it saw three players, and
    // nobody leaves before all did, so that one slow to a frame can't miss the third's whole visit
    const a = player('opener', mode, ['ticks:60', 'open', 'opening', 'in', 'players:2', 'hold', 'held:60', 'release',
        'players:3', 'bump', 'bumps:4', 'players:1', 'leave'], env);
    const [, code, number, server, ticks] = await a.line(/^room (\w{6}) player (\d) server (\d) ticks (\d+)/);
    check(server === '0' && Number(ticks) < 50, `the room's match isn't a fresh one with no host: server ${server}, ${ticks} ticks`);
    const b = player('joiner', mode, [`join: ${code.toLowerCase()} `, 'in', 'players:2', 'bump', 'hold', 'held:60', 'players:3',
        'bump', 'bumps:4', 'leave'], env);
    await b.line(/^did held/);
    const c = player('late', [...mode, '--join', code], ['in', 'held:60', 'players:3', 'bump', 'bumps:4', 'leave'], env);
    const [, , second] = await b.line(/^room (\w{6}) player (\d)/), [, , third] = await c.line(/^room (\w{6}) player (\d)/);
    check(new Set([number, second, third]).size === 3, 'two players have one number');
    await Promise.all([a.done(), b.done(), c.done()]);
    if (beside) {
        // The late one's thread has the ticks it missed first, and its frames after
        const [, on, off] = await c.line(/^frames: (\d+) beside, (\d+) here$/);
        check(Number(on) > 0 && Number(off) > 0, `the late one had ${on} frames on the match's thread and ${off} off it`);
        const [, , none] = await a.line(/^frames: (\d+) beside, (\d+) here$/);
        check(none === '0', `the opener had ${none} frames off the match's thread`);
    }
    check(lay.farewells === 3 && lay.rooms.size === 0, `the relay heard ${lay.farewells} players leave, ${lay.rooms.size} rooms are left`);
    check(lay.batched > 0, 'no frame sent its messages as one');
    check(lay.told > 0 && lay.leftOut > 0 && lay.guessed > 0 && lay.hellos.join() === '1,1,1',
        `${lay.told} inputs told before their ticks, ${lay.leftOut} left out of them, ${lay.guessed} guessed right, by hellos of ${lay.hellos}`);
    const grants = lay.asked.filter(x => x.path.startsWith('/consensus/'));
    check(grants.length === 3 && grants[0].headers.region === 'local', 'not the region that answered');
    check(lay.asked.filter(x => !x.path.startsWith('/consensus/')).every(x => !('project_key' in x.headers)), 'a ping had the project key');
});

// The balancer tells whoever joins a room its relay and not where that is, so they look it up among the relays there are
const far = { regions: ['far', 'local'], slow: ['far'], hosts: { far: 'far.invalid' } };
for (const [way, options] of [['WebSocket', {}], web ? ['WebRTC', { webrtc: page.answer }] : ['UDP', { udp: {} }]]) {
    test(`everyone in a room can see its region (${way})`, { ...far, ...options }, async (lay, player) => {
        const a = player('opener', mode, ['region:', 'open', 'in', 'region:local', 'bumps:1', 'leave', 'region:']);
        const [, code] = await a.line(/^room (\w{6})/);
        const b = player('joiner', mode, ['join:' + code, 'in', 'region:local', 'players:2', 'leave', 'region:', 'join:' + code, 'in', 'region:local', 'bump', 'bumps:1', 'leave']);
        await b.done();
        await a.done();
        check(paths(lay).filter(p => p === '/servers').length === 2, `asked ${paths(lay)}`); // Once each, whatever it joins
    });
}
test('a ticket says the region of a relay that no list names', { ...far, hosts: { far: 'far.invalid', local: 'region.invalid' }, grant: { region: 'local' } }, async (lay, player) => {
    const a = player('opener', mode, ['open', 'in', 'region:local', 'bumps:1', 'leave', 'region:']);
    const [, code] = await a.line(/^room (\w{6})/);
    await player('joiner', mode, ['join:' + code, 'in', 'region:local', 'bump', 'bumps:1', 'leave']).done();
    await a.done();
    check(paths(lay).filter(p => p === '/servers').length === 1, `asked ${paths(lay)}`); // By the opener alone, to choose
});
test('a region the balancer lists later is seen later, and nobody waits for it', { unlisted: 1 }, async (lay, player) => {
    // The region said for its rooms is still that after a match in none
    const a = player('opener', [...mode, '--region', 'local'], ['ticks:10', 'region:', 'open', 'in', 'region:local', 'players:2', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    await player('joiner', [...mode, '--join', code], ['in', 'region:', 'bump', 'bumps:1', 'region:local', 'leave']).done();
    await a.done();
});

test('a relay that tells no inputs before their ticks has the same rooms', { early: false }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['in', 'players:2', 'hold', 'held:60', 'release', 'players:3', 'bump', 'bumps:3', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', [...mode, '--join', code], ['in', 'players:2', 'hold', 'held:60', 'players:3', 'bump', 'bumps:3', 'leave']);
    await b.line(/^did held/);
    const c = player('late', [...mode, '--join', code], ['in', 'held:60', 'players:3', 'bump', 'bumps:3', 'leave']);
    await Promise.all([a.done(), b.done(), c.done()]);
    check(!lay.told && !lay.guessed && lay.hellos.join() === '1,1,1', `${lay.told} told, ${lay.guessed} guessed, by hellos of ${lay.hellos}`);
});

// An engine that says nothing of hosting has Consensus rooms, as every engine of ours has; so does one whose word is no mode
test('no hosting said is Consensus', {}, async (lay, player) => {
    const a = player('opener', [], ['ticks:10', 'open', 'in', 'players:2', 'players:1', 'leave']);
    const [, code] = await a.line(/^told: asked \d+: ok (\w{6})$/);
    const b = player('joiner', ['--hosting', 'nobody'], ['ticks:10', 'join:' + code, 'in', 'players:2', 'wait:300', 'leave']);
    await Promise.all([a.done(), b.done()]);
    check(lay.asked.filter(x => x.path.startsWith('/consensus/')).length === 2, `asked ${paths(lay)}`);
});

// What a program with a menu hears of the session: the open asked for ends with its code and not before, a join with the
// match it got into, and who is there is whole from the first and then one at a time
test('an open and a join say how they went, and who comes and goes', {}, async (lay, player) => {
    const told = p => p.lines.filter(l => l.startsWith('told: ')).map(l => l.slice(6)).join('; ');
    const a = player('opener', mode, ['ticks:10', 'open', 'in', 'players:2', 'players:1', 'wait:1000', 'leave']);
    const [, code] = await a.line(/^told: asked \d+: ok (\w{6})$/);
    const b = player('joiner', mode, ['ticks:10', 'join:' + code, 'in', 'players:2', 'wait:300', 'leave']);
    await b.line(/^did leave/);
    await a.line(/^told: left 2$/);
    await Promise.all([a.done(), b.done()]);
    check(new RegExp(`^connected 1; connected 1; room ${code}; asked \\d+: ok ${code}; joined 2; left 2; gone Left: ; room $`).test(told(a)), `the opener was told: ${told(a)}`);
    check(new RegExp(`^connected 1; connected 2; room ${code}; asked \\d+: ok ${code}; gone Left: ; room $`).test(told(b)), `the joiner was told: ${told(b)}`);
    check(b.lines.includes('there: 1 2'), 'who was there as the joiner came wasn\'t told whole');
    // One that fails: nobody has the code
    const c = player('lost', mode, ['ticks:10', 'join:ABCDEF', 'gone']);
    await c.done();
    check(/^connected 1; gone \w+: (.+); asked \d+: \w+: \1$/.test(told(c)), `the lost one was told: ${told(c)}`);
});

// No machine runs the match, and each still has the latest ticks to look at: kept without a gap from the first it had,
// and one of them held while the match goes on
test('time travel keeps the ticks of a room and pauses on one', {}, async (lay, player) => {
    const a = player('opener', mode, ['keeps', 'ticks:30', 'open', 'in', 'players:2', 'travels:60', 'travels:60', 'bump', 'bumps:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['keeps', 'join:' + code, 'in', 'players:2', 'travels:60', 'bumps:1', 'leave']);
    await Promise.all([a.done(), b.done()]);
});

// What a developer changes in an editor's Inspector (purr_embed_match_field), which every machine puts in the match after
// the same tick: lay.apart hears of one that didn't
const refused = p => p.lines.filter(l => /^changed 0|shows another/.test(l));
test('a value changed in an editor changes in every editor of the room', {}, async (lay, player) => {
    const a = player('opener', mode, ['as:editor', 'ticks:10', 'tally:bumps=9', 'shows:bumps=9', 'bumps:9', 'open', 'in', 'bumps:0', 'players:2', 'editable',
        'tally:held=1000', 'held:1000', 'hold', 'held:1030', 'shows:marks=7', 'players:3', 'shows:marks=8', 'tally:level=5', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['as:editor', 'join:' + code, 'in', 'players:2', 'held:1000', 'tally:marks=7', 'held:1030', 'players:3',
        'level:5', 'leave']);
    await b.line(/^did held:1030/);
    // The match it replays has the changes at the ticks they were made in
    const c = player('late', [...mode, '--join', code], ['as:editor', 'in', 'held:1030', 'shows:marks=7', 'players:3', 'editable', 'tally:marks=8',
        'level:5', 'leave']);
    await Promise.all([a, b, c].map(p => p.done()));
    // In the match of its own before the room, a frame shows it
    check([a, b, c].map(p => refused(p).join()).join('') === 'changed 1, shows another: ', [a, b, c].map(refused).join('; '));
});
test('dragging a value sends no more than the room takes, and ends on the last', {}, async (lay, player) => {
    const drags = Array.from({ length: 150 }, (_, i) => 'tally:marks=' + (i + 1));
    const a = player('opener', mode, ['as:editor', 'open', 'in', 'players:2', 'editable', ...drags, 'bump', 'bumps:1', 'shows:marks=150', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['as:editor', 'join:' + code, 'in', 'players:2', 'bumps:1', 'shows:marks=150', 'wait:300', 'leave']);
    await Promise.all([a.done(), b.done()]);
    check(!refused(a).length, refused(a).join('; '));
});
test('a build in the room keeps its values from being changed, with why, until it leaves', {}, async (lay, player) => {
    const a = player('opener', mode, ['as:editor', 'open', 'in', 'editable', 'tally:held=1000', 'held:1000', 'players:2', 'fixed', 'tally:held=1',
        'players:1', 'editable', 'tally:bumps=50', 'bumps:50', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    await a.line(/^did held:1000/);
    // A developer's build takes what was changed before it came, and changes nothing itself
    const b = player('build', mode, ['as:development', 'join:' + code, 'in', 'held:1000', 'players:2', 'tally:held=2', 'wait:1000', 'leave']);
    await Promise.all([a.done(), b.done()]);
    const why = "player 2 isn't in an editor, and a match in a Consensus room can only be changed while everyone in it is.";
    check(a.lines.includes('fixed: ' + why) && a.lines.includes('changed 0, shows another: ' + why), 'the editor was told otherwise');
    check(b.lines.includes('changed 0, shows another: only an editor can change a match in a Consensus room.'), 'the build was told otherwise');
});
test("a release's build doesn't join a match that was changed, and says why", {}, async (lay, player) => {
    const a = player('opener', mode, ['as:editor', 'open', 'in', 'editable', 'tally:held=1000', 'held:1000', 'stay']);
    const [, code] = await a.line(/^room (\w{6})/);
    await a.line(/^did held:1000/);
    const b = player('release', mode, ['join:' + code, 'gone']);
    const [, said] = await b.line(/^gone \d+, server \d: (.*)/);
    check(/^A value of this match was changed in an editor's Inspector, .*\. Join from an editor, or open a new room\./.test(said), said);
    await b.done();
});
test('a match paused here alone is changed once it goes on', {}, async (lay, player) => {
    const a = player('opener', mode, ['as:editor', 'keeps', 'ticks:30', 'open', 'in', 'players:2', 'editable', 'travels:20', 'pause', 'fixed',
        'tally:held=1000', 'resume', 'editable', 'tally:held=1000', 'held:1000', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['as:editor', 'join:' + code, 'in', 'players:2', 'held:1000', 'leave']);
    await Promise.all([a.done(), b.done()]);
    check(refused(a).join() === 'changed 0, shows another: the match is paused on this machine alone, and goes on in its Consensus room. Resume it first.',
        refused(a).join('; '));
});

for (const direct of [false, true]) test('players hear what others tell them outside the match' + (direct ? ', beside the stream' : ''),
    !direct ? {} : web ? { webrtc: page.answer } : { udp: {} }, async (lay, player) => {
    const steps = ['in', 'players:3', 'talks:40', 'bump', 'bumps:3', 'leave'];
    const a = player('opener', [...mode, '--host'], steps);
    const [, code] = await a.line(/^room (\w{6})/);
    const rest = ['one', 'two'].map(who => player(who, [...mode, '--join', code], steps));
    await Promise.all([a, ...rest].map(p => p.done()));
    check(lay.passed >= 40, `the relay passed ${lay.passed}`);
    check(direct === lay.loosely > 0, `${lay.loosely} inputs came beside the stream`);
});

test('a relay from before packets has the game say so', { packets: false }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['in', 'ticks:10', 'unheard', 'leave']);
    await a.done();
    const [sent] = a.lines.filter(l => l.startsWith('sent '));
    check(/^sent 0: .*relay/.test(sent), sent);
});

test('a relay that takes no batches gets each message', { batches: false }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['in', 'asks-host', 'hold', 'held:60', 'bump', 'bumps:1', 'leave']);
    await a.done();
    const asked = a.lines.filter(l => l.startsWith('asked '));
    check(asked.length === 2 && /^asked 0: Session\.End: no machine runs a Consensus room's match.*Match\.Finish\(\)/.test(asked[0])
        && /^asked 0: Session\.Kick: no machine runs a Consensus room's match.*nobody can be sent out/.test(asked[1]), asked.join('; '));
    // Not how many: the relay plays a slow player's last input again, so 60 ticks held can be fewer inputs
    check(!lay.batched && lay.plain > 0, `${lay.batched} batches, ${lay.plain} inputs`);
});

// How a machine joins a match under way is its own to say, whatever opened the room: from the game's settings (20 seconds
// unless they say), its start's arguments, or as the game says it before a join
test('each player says how it joins, and how far it is', {}, async (lay, player) => {
    const a = player('opener', [...mode, '--late-joiners', 'never', '--host'], ['in', 'progress:100', 'players:4', 'players:1', 'leave', 'progress:0']);
    const [, code] = await a.line(/^room (\w{6})/);
    const rest = ['in', 'progress:100', 'players:4', 'wait:300', 'leave', 'progress:0'];
    const b = player('said', [...mode, '--late-joiners', 'always', '--join', code], rest);
    await b.line(/^room/);
    const c = player('set', mode, ['late:90', 'join:' + code, ...rest]);
    await c.line(/^room/);
    const d = player('unsaid', [...mode, '--late-joiners', 'maybe', '--join', code], rest);
    await Promise.all([a, b, c, d].map(p => p.done()));
    check(lay.lates.join() === '0,-1,90,20', `the relay heard ${lay.lates}`);
    check(d.lines.some(l => /--late-joiners ignored; it takes always, never, or the whole seconds from 1 to 3600.*'maybe'/.test(l)), 'no word of what it takes');
    check([a, b, c, d].every(p => p.lines.includes('progress 100, never back')), 'how far a join is went back');
});

// A program that stands still says nothing: after the timeout of whoever opened the room its player leaves the match for
// everybody, and is back by themselves as the program goes on, as the same player with what they say from then on
// Eight seconds of standing still, as the relay counts three of them and none in which it stood still itself
for (const beside of web ? [] : [false, true]) test('a player who stands still leaves the match and is back' + (beside ? ', with a thread for the match' : ''), {}, async (lay, player) => {
    const env = beside ? { PURR_TEST_BESIDE: '1' } : {};
    const a = player('opener', [...mode, '--timeout', '3', '--host'], ['in', 'players:2', 'bumps:1', 'players:1', 'players:2', 'bumps:2', 'bump', 'bumps:3', 'players:1', 'leave'], env);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', [...mode, '--timeout', '4', '--join', code], ['in', 'players:2', 'bump', 'bumps:1', 'frames:8000', 'frames:0', 'players:2', 'bump', 'bumps:3', 'leave'], env);
    await Promise.all([a.done(), b.done()]);
    check(lay.silent === 1, `${lay.silent} players fell silent`);
    check(lay.timeouts.join() === '3,4', `the hellos said ${lay.timeouts}`);
    check(b.lines.some(l => /this machine stood still for \d+\.\d seconds.* An online room can take a machine this silent out of the match until/.test(l)), 'no word of why');
    check(!b.lines.some(l => l.startsWith('gone')) && lay.over.udp + lay.over.websocket === 2, 'it joined again');
});

test('a player who stands still stays in the match of a relay from before that', { silence: false, alone: true }, async (lay, player) => {
    const a = player('opener', [...mode, '--timeout', '2', '--host'], ['in', 'players:2', 'bumps:1', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', [...mode, '--join', code], ['in', 'players:2', 'frames:3500', 'frames:0', 'bump', 'bumps:1', 'leave']);
    await Promise.all([a.done(), b.done()]);
    check(!lay.silent, 'it left the match');
});

const number = p => p.lines.filter(l => l.startsWith('room ')).map(l => l.split(' ')[3]).join();

// The commands of a seat are numbered on from its last player's, or the relay would close the connection
test('somebody new has the seat of a player who left, once every seat had one', { free: 2 }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['in', 'players:2', 'bumps:1', 'players:1', 'players:2', 'bumps:2', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('first', [...mode, '--join', code], ['in', 'players:2', 'bump', 'bumps:1', 'leave']);
    await b.done();
    await a.line(/^did players:1/);
    const c = player('second', [...mode, '--join', code], ['in', 'players:2', 'bumps:1', 'bump', 'bumps:2', 'leave']);
    await Promise.all([a.done(), c.done()]);
    check(lay.reseated === 1 && number(b) === '2' && number(c) === '2', `${lay.reseated} seats were given again: ${number(b)}, ${number(c)}`);
    check(a.lines.includes('told: left 2') && a.lines.lastIndexOf('told: joined 2') > a.lines.indexOf('told: left 2'), 'the opener was not told of each');
});

// Frames so slow that a player's whole visit is between two of them, and the next one's in the same seat begins there
for (const beside of web ? [] : [false, true]) test('who comes and goes while a program stands still is told all the same' + (beside ? ', with a thread for the match' : ''),
    { free: 2 }, async (lay, player) => {
    const env = beside ? { PURR_TEST_BESIDE: '1' } : {};
    const a = player('opener', [...mode, '--host'], ['in', 'ticks:10', 'frames:2500', 'frames:2500', 'frames:0', 'bumps:2', 'players:1', 'leave'], env);
    const [, code] = await a.line(/^room (\w{6})/);
    await a.line(/^did frames/);
    const b = player('first', [...mode, '--join', code], ['in', 'players:2', 'bump', 'bumps:1', 'leave'], env);
    await b.done();
    const c = player('second', [...mode, '--join', code], ['in', 'players:2', 'bumps:1', 'bump', 'bumps:2', 'leave'], env);
    await Promise.all([a.done(), c.done()]);
    const told = a.lines.filter(l => /^told: (joined|left)/.test(l)).join('; ');
    check(told === 'told: joined 2; told: left 2; told: joined 2; told: left 2', `the opener was ${told || 'told of nobody'}`);
});

test('a relay from before that has no seat for anyone new', { free: 2, seats: false }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['in', 'players:2', 'players:1', 'stay']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('first', [...mode, '--join', code], ['in', 'players:2', 'leave', 'join:' + code, 'in', 'players:2', 'leave']);
    await b.done();
    const c = player('second', [...mode, '--join', code], ['gone']);
    const [, why] = await c.line(/^gone \d+, server \d: (.*)/);
    check(why === 'The relay turned this player away. The room may be full or its match over.' && number(b) === '2,2', `${number(b)}: ${why}`);
});

// The first leaves, the fourth has their seat and the third leaves too: the first is somebody new in the third's seat, which
// is theirs from then on. Where all are taken they hear so, and come as anyone else after that
if (!web) test('a player whose seat is another\'s by now is somebody new', { free: 3 }, async (lay, player) => {
    const folder = mkdtempSync(join(tmpdir(), 'consensus-seats-')), go = name => join(folder, name), say = name => writeFileSync(go(name), 'go');
    try {
        const a = player('opener', [...mode, '--host'], ['in', 'players:3', 'stay']);
        const [, code] = await a.line(/^room (\w{6})/);
        const again = ['join:' + code, 'in', 'players:3'];
        const b = player('first', mode, [...again, 'bump', 'bumps:1', 'leave', 'until:' + go('back'), ...again, 'bump', 'bumps:2', 'leave',
            ...again, 'bump', 'bumps:3', 'leave', 'until:' + go('late'), 'join:' + code, 'gone', 'leave']);
        await b.line(/^room/);
        const c = player('third', [...mode, '--join', code], ['in', 'players:3', 'until:' + go('leave'), 'leave']);
        await b.line(/^did leave/);
        const d = player('fourth', [...mode, '--join', code], ['in', 'players:3', 'stay']);
        await d.line(/^did players:3/);
        say('leave');
        await c.done();
        say('back');
        await b.line(/^did bumps:3/);
        while (b.lines.filter(l => l === 'did leave').length < 3) await new Promise(r => setTimeout(r, 20));
        const e = player('fifth', [...mode, '--join', code], ['in', 'players:3', 'stay']);
        await e.line(/^did players:3/);
        say('late');
        const [, why] = await b.line(/^gone \d+, server \d: (.*)/);
        await b.done();
        check(/^The seat this player had is gone: .*, or another player has the seat\. Join again/.test(why), why);
        check(number(b) === '2,3,3' && number(d) === '2' && number(e) === '3', `they were ${[b, c, d, e].map(number).join('; ')}`);
        check(lay.reseated === 3, `${lay.reseated} seats were given again`);
    } finally {
        rmSync(folder, { recursive: true, force: true });
    }
});

for (const [why, says] of [[1, /^This match has gone on too long to check from its start \(Late Joiners is Always Checked\)/], [2, /^This machine is too slow to join this match/],
    [3, /^The game's code was changed while this match was played/], [4, /disagree on its world/], [5, /couldn't give this machine the match's world/]]) {
    test(`a player who can't be let in hears why (${why})`, { refuses: why }, async (lay, player) => {
        const a = player('opener', [...mode, '--host'], ['in', 'ticks:30', 'stay']);
        const [, code] = await a.line(/^room (\w{6})/);
        await a.line(/^did ticks/);
        const b = player('joiner', mode, ['late:-1', 'join:' + code, 'gone', 'progress:0']);
        const [, said] = await b.line(/^gone \d+, server \d: (.*)/);
        check(says.test(said), `it said "${said}"`);
        await b.done();
    });
}

// (Nobody leaves before the opener has seen what it waits for, which it says with the fourth bump)
test("what the game's filter says no to isn't predicted, and every machine has the same match", {}, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['in', 'players:2', 'runs:40', 'players:3', 'runs:40', 'bump', 'bumps:4', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', [...mode, '--join', code], ['in', 'runs:40', 'bump', 'players:3', 'bumps:4', 'leave']);
    await b.line(/^did bump/);
    const c = player('late', [...mode, '--join', code], ['in', 'runs:40', 'bump', 'bump', 'bumps:4', 'leave']);
    await Promise.all([a.done(), b.done(), c.done()]);
    for (const p of [a, b, c]) for (const l of p.lines.filter(l => l.startsWith('ran '))) check(/^ran [1-9]\d* steps, 0 frames/.test(l), l);
    check(!lay.apart, `worlds differ: ${lay.apart}`);
});

test('a tick longer than a message comes in parts', { piece: 40 }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['in', 'players:2', 'hold', 'held:30', 'bumps:1', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', [...mode, '--join', code], ['in', 'players:2', 'hold', 'held:60', 'bump', 'bumps:1', 'leave']);
    await Promise.all([a.done(), b.done()]);
    check(lay.parted > 0, 'every tick was sent whole');
});

test('a player who comes back has their place, lost or left', {}, async (lay, player) => {
    const a = player('opener', [...mode, '--host', '--region', 'local'], ['in', 'players:2', 'players:1', 'players:2', 'stay']);
    const [, code] = await a.line(/^room (\w{6})/);
    // Lost past tick 300, it comes back with the world it had there, which this relay lets go; left, it has none
    const b = player('joiner', mode, ['join:' + code, 'in', 'players:2', 'bump', 'bumps:1', 'ticks:330', 'gone', 'join:' + code, 'in',
        'players:2', 'bump', 'bumps:2', 'leave', 'join:' + code, 'in', 'players:2', 'bump', 'bumps:3', 'leave']);
    await b.line(/^did ticks:330/);
    lay.drop(code, 1);
    const [, why] = await b.line(/^gone \d+, server 0: (.*)/);
    check(/^Lost the connection to the relay\. Join the same room/.test(why), why);
    await b.done();
    const numbers = b.lines.filter(l => l.startsWith('room ')).map(l => l.split(' ')[3]);
    check(numbers.length === 3 && new Set(numbers).size === 1, `it was players ${numbers}`);
    check(lay.claims === 1, `it came back with a world ${lay.claims} times`);
    check(paths(lay).indexOf('/servers') > paths(lay).indexOf('/consensus/join'), 'the region was said, and the regions were asked for');
});

test('a code taken is another, and a region with no Consensus the next', { taken: 2, regions: ['one', 'two'], slow: ['two'], without: ['one'] },
    async (lay, player) => {
        await player('opener', [...mode, '--host'], ['in', 'leave']).done();
        const asked = lay.asked.filter(x => x.path === '/consensus/allocate').map(x => x.headers);
        check(asked.map(h => h.region).join() === 'one,one,one,two', 'regions ' + asked.map(h => h.region));
        check(new Set(asked.map(h => h.name)).size === 3, 'the codes tried: ' + asked.map(h => h.name));
    });

// A code asked for (--room): no order to start in, and nobody refused
const named = [...mode, '--room', 'FRXDAY', '--host'];
test('players who ask for one room meet in it, whoever comes first', {}, async (lay, player) => {
    const all = ['one', 'two', 'three'].map(who => player(who, named, ['in', 'players:3', 'wait:500', 'leave']));
    for (const p of all) check((await p.line(/^room (\w{6})/))[1] === 'FRXDAY', 'another room');
    await Promise.all(all.map(p => p.done()));
    check(lay.rooms.size === 0, `${lay.rooms.size} rooms are left`);
});

test('a room asked for that has another build is left to it, and this build meets in its own', {}, async (lay, player) => {
    lay.rooms.set('FRXDAY', { name: 'FRXDAY', build: '0'.repeat(64), seats: [] });
    const a = player('one', named, ['in', 'players:2', 'wait:500', 'leave']), b = player('two', named, ['in', 'players:2', 'wait:500', 'leave']);
    const [[, first], [, second]] = await Promise.all([a.line(/^room (\w{6})/), b.line(/^room (\w{6})/)]);
    check(first === second && first !== 'FRXDAY', `rooms ${first} and ${second}`);
    await a.line(/the room FRXDAY is running another build of this game/);
    await Promise.all([a.done(), b.done()]);
});

// A code the game gives its room (Session.Open(code: "FRXDAY")): the room has it, or doesn't open
const taken = /^told: asked \d+: Denied: Another room already has the code FRXDAY/;
test("a room opened with a code of the game's own has it, and one more with that code is told it is taken", {}, async (lay, player) => {
    const a = player('opener', mode, ['ticks:10', 'open-as: frx day ', 'in', 'players:2', 'players:1', 'leave']);
    check((await a.line(/^room (\w{6})/))[1] === 'FRXDAY', 'another room');
    const c = player('again', mode, ['ticks:10', 'open-as:FRXDAY', 'gone', 'solo', 'open-as:FRXDAZ', 'in', 'leave']);
    await c.line(taken);
    check((await c.line(/^room (\w{6})/))[1] === 'FRXDAZ', 'not the next code asked for');
    await c.done();
    const b = player('joiner', mode, ['join:FRXDAY', 'in', 'players:2', 'wait:300', 'leave']);
    await Promise.all([a.done(), b.done()]);
});
test('of two that open one code at once, one has the room and the other hears it is taken', {}, async (lay, player) => {
    const steps = ['ticks:10', 'open-as:FRXDAY', 'wait:4000', 'leave'];
    const both = [player('one', mode, steps), player('two', mode, steps)];
    await Promise.all(both.map(p => p.done()));
    const has = both.filter(p => p.lines.some(l => /^told: asked \d+: ok FRXDAY$/.test(l)));
    check(has.length === 1 && both.some(p => p !== has[0] && p.lines.some(l => taken.test(l))), `${has.length} have the room`);
});
test('a code left a moment ago opens again', {}, async (lay, player) => {
    const a = player('opener', mode, ['ticks:10', 'open-as:FRXDAY', 'in', 'leave', 'open-as:FRXDAY', 'in', 'leave']);
    await a.done();
    check(a.lines.filter(l => l.startsWith('room FRXDAY')).length === 2, a.lines.join('; '));
});
test('what is no code opens nothing, and an open room keeps its code', {}, async (lay, player) => {
    const a = player('opener', mode, ['ticks:10', 'open-as:FRIDAY', 'open-as:FRXDA', 'open-as:FRXDAYS', 'open-as:FRXDAY',
        'open-as:ABC234', 'open-as:frxday', 'in', 'open-as:ABC234', 'leave']);
    await a.done();
    const asked = a.lines.filter(l => l.startsWith('asked '));
    for (const at of [0, 1, 2]) check(/^asked 0: .*can't be a room's code.*6 characters/.test(asked[at]), asked[at]);
    check(asked[3] === 'asked 1: ' && /^asked 0: .*FRXDAY/.test(asked[4]) && asked[5] === 'asked 1: ' && /^asked 0: .*FRXDAY/.test(asked[6]),
        asked.join('; '));
    check(lay.asked.filter(x => x.path === '/consensus/allocate').every(x => x.headers.name === 'FRXDAY'), 'another code was asked for');
});

test('a build is registered by a program that can, the match going on until then', { registered: [] }, async (lay, player) => {
    const a = player('editor', mode, ['registers', 'ticks:30', 'open', 'opening', 'wait:300', 'register', 'gone', 'ticks:60', 'open',
        'register', 'in', 'leave']);
    const [, build] = await a.line(/^register (\w{64}) for 64, solo 1/);
    await a.line(/^did gone/); // Said to be registered, and it isn't: refused, not asked for over and over
    lay.refused = () => lay.registered.push(build); // The second time it is, by when the page asks again
    await a.done();
    check(lay.asked.filter(x => x.path === '/consensus/allocate').length === 4, 'refused twice, then refused and let in');
});

// ---- A match a studio's server made: each player joins with a pass of their own, and has the seat it says ----

const MATCH = '0f'.repeat(16), pass = (seat, match = MATCH) => `m_${match}_0${seat}_${'aB3-_xYz9k'.repeat(3).slice(0, 22)}`;
const seated = p => p.lines.filter(l => l.startsWith('room ')).map(l => l.split(' ').slice(1, 4).join(' ')).join('; ');
test('players with a pass each have its seat, whoever comes first', { matches: { [MATCH]: { players: 3 } } }, async (lay, player) => {
    // The second is there before the others, so it opens the room
    const b = player('second', mode, [`join: ${pass(1)}\n`, 'in', 'region:local', 'players:3', 'bump', 'bumps:3', 'players:1', 'leave', 'join:' + pass(1), 'gone']);
    await b.line(/^room/);
    const all = [0, 2].map(seat => player('seat ' + seat, seat ? [...mode, '--join', pass(seat)] : mode,
        [...seat ? [] : ['join:' + pass(seat)], 'in', 'region:local', 'players:3', 'bump', 'bumps:3', 'leave']));
    await Promise.all([b, ...all].map(p => p.done()));
    // The game hears the match's name, which gives nobody a seat
    check(seated(b) === `m_${MATCH} player 2`, seated(b));
    for (const seat of [0, 2]) check(seated(all[seat / 2]) === `m_${MATCH} player ${seat + 1}`, seated(all[seat / 2]));
    check(b.lines.some(l => /^gone \d+, server 0: This match is over\.$/.test(l)), 'the match was played again');
    const opened = lay.asked.filter(a => a.path === '/consensus/allocate');
    check(opened.length === 2 && opened[0].headers.name === pass(1) && opened[0].headers.region === 'local', 'who opened it');
    check(![b, ...all].some(p => p.lines.some(l => l.includes(pass(1)) && !l.startsWith('did '))), 'a pass was told');
});
test('players with a pass who come all at once meet', { matches: { [MATCH]: { players: 4 } }, regions: ['far', 'local'], slow: ['far'] }, async (lay, player) => {
    const all = [3, 2, 1, 0].map(seat => player('seat ' + seat, [...mode, '--join', pass(seat)], ['in', 'players:4', 'bump', 'bumps:4', 'leave']));
    await Promise.all(all.map(p => p.done()));
    all.forEach((p, i) => check(seated(p) === `m_${MATCH} player ${4 - i}`, seated(p)));
});
test('a game that was restarted has its seat back with its pass, and so does one that comes back', { matches: { [MATCH]: { players: 2 } } }, async (lay, player) => {
    const a = player('opener', mode, ['join:' + pass(0), 'in', 'players:2', 'bumps:3', 'leave']);
    await a.line(/^room/);
    const b = player('before', mode, ['join:' + pass(1), 'in', 'players:2', 'bump', 'bumps:1', 'gone', 'stay']);
    await b.line(/^did bumps:1/);
    // As the game runs elsewhere: the relay hasn't missed it there yet
    const c = player('after', mode, ['join:' + pass(1), 'in', 'players:2', 'bump', 'bumps:2', 'gone', `join:m_${MATCH}`, 'in', 'bump', 'bumps:3', 'leave']);
    check(/^Lost the connection/.test((await b.line(/^gone \d+, server 0: (.*)/))[1]), 'the seat was had twice');
    await c.line(/^did bumps:2/);
    lay.drop(`m_${MATCH}`, 1);
    await Promise.all([a.done(), c.done()]); // ...by the room its Session.room said
    check(seated(c) === `m_${MATCH} player 2; m_${MATCH} player 2`, seated(c));
});
test('a pass meets the build it is registered for', { registered: [], matches: { [MATCH]: { players: 2 } } }, async (lay, player) => {
    const a = player('editor', mode, ['registers', 'join:' + pass(1), 'register', 'in', 'leave']);
    lay.registered.push((await a.line(/^register (\w{64}) for 64/))[1]);
    await a.done();
    check(seated(a) === `m_${MATCH} player 2`, seated(a));
});
// A pass may be the first of its match, which then opens in the levels a room opened here would (Session.Open)
test('a match joined with a pass opens in the levels of who comes first', { matches: { [MATCH]: { players: 3 } } }, async (lay, player) => {
    const b = player('second', mode, ['starts:37', 'rooms:12', 'solo', 'forget', 'join:' + pass(1), 'in', 'players:3', 'bump', 'bumps:3', 'players:1', 'leave']);
    await b.line(/^room/);
    const a = player('first', mode, ['starts:8', 'solo', 'leave', 'forget', 'join:' + pass(0), 'in', 'players:3', 'bump', 'bumps:3', 'leave']);
    const c = player('third', [...mode, '--join', pass(2)], ['starts:47', 'in', 'players:3', 'bump', 'bumps:3', 'leave']);
    await Promise.all([a.done(), b.done(), c.done()]);
    check(b.lines.includes('solo in 37'), b.lines.join('; '));
    for (const [seat, p] of [a, b, c].entries()) {
        check(/^level 12, began in 12,/.test(levels(p)) && p.lines.includes('placed by 2'), `${levels(p)}, ${p.lines.filter(l => l.startsWith('placed'))}`);
        check(seated(p) === `m_${MATCH} player ${seat + 1}`, seated(p));
    }
});
test('a pass from no match opens in the level this player is in', { matches: { [MATCH]: { players: 2 } } }, async (lay, player) => {
    const a = player('first', mode, ['starts:4', 'leave', 'forget', 'join:' + pass(1), 'in', 'players:2', 'bump', 'bumps:2', 'leave']);
    await a.line(/^room/);
    const b = player('second', [...mode, '--join', pass(0)], ['starts:6', 'in', 'players:2', 'bump', 'bumps:2', 'leave']);
    await Promise.all([a.done(), b.done()]);
    for (const p of [a, b]) check(/^level 4, began in 4,/.test(levels(p)) && p.lines.includes('placed by 2'), levels(p));
});
test('a game started with a pass opens its match in its own level', { matches: { [MATCH]: { players: 2 } } }, async (lay, player) => {
    const a = player('first', [...mode, '--join', pass(1)], ['starts:6', 'in', 'players:2', 'bump', 'bumps:2', 'leave']);
    await a.line(/^room/);
    const b = player('second', mode, ['starts:4', 'solo', 'forget', 'join:' + pass(0), 'in', 'players:2', 'bump', 'bumps:2', 'leave']);
    await Promise.all([a.done(), b.done()]);
    for (const p of [a, b]) check(/^level 6, began in 6,/.test(levels(p)), levels(p));
});
// What a NetworkManager's room opens with is said by who is there first, in whatever seat
test('a pass as the name of a named room, which opens in the levels of who comes first', { warmup: 600, matches: { [MATCH]: { players: 3 } } }, async (lay, player) => {
    const b = player('second', network, ['starts:6', to(lay), 'makes:' + pass(1), 'in', 'players:3', 'bump', 'bumps:3', 'players:1', 'leave']);
    await within((async () => { while (!lay.rooms.get(`m_${MATCH}`)?.capacity) await new Promise(r => setTimeout(r, 2)); })(), 20, 'the room');
    const a = player('first', network, ['starts:8', to(lay), 'makes:' + pass(0), 'in', 'players:3', 'bump', 'bumps:3', 'leave']);
    await a.line(/^room/);
    const c = player('third', network, ['starts:47', to(lay), 'makes:' + pass(2), 'in', 'players:3', 'bump', 'bumps:3', 'leave']);
    await Promise.all([a.done(), b.done(), c.done()]);
    for (const [seat, p] of [a, b, c].entries()) {
        check(/^level 6, began in 6,/.test(levels(p)) && p.lines.includes('placed by 2'), `${levels(p)}, ${p.lines.filter(l => l.startsWith('placed'))}`);
        check(seated(p) === `m_${MATCH} player ${seat + 1}`, seated(p));
    }
});

// An editor with no project linked: its rooms need no build registered and are apart from every project's
test('editors with no project meet in rooms of their own', { registered: [] }, async (lay, player) => {
    const none = { PURR_PROJECT_KEY: '' };
    const a = player('opener', mode, ['registers', 'open', 'in', 'players:2', 'bump', 'bumps:1', 'players:1', 'leave'], none);
    const [, code] = await a.line(/^room (\w{6})/);
    const linked = player('linked', mode, ['registers', 'join:' + code, 'gone']);
    check(/^No room with the code \w{6} is running in this project/.test((await linked.line(/^gone \d+, server \d: (.*)/))[1]), 'a project joined it');
    await linked.done();
    const b = player('joiner', mode, ['registers', 'join:' + code, 'in', 'players:2', 'bumps:1', 'leave'], none);
    await Promise.all([a.done(), b.done()]);
    check(lay.rooms.size === 0, `${lay.rooms.size} rooms are left`);
    const asked = lay.asked.filter(x => x.path.startsWith('/consensus/') && !x.headers.project_key).map(x => x.headers.unlinked_players);
    check(asked.length === 2 && asked.every(most => most === '64'), `they said ${asked} players`);
});

// A temporary game's page (Purr.unlinked, or any page under purrgames.dev): a released build's rooms with no project
if (web) test('pages of a temporary game meet with no project', { registered: [] }, async (lay, player) => {
    const hosted = { PURR_PROJECT_KEY: '', unlinked: true };
    const a = player('opener', mode, ['open', 'in', 'players:2', 'bump', 'bumps:1', 'players:1', 'leave'], hosted);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', [...mode, '--join', code], ['in', 'players:2', 'bumps:1', 'leave'], hosted);
    await Promise.all([a.done(), b.done()]);
    const asked = lay.asked.filter(x => x.path.startsWith('/consensus/')).map(x => x.headers);
    check(asked.length === 2 && asked.every(h => !h.project_key && h.unlinked_players === '64'), 'they asked as no editor does');
});

test('a registration that failed says why, and a player that cannot says what to do', { registered: [] }, async (lay, player) => {
    const no = player('editor', mode, ['registers', 'open', 'register:Sign in to PurrNet first.', 'gone', 'ticks:30']);
    const [, server, why] = await no.line(/^gone \d+, server (\d): (.*)/);
    check(server === '1' && why === 'Sign in to PurrNet first.', `server ${server}: ${why}`);
    await no.done();
    const p = player('player', mode, ['open', 'gone']);
    check(/isn't registered for Consensus/.test((await p.line(/^gone \d+, server 1: (.*)/))[1]), 'the refusal');
    await p.line(/couldn't open the match to other players\. This build isn't registered/);
});

// Listed first is the far side of the world for most: a nearest region with no room to give sends its player to the next
// nearest, and a program that opens another room knows the order
for (const says of [false, true]) test(`the next nearest region${says ? ', from a balancer that says which have Consensus' : ''}`,
    { regions: ['far', 'none', 'near', 'nearest'], away: { far: 1600, near: 800 }, without: ['nearest', 'none'], slow: ['none'], says }, async (lay, player) => {
        const a = player('opener', mode, ['open', 'in', 'leave', 'wait:300', 'open', 'in', 'leave']);
        await a.done();
        const asked = lay.asked.filter(x => x.path === '/consensus/allocate').map(x => x.headers.region);
        check(asked.join() === (says ? 'near,near' : 'nearest,near,nearest,near'), 'regions ' + asked);
        check(paths(lay).filter(p => p === '/servers').length === 1, 'the regions were listed again');
        check(!paths(lay).some(p => p.startsWith('/relay/')), 'a relay was asked through the balancer');
    });

// Both have answered by the next frame, the one listed first after the other. One frame can take longer than they have to answer
for (const [how, ms, wait, far] of [['is busy', 900, 1500, 600], ['stands still', 5500, 6000, 3000]]) test(`the nearest region for a program that ${how}`,
    { regions: ['far', 'near'], away: { far, near: 20 }, alone: true }, async (lay, player) => {
    const a = player('opener', mode, [`frames:${ms}`, 'open', `wait:${wait}`, 'frames:0', 'in', 'leave']);
    await a.done();
    const asked = lay.asked.filter(x => x.path === '/consensus/allocate').map(x => x.headers.region);
    check(asked.join() === 'near', 'regions ' + asked);
});

const refusal = (name, options, args, env, steps, pattern, asks) => test(name, options, async (lay, player) => {
    const p = player('player', args, [...steps, 'gone'], env);
    const [, why] = await p.line(/^gone \d+, server \d: (.*)/);
    check(pattern.test(why), `it said "${why}"`);
    await p.done();
    if (asks !== undefined) check(lay.asked.length === asks, `asked ${paths(lay)}`);
});
// (A page has no editor to link a project in: it hears of the temporary links whose rooms need none)
const unlinked = web ? /^To play with others, publish this page to a temporary link .*link a free PurrNet project/
    : /^Consensus needs a PurrNet project outside the editor\. Link a free one/;
refusal('no project', {}, mode, { PURR_PROJECT_KEY: '' }, ['open'], unlinked, 0);
refusal('no project, joining', {}, mode, { PURR_PROJECT_KEY: '' }, ['join:FRXDAY'], unlinked, 0);
refusal('an editor with no project hears a room is not there', {}, mode, { PURR_PROJECT_KEY: '' }, ['registers', 'join:ZZZZZZ'],
    /^No room with the code ZZZZZZ is running among games with no PurrNet project linked/, 1);
refusal('a relay that wants a project', { unlinked: false }, mode, { PURR_PROJECT_KEY: '' }, ['registers', 'open'], /^This relay takes Consensus rooms of a linked/);
if (web) refusal('a hosted game that belongs to a project', { unlinked: false }, mode, { PURR_PROJECT_KEY: '', unlinked: true }, ['open'],
    /^This relay takes Consensus rooms of a linked/);
refusal('a secret key', {}, mode, { PURR_PROJECT_KEY: 'sk_' + 'a1'.repeat(32) }, ['open'], /isn't a public one/, 0);
refusal('a relay with no Consensus', {}, mode, { PURR_RELAY: 'ws://127.0.0.1:9' }, ['open'], /has no Consensus/, 0);
refusal('a project PurrLay does not know', { projects: [] }, mode, {}, ['open'], /doesn't know this game's project key/);
for (const [what, step] of [['opening', 'open'], ['joining', 'join:FRXDAY']])
    refusal(`a build its owner blocked, ${what} a room`, { blocked: true }, mode, {}, [step], /^This version of the game is out of date\. Update the game\./);
refusal('no region has it', { without: ['local'] }, mode, {}, ['open'], /^No region this project can use has Consensus/);
refusal('a room that is not there', {}, mode, {}, ['join:ZZZZZZ'], /^No room with the code ZZZZZZ/, 1);
refusal('a pass to no match of the project', {}, mode, {}, ['join:' + pass(0)], /^This pass is not for a match of this game\./, 1);
refusal('a pass with some of it missing', { matches: { [MATCH]: { players: 2 } } }, mode, {}, ['join:' + pass(0).slice(0, 50)], /^This pass is not for a match of this game\./, 1);
refusal('a pass with more to it', {}, mode, {}, ['join:' + pass(0) + '/more'], /^This isn't a whole pass/, 0);
refusal('a pass to a match of another version', { matches: { [MATCH]: { players: 2, build: 'ab'.repeat(32) } } }, mode, {}, ['join:' + pass(0)],
    /^This match is for another version of the game\. Update the game\./, 1);
refusal('a pass where no region opens it', { without: ['local'], matches: { [MATCH]: { players: 2 } } }, mode, {}, ['join:' + pass(0)],
    /^No region this project can use has Consensus/);
refusal('what is no code', {}, mode, {}, ['join:hello there'], /^'hello there' isn't a room code/, 0);
refusal('a relay of fewer players', { sized: false }, mode, {}, ['open'], /^The relay couldn't open the room\./);
refusal('a redirect', { redirect: 'http://127.0.0.1:9/elsewhere' }, [...mode, '--region', 'local'], {}, ['open'], /answered HTTP 302|didn't answer while opening a room/, 1);
refusal('a relay that is down', { down: true }, mode, {}, ['open'], /^Couldn't reach PurrLay's relay/);
refusal('an authenticator', {}, mode, {}, ['checks', 'open'], /checks its players with an authenticator/, 0);

if (!web) test('a port said is Player Hosted', {}, async (lay, player) => {
    const b = player('port', mode, [`openport:${ports}`, 'open-here', 'leave'], { PURR_RELAY: 'http://127.0.0.1:9' });
    check((await b.line(/^open here, consensus (\d)/))[1] === '0', 'a port said opened a Consensus room');
    await b.done();
    check(!lay.asked.length, `asked ${paths(lay)}`);
});

// Player Hosted, with no relay to reach: what failed is what the game is told
const nowhere = { PURR_RELAY: 'http://127.0.0.1:9' };
const unreachable = /PurrLay's balancer at http:\/\/127\.0\.0\.1:9 didn't answer .*Check the connection/;
if (!web) refusal('a Player Hosted room that cannot be reached', {}, hosts, nowhere, ['join:ABCDEF'], unreachable, 0);

// A Linux with no OpenSSL that loads (platform/tests/get_purr.mjs): the network isn't what is said to be wrong
if (!web && process.platform === 'linux') for (const [who, args] of [['Consensus', mode], ['Player Hosted', hosts]]) {
    test(`a ${who} room with no OpenSSL`, {}, async (lay, player) => {
        const folder = mkdtempSync(join(tmpdir(), 'consensus-rooms-'));
        try {
            for (const name of ['libssl.so.4', 'libssl.so.3', 'libssl.so.1.1']) writeFileSync(join(folder, name), 'no library');
            const p = player('player', args, ['join:FRXDAY', 'gone'], { PURR_RELAY: lay.url.replace('http:', 'https:'), LD_LIBRARY_PATH: folder });
            const [, why] = await p.line(/^gone \d+, server \d: (.*)/);
            check(/^Online rooms need a secure connection\. This system has no OpenSSL .* Install its openssl package/.test(why), `it said "${why}"`);
            await p.done();
        } finally {
            rmSync(folder, { recursive: true });
        }
    });
}
if (!web) test('a Player Hosted match with no port to be on either', {}, async (lay, player) => {
    const taken = createSocket('udp4').on('error', () => {}); // By another program already: as good
    await new Promise(resolve => taken.on('error', resolve).bind(7777, '127.0.0.1', resolve)); // Where a hidden host listens
    try {
        const p = player('host', hosts, ['open', 'gone'], { ...nowhere, PURR_HIDDEN: '1' });
        const [, why] = await p.line(/^gone \d+, server \d: (.*)/);
        check(unreachable.test(why), `it said "${why}"`);
        await p.done();
    } finally {
        taken.close();
    }
});
if (!web) test('a Player Hosted match on its port alone says why it has no room', {}, async (lay, player) => {
    const p = player('host', hosts, [`openport:${ports + 1}`, 'no-room', 'ticks:60', 'leave'], nowhere);
    const [, why] = await p.line(/^no room: (.*)/);
    check(unreachable.test(why), `it said "${why}"`);
    await p.done();
});

// A LAN game with no internet: the relay's address can't even be looked up, which Purr's own relay tries again for as long as
// the match goes on
if (!web) test('a match on a port opens at once where the relay cannot be reached', {}, async (lay, player) => {
    const p = player('host', hosts, [`openport:${ports + 2}`, 'stay'], { PURR_RELAY: 'ws://256.256.256.256' });
    await p.line(/^did openport/);
    const from = Date.now();
    const [, how] = await p.line(/^told: asked \d+: (.*)/, 30), took = (Date.now() - from) / 1000;
    check(/^ok : .*can't reach the relay at ws:\/\/256/.test(how) && took < 3, `after ${took} s it said "${how}"`);
});

test('a room that is opening is let go by what comes next', { slow: ['local'] }, async (lay, player) => {
    const a = player('opener', mode, ['open', 'opening', 'start', 'wait:3000', 'ticks:60', 'open', 'in', 'start', 'open', 'in', 'leave']);
    await a.done();
    const rooms = a.lines.filter(l => l.startsWith('room '));
    check(rooms.length === 2 && rooms[0].split(' ')[1] !== rooms[1].split(' ')[1], rooms.join(', '));
    check(lay.farewells === 2, `the relay heard ${lay.farewells} players leave`);
});

// Started with --host, as a Unity runner's start flags do: the room's match is the first, not one after a match alone
test('a game started to host waits for its room', { slow: ['local'] }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['alone', 'in', 'ticks:30', 'leave']);
    await a.done();
    check(Number(/ticks (\d+)/.exec(a.lines.find(l => l.startsWith('room ')))[1]) < 50, 'a match was played before the room');
});
test('a game started to host plays alone where its room did not open', { sized: false }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['alone', 'gone', 'ticks:30', 'leave']);
    const [, why] = await a.line(/^gone \d+, server 1: (.*)/);
    check(/^The relay couldn't open the room\./.test(why), `it said "${why}"`);
    await a.done();
});
test('a game started to host waits ten seconds at most', { taken: 1e9 }, async (lay, player) => { // The room is there and isn't, over and over
    const a = player('opener', named, ['alone', 'gone', 'ticks:30', 'leave']);
    const [, why] = await a.line(/^gone \d+, server 1: (.*)/);
    check(/^The room took too long to open/.test(why), `it said "${why}"`);
    await a.done();
});
test('a start that waits for its room gives way to what is asked', { slow: ['local'] }, async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['alone', 'start', 'ticks:30', 'leave']);
    const b = player('leaver', [...mode, '--host'], ['alone', 'leave', 'wait:3000', 'open', 'in', 'leave']);
    await Promise.all([a.done(), b.done()]);
    check(lay.farewells === 1, `the relay heard ${lay.farewells} players leave`);
});

// The match a player left is no reason they can't open a room: its match is a new one anyway
test('a player in no match opens a room', {}, async (lay, player) => {
    const a = player('opener', mode, ['open', 'in', 'leave', 'open', 'alone', 'in', 'hold', 'held:30', 'leave', 'open', 'alone',
        'start', 'wait:1000', 'ticks:30']);
    await a.done();
    const rooms = a.lines.filter(l => l.startsWith('room '));
    check(rooms.length === 2 && rooms[0].split(' ')[1] !== rooms[1].split(' ')[1], rooms.join(', '));
    check(lay.farewells === 2, `the relay heard ${lay.farewells} players leave`);
});
refusal('a player in no match hears why the room did not open', { sized: false }, mode, {}, ['leave', 'open'], /^The relay couldn't open the room\./);
if (!web) test('a player in no match opens one of their own', {}, async (lay, player) => { // Player Hosted: started and opened as one
    const p = player('host', hosts, ['leave', 'openport:47115', 'open-here', 'ticks:30', 'leave'], nowhere);
    await p.done();
});

// The levels a match's start opens with, as Unity gives it the scenes open (`levels`): the room's match has the opener's
test('a room is in the levels it was opened from, for everyone and from its first tick', {}, async (lay, player) => {
    const a = player('opener', mode, ['starts:37', 'rooms:12', 'solo', 'open', 'opening', 'forget', 'wait:0', 'in', 'players:3', 'bump', 'bumps:2', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['starts:37', 'solo', 'forget', 'join:' + code, 'in', 'players:3', 'bump', 'bumps:2', 'leave']);
    await b.line(/^room/);
    const c = player('late', mode, ['starts:5', 'forget', 'join:' + code, 'in', 'bumps:2', 'leave']);
    await Promise.all([a.done(), b.done(), c.done()]);
    check(a.lines.includes('solo in 37'), a.lines.join('; '));
    for (const p of [a, b, c]) check(/^level 12, began in 12,/.test(levels(p)), levels(p));
});
test('a match started and opened at once is the room\'s alone', { slow: ['local'] }, async (lay, player) => {
    const a = player('opener', mode, ['starts:4', 'opens', 'alone', 'in', 'leave']);
    await a.done();
    check(levels(a) === 'level 4, began in 4, first seen in 4', levels(a));
    const b = player('again', mode, ['starts:4', 'leave', 'forget', 'open', 'alone', 'in', 'leave']);
    await b.done();
    check(/^level 4, began in 4,/.test(levels(b)), levels(b));
});
test('players let in before the first tick start in the opener\'s level', { warmup: 1500 }, async (lay, player) => {
    const args = [...mode, '--room', 'FRXDAY'];
    const a = player('opener', args, ['starts:6', 'opens', 'forget', 'in', 'players:2', 'bump', 'bumps:2', 'leave']);
    await within((async () => { while (!lay.rooms.get('FRXDAY')?.capacity) await new Promise(r => setTimeout(r, 2)); })(), 20, 'the room');
    const b = player('second', args, ['starts:8', 'opens', 'forget', 'in', 'players:2', 'bump', 'bumps:2', 'leave']);
    await Promise.all([a.done(), b.done()]);
    for (const p of [a, b]) check(levels(p) === 'level 6, began in 6, first seen in 6', levels(p));
});
test('what of an opening comes after the first tick is still opened', { strays: 1 }, async (lay, player) => {
    const a = player('opener', mode, ['starts:67', 'open', 'in', 'players:2', 'bump', 'bumps:2', 'level:67', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['starts:8', 'join:' + code, 'in', 'level:67', 'players:2', 'bump', 'bumps:2', 'leave']);
    await Promise.all([a.done(), b.done()]);
    check(/^level 6(, began in 6,|7, began in 6,)/.test(levels(b)), levels(b)); // One command each, so none is lost or heard twice
});
test('a room that did not open leaves the match where it is', { sized: false }, async (lay, player) => {
    const a = player('opener', mode, ['starts:4', 'opens', 'alone', 'gone', 'solo', 'leave']);
    await a.done();
    check(a.lines.includes('solo in 4'), a.lines.join('; '));
});

// ---- What else reaches a relay than its WebSocket: UDP for a program, WebRTC for a page ----

const meet = async (lay, player) => {
    const a = player('opener', [...mode, '--host'], ['in', 'players:2', 'hold', 'held:60', 'release', 'bumps:1', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', [...mode, '--join', code], ['in', 'players:2', 'hold', 'held:60', 'bump', 'bumps:1', 'leave']);
    await Promise.all([a.done(), b.done()]);
    // Where packets are lost, a program's last may be one: the relay goes by its silence then (relay_udp.mjs, SILENCE)
    for (const end = Date.now() + 60000; lay.rooms.size && Date.now() < end;) await new Promise(next => setTimeout(next, 50));
    check(lay.farewells === 2 && lay.rooms.size === 0, `the relay heard ${lay.farewells} players leave, ${lay.rooms.size} rooms are left`);
};
const came = (lay, way, n) => check(lay.over[way] === n && Object.values(lay.over).reduce((a, b) => a + b) === n,
    `they came by ${JSON.stringify(lay.over)}, not ${n} by ${way}`);
// Every input beside the stream but the first ones, before the relay said it takes them so, and each message with those of the
// three ticks before it too, which were in time yet. A busy machine sends few messages, each with a whole frame's ticks
const besides = lay => check(lay.loosely > 40 && !lay.thin && lay.inOrder < 20, `${lay.loosely} inputs came beside the stream in `
    + `${lay.letters} messages, ${lay.thin} of them without one said before, and ${lay.inOrder} on it`);
if (web) test('a page meets others over WebRTC', { webrtc: page.answer }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'webrtc', 2);
    besides(lay);
});
if (web) test('a page meets others over WebRTC on a relay that takes nothing beside the stream', { webrtc: page.answer, loose: false }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'webrtc', 2);
    check(!lay.loosely, `${lay.loosely} inputs came beside it`);
});
if (web) test('a page whose relay has no gateway free is on its WebSocket', { webrtc: () => null }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'websocket', 2);
});
if (web) test('a page whose offer is never answered is on its WebSocket', { webrtc: () => new Promise(() => {}) }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'websocket', 2);
});
// Whether a message of a player's has what their machine said of a tick it ran beside its inputs
function reports(m) {
    if (m[0] !== 0x17 && m[0] !== 0x1e) return false;
    for (let i = 0, at = m[0] === 0x1e ? 3 : 2; i < m[1]; i++, at += 4 + (m[at] || 8)) if (!m[at]) return true;
    return false;
}
// Ticks that take most of their time come several in a frame, as the others' presses have them run again. What's pressed goes
// before them, not with the rest of the frame: it would be late by all they take
for (const [way, udp, named] of web ? [['WebSocket', null]] : [['WebSocket', null], ['UDP', {}], ['a named room', {}, true]]) test(`a machine whose ticks take long sends its inputs first (${way})`, { udp, margins: true, alone: true }, async (lay, player) => {
    // No clock says it, as this relay may read late: the program's ticks wait until it has the press (PURR_TEST_PRESSED). A
    // page's can't wait for that. There it comes without what the frame's ticks have the program say, which goes at its end
    const folder = mkdtempSync(join(tmpdir(), 'consensus-first-')), pressed = join(folder, 'pressed');
    const pages = { first: 0, late: 0 };
    lay.pressed = (slot, message) => {
        if (slot !== 1) return;
        pages[reports(message) ? 'late' : 'first']++;
        appendFileSync(pressed, '.');
    };
    try {
        writeFileSync(pressed, '');
        const a = player('quick', named ? network : [...mode, '--host'], [...named ? [to(lay), 'makes:slow'] : [], 'in', 'players:2', 'drums:100', 'players:1', 'leave']);
        const code = named ? await a.line(/^did in$/) : (await a.line(/^room (\w{6})/))[1];
        const b = player('slow', named ? network : [...mode, '--join', code], [...named ? [to(lay), 'enters:slow'] : [], 'in', 'players:2', 'busy:16', 'wait:1000', 'drums:400', 'wait:8000', 'leave'],
            { PURR_TEST_PRESSED: pressed });
        await Promise.all([a.done(), b.done()]);
        const { first, late } = web ? pages : { first: b.lines.filter(l => l === 'press first').length, late: b.lines.filter(l => l === 'press late').length };
        // (One that sends after its ticks has none. A press in a frame that begins no new tick goes with the next one's)
        check(first >= 5 && first > late, `${first} of ${first + late} presses came before the ticks of their frame were over`);
    } finally {
        rmSync(folder, { recursive: true, force: true });
    }
});
// The relay closes its players' links a while after a match's last tick, when a slow one has seconds of it left to run
for (const [way, udp, named] of web ? [['WebSocket', null]] : [['WebSocket', null], ['UDP', {}], ['a named room', {}, true]]) test(`a machine too slow for its match plays it to the end (${way})`, { udp, ends: 200, alone: true }, async (lay, player) => {
    const a = player('quick', named ? network : [...mode, '--host'], [...named ? [to(lay), 'makes:slow'] : [], 'in', 'players:2', 'ticks:200', 'gone']);
    const code = named ? await a.line(/^did in$/) : (await a.line(/^room (\w{6})/))[1];
    const b = player('slow', named ? network : [...mode, '--join', code], [...named ? [to(lay), 'enters:slow'] : [], 'in', 'players:2', 'busy:45', 'ticks:200', 'gone']);
    for (const p of [a, b]) {
        const [, why, said] = await p.line(/^gone (\d+), server \d: (.*)/);
        check(why === '5', `the match ended with ${why}: ${said}`);
        await p.done();
    }
});
// ...and one who stops their program's network in those seconds has left
if (!web) test('a slow player can leave a match whose room is over', { ends: 200 }, async (lay, player) => {
    const folder = mkdtempSync(join(tmpdir(), 'consensus-over-')), over = join(folder, 'over');
    try {
        const a = player('quick', network, [to(lay), 'makes:slow', 'in', 'players:2', 'ticks:200', 'gone']);
        await a.line(/^did in$/);
        const b = player('slow', network, [to(lay), 'enters:slow', 'in', 'players:2', 'busy:45', 'until:' + over, 'stops', 'gone']);
        await a.done();
        writeFileSync(over, 'go');
        const [, why, said] = await b.line(/^gone (\d+), server \d: (.*)/);
        check(why === '0', `it ended with ${why}: ${said}`);
        await b.done();
    } finally {
        rmSync(folder, { recursive: true, force: true });
    }
});
if (!web) test('players meet over UDP', { udp: {} }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'udp', 2);
    besides(lay);
});
if (!web) test('players meet over UDP on a relay that takes nothing beside the stream', { udp: {}, loose: false }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'udp', 2);
    check(!lay.loosely, `${lay.loosely} inputs came beside it`);
});
if (!web) test('players meet over UDP that loses one packet in ten', { udp: { loss: 0.1 } }, async (lay, player) => {
    await meet(lay, player);
    check(lay.over.udp > 0, 'nobody came by UDP');
});
if (!web) test('players meet over UDP with a relay on Windows, whose TLS has no ChaCha20', { udp: { ciphers: 'TLS_AES_128_GCM_SHA256' } }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'udp', 2);
});
if (!web) test('a relay that does not answer over UDP is on its WebSocket', { udp: { silent: true } }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'websocket', 2);
});
if (!web) test('a relay with another certificate than its ticket says is not spoken to over UDP', { udp: { other: true } }, async (lay, player) => {
    await meet(lay, player);
    came(lay, 'websocket', 2);
});
if (!web) test('a player lost over UDP comes back to their place', { udp: {} }, async (lay, player) => {
    const a = player('opener', [...mode, '--host', '--region', 'local'], ['in', 'players:2', 'players:1', 'players:2', 'stay']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['join:' + code, 'in', 'players:2', 'bump', 'bumps:1', 'gone', 'join:' + code, 'in', 'players:2',
        'bump', 'bumps:2', 'leave']);
    await b.line(/^did bumps:1/);
    lay.drop(code, 1);
    check(/^Lost the connection to the relay/.test((await b.line(/^gone \d+, server 0: (.*)/))[1]), 'why it was lost');
    await b.done();
    came(lay, 'udp', 3);
});

// ---- Rooms of another program's network, by a name (Unity's NetworkManager): purr_embed_consensus_room ----

const direct = web ? { webrtc: page.answer } : { udp: {} };
test('a room of another program\'s network, by its name', direct, async (lay, player) => {
    const a = player('host', network, [to(lay), 'makes:Friday-1', 'in', 'region:local', 'players:2', 'bumps:1', 'players:1', 'leave']);
    const [, name] = await a.line(/^room (\S+) player 1/);
    check(name === 'Friday-1', `it's in ${name}`);
    const b = player('client', network, [to(lay), 'enters:Friday-1', 'in', 'region:local', 'players:2', 'bump', 'bumps:1', 'leave']);
    await Promise.all([a.done(), b.done()]);
    const by = web ? 3 : 1;
    check(a.lines.includes(`roster 1 0 by ${by}`) && a.lines.includes(`roster 3 0 by ${by}`), 'who was in: ' + a.lines.filter(l => l.startsWith('roster')));
    const asked = lay.asked.filter(x => x.path.startsWith('/consensus/')).map(x => x.headers);
    check(asked.length === 2 && asked.every(h => h.project_key === KEY && h.name === 'Friday-1'), JSON.stringify(asked));
    check(paths(lay).indexOf('/servers') > paths(lay).indexOf('/consensus/join'), 'the regions were said, and asked for');
});
test('a named room goes to the next region where one has none', { regions: ['one', 'two'], without: ['one'] }, async (lay, player) => {
    await player('host', network, [to(lay, KEY, ['one', 'two']), 'makes:next', 'in', 'leave']).done();
    check(lay.asked.filter(x => x.path === '/consensus/allocate').map(x => x.headers.region).join() === 'one,two', 'regions');
});
// Its name is free a moment after its last player's goodbye, which the relay is slow to close it at
test('a named room just left is made again', { kept: ['again'] }, async (lay, player) => {
    const a = player('host', network, [to(lay), 'makes:again', 'in', 'ticks:20', 'leave', 'makes:again', 'in', 'leave']);
    const asked = () => lay.asked.filter(x => x.path === '/consensus/allocate').length;
    await a.line(/^did leave$/);
    await within((async () => { while (asked() < 2) await new Promise(r => setTimeout(r, 2)); })(), 20, 'asking again');
    clearInterval(lay.rooms.get('again').timer);
    lay.rooms.delete('again');
    lay.kept.length = 0;
    await a.done();
    check(asked() > 2, 'it was asked for once');
});
// ...and one that stays taken is refused as any other, within seconds, as is another's at once
test('a named room just left whose name stays taken is refused', { kept: ['mine'] }, async (lay, player) => {
    const p = player('host', network, [to(lay), 'makes:mine', 'in', 'leave', 'makes:mine', 'gone', 'makes:mine', 'gone']);
    await p.line(/^did leave$/);
    const began = performance.now();
    check(/^A room named 'mine' is already running/.test((await p.line(/^gone \d+, server 0: (.*)/))[1]), 'the refusal');
    check(performance.now() - began > 3500, 'it gave up on the name at once');
    const asked = lay.asked.length;
    await p.done();
    check(lay.asked.length === asked + 1, 'a name that was given up is asked for again and again');
});
// A relay on this machine with no balancer, as unity/tests/consensus.mjs runs one: no ticket, and an older welcome
test('a named room of a relay on this machine that says it the older way', { older: true }, async (lay, player) => {
    const a = player('host', network, [`port:${lay.port}`, 'route:||', 'makes:near', 'in', 'bump', 'bumps:1', 'region:', 'leave']);
    await a.done();
    check(!lay.asked.length, `asked ${paths(lay)}`);
});
// Leaving before the relay has answered: the seat it kept for this player is on its way, and joining again takes it. A
// page hears nothing once it closes
for (const udp of web ? [] : [null, {}]) test(`a player who left before their seat came has it (${udp ? 'UDP' : 'WebSocket'})`, { udp, late: 1 }, async (lay, player) => {
    const folder = mkdtempSync(join(tmpdir(), 'consensus-rooms-')), heard = join(folder, 'heard');
    try {
        const a = player('host', network, [to(lay), 'makes:slow', 'until:' + heard, 'leave', 'enters:slow', 'in', 'leave']);
        await within((async () => { while (!lay.hellos.length) await new Promise(next => setTimeout(next, 2)); })(), 20, 'its hello');
        writeFileSync(heard, '');
        const [, seat] = await a.line(/^room slow player (\d)/);
        check(seat === '1', `it's player ${seat}: its first seat is nobody's for two minutes`);
        await a.done();
    } finally {
        rmSync(folder, { recursive: true });
    }
});
// Where no project is linked: Unity's page on purrgames.dev was given no room, and an editor its own
if (web) test('a NetworkManager\'s room on a temporary game\'s page needs no project', { registered: [] }, async (lay, player) => {
    const hosted = { PURR_PROJECT_KEY: '', unlinked: true };
    const a = player('host', network, [to(lay, ''), 'makes:tonight', 'in', 'players:2', 'players:1', 'leave'], hosted);
    await a.line(/^room tonight/);
    const b = player('client', network, [to(lay, ''), 'enters:tonight', 'in', 'players:2', 'leave'], hosted);
    await Promise.all([a.done(), b.done()]);
    const asked = lay.asked.filter(x => x.path.startsWith('/consensus/')).map(x => x.headers);
    check(asked.length === 2 && asked.every(h => !('project_key' in h) && h.unlinked_players === '64'), JSON.stringify(asked));
});
test('a named room\'s build is registered by a program that can', { registered: [] }, async (lay, player) => {
    const a = player('editor', network, ['registers', to(lay), 'makes:mine', 'register', 'in', 'leave']);
    const [, build] = await a.line(/^register (\w{64}) for 64/);
    lay.registered.push(build);
    await a.done();
});
// Every refusal is in one list (refused in platform/src/consensus.c), in words that name what is set where
const refusedRoom = (name, options, route, step, pattern, asks) => test('a named room: ' + name, options, async (lay, player) => {
    const p = player('player', network, [route(lay), step, 'gone'], { PURR_PROJECT_KEY: '' });
    const [, why] = await p.line(/^gone \d+, server 0: (.*)/);
    check(pattern.test(why), `it said "${why}"`);
    await p.done();
    if (asks !== undefined) check(lay.asked.length === asks, `asked ${paths(lay)}`);
});
refusedRoom('not there', {}, to, 'enters:nowhere', /^No room named 'nowhere' is running in this project\. Check Room Name .*StartHost\(\)/, 1);
refusedRoom('taken', { taken: 1 }, to, 'makes:taken', /^A room named 'taken' is already running\. Join it with StartClient\(\)/, 1);
refusedRoom('no name', {}, to, 'makes:no name', /^Room Name has 1 to 64 letters/, 0);
refusedRoom('no project', {}, lay => to(lay, ''), 'makes:room', web ? /^To play with others, publish this page/
    : /^Consensus needs a project outside the editor\. Link a free one in Tools\/PurrNet\/PurrServices/, 0);
refusedRoom('a build not registered', { registered: [] }, to, 'makes:room', /^This build isn't registered for Consensus\. Play it once in a Unity Editor/, 1);
refusedRoom('a project not known', { projects: [] }, to, 'makes:room', /Tools\/PurrNet\/PurrServices, or set PurrTransport\.projectKey/, 1);
refusedRoom('no region has it', { without: ['local'] }, to, 'makes:room', /^No region asked for has Consensus right now\. Set another Region on PurrTransport/, 1);
refusedRoom('a server with no Consensus', {}, lay => to(lay).replace(lay.url, 'http://example.com'), 'makes:room', /has no Consensus, .*Master Server under Advanced/, 0);
refusedRoom('a server that does not answer', {}, lay => to(lay).replace(/:\d+\|/, ':9|'), 'makes:room', /^PurrLay at http:\/\/127\.0\.0\.1:9 didn't answer/, 0);
// A ticket sends a player nowhere but to a relay: on this machine from a balancer on it, with no more than its name and port
for (const grant of [{ host: 'relay.invalid' }, { host: '127.0.0.1/path' }, { host: 'user@127.0.0.1' }, { host: 'localhost' }, { webSocketsPort: 0 },
    { webSocketsPort: 65536 }, { roomName: 'another' }, { build: 'ab'.repeat(32) }, { ticket: 'short' }, { protocol: 2 }]) {
    refusedRoom(`a ticket with ${JSON.stringify(grant)}`, { grant }, to, 'makes:room', /^PurrLay's answer doesn't fit this build of the game/, 1);
}

const results = [];
const queue = cases.slice();
await Promise.all(Array.from({ length: 6 }, async () => {
    for (let run; (run = queue.shift());) results.push(await run());
}));
for (const run of last) results.push(await run());
if (page) results.push(await page.close());
console.log(results.every(Boolean) ? 'ok: Consensus rooms' : 'FAILED');
process.exit(results.every(Boolean) ? 0 : 1);
