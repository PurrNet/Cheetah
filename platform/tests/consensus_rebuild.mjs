// The game's code changed while a Consensus room plays on: players (consensus_rooms.c
// over purr/embed.h's library_dir), a process and a folder of builds each as developers with an editor each have, meet
// over a relay on this machine (consensus_local.mjs), which compares what each says every tick's world hashes to.
//
//   node consensus_rebuild.mjs <purr_platform_consensus_rebuild> <scratch folder> <generated C> <first> <bumps> <wider> <shown> <fewer>
//
// With PURR_TEST_PURRLAY=<purrnet-website> the relay is PurrLay's own, built from its repository, on this machine
// (purrlay_site.mjs), and players also join after a change. No test runs it so.

import { spawn } from 'node:child_process';
import { copyFileSync, mkdirSync, readFileSync, renameSync, rmSync, writeFileSync } from 'node:fs';
import { basename, extname, join } from 'node:path';

import { createConsensus } from './consensus_local.mjs';

const [program, scratch, generated, first, bumps, wider, shown, fewer] = process.argv.slice(2);
const KEY = 'pk_pub_' + 'a1'.repeat(32);
const site = process.env.PURR_TEST_PURRLAY;
const purrlay = site ? await (await import('./purrlay_site.mjs')).createPurrlay(site, KEY) : null;
// Every build under its simulation's identity, where the tools take them from (consensus_rooms.c)
const edits = join(scratch, 'edits');
rmSync(edits, { recursive: true, force: true });
mkdirSync(edits, { recursive: true });
const identity = library => /PURR_SIMULATION_ID "(\w{64})"/.exec(
    readFileSync(join(generated, basename(library, extname(library)).replace(/^lib/, ''), 'game_identity.c'), 'utf8'))[1];
for (const build of [first, bumps, wider]) copyFileSync(build, join(edits, identity(build)));
const mode = ['--hosting', 'consensus'];

function check(is, what) {
    if (!is) throw new Error(what);
}

const cases = [];
const least = 100; // Worlds a case has compared at the least
const test = (name, run, options = {}) => cases.push(async at => {
    // A match lasts until the test has seen what it came for, however slow the machine is: `until`, a player's step, is
    // over at `go`
    const going = join(scratch, `${at}-go`), until = 'until:' + going;
    rmSync(going, { force: true });
    const lay = purrlay ?? await createConsensus({ projects: [KEY], ...options });
    const log = [], players = [];
    const player = (who, args, steps, build = first, tool = null) => {
        const folder = join(scratch, `${at}-${who}`);
        rmSync(folder, { recursive: true, force: true });
        mkdirSync(folder, { recursive: true });
        const p = { lines: [], waiting: [], builds: 0 };
        p.save = library => { // As purr publishes a build: whole, then renamed into place
            const path = join(folder, `game-${++p.builds}`);
            copyFileSync(library, path + '.part');
            renameSync(path + '.part', path + extname(library));
        };
        p.save(build);
        const held = folder + '-held';
        rmSync(held, { recursive: true, force: true });
        mkdirSync(held);
        let saves = 0;
        p.edit = (library, sent = true) => { // Saved while the match takes only what everyone has
            writeFileSync(join(held, 'saving'), identity(library) + (sent ? '' : '.'));
            renameSync(join(held, 'saving'), join(held, `save-${++saves}`));
        };
        p.child = spawn(program, [...args, '--', ...steps], { stdio: ['ignore', 'pipe', 'pipe'],
            env: { ...process.env, PURR_RELAY: lay.url, PURR_PROJECT_KEY: KEY, PURR_TEST_BUILDS: folder,
                ...(tool ? { PURR_TEST_TOOL: tool, PURR_TEST_HELD: held, PURR_TEST_EDITS: edits, PURR_TEST_SUFFIX: extname(build) } : {}) } });
        p.exited = new Promise(resolve => p.child.on('exit', resolve));
        for (const stream of [p.child.stdout, p.child.stderr]) {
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
        p.line = (pattern, seconds = 40) => new Promise((resolve, reject) => {
            const found = line => {
                const m = pattern.exec(line);
                if (m) resolve(m);
                else if (line.startsWith('FAIL')) reject(new Error(`${who}: ${line}`));
                return Boolean(m);
            };
            if (p.lines.some(found)) return;
            p.waiting.push(found);
            setTimeout(() => reject(new Error(`${who}: ${pattern} took over ${seconds} seconds`)), seconds * 1000).unref();
        });
        p.done = async () => {
            await p.line(/^done$/);
            check(await p.exited === 0, who + ' failed');
        };
        p.says = pattern => p.lines.some(l => pattern.test(l));
        players.push(p);
        return p;
    };
    try {
        await run(lay, player, until, async () => {
            for (let i = 0; !purrlay && lay.reports <= least && i < 400; i++) await new Promise(r => setTimeout(r, 50));
            writeFileSync(going, '');
        });
        check(lay.apart === undefined, `the world came out differently for ${lay.apart}`);
        check(purrlay || lay.reports > least, `${lay.reports} worlds were compared, and a match here has more than ${least}`);
        check(lay.unknown === undefined, `the relay heard a message of kind ${lay.unknown}`);
        console.log(`ok: ${name}`);
        return true;
    } catch (error) {
        console.log(`FAILED: ${name}: ${error.message}\n    ${log.join('\n    ')}`);
        return false;
    } finally {
        for (const p of players) p.child.kill();
        if (!purrlay) lay.close();
    }
});

const over = /started over/, waits = /your change to the game's code waits: /;

// `sum`: what two bumps before and two after come to
for (const [what, build, sum] of [['a rule', bumps, 22], ['the data', wider, 202]]) {
    test(`${what} changed goes into the match of everyone who has it`, async (lay, player) => {
        const a = player('opener', mode, ['open', 'in', 'players:2', 'bump', 'bumps:2', 'wait:1500', `bumps:${sum}`, 'hold', 'held:20', 'players:1', 'leave']);
        const [, code] = await a.line(/^room (\w{6})/);
        const b = player('joiner', mode, ['join:' + code, 'in', 'players:2', 'bump', 'bumps:2', 'reloaded', 'bump', 'bump', `bumps:${sum}`, 'held:20', 'leave']);
        await Promise.all([a.line(/^did bumps:2/), b.line(/^did bumps:2/)]);
        a.save(build);
        await new Promise(r => setTimeout(r, 700)); // The other's editor is still building it
        check(!a.says(/purr: reloaded/), 'it went in before the other had it');
        b.save(build);
        await Promise.all([a.line(/purr: reloaded/), b.line(/purr: reloaded/)]);
        await Promise.all([a.done(), b.done()]);
        for (const p of [a, b]) check(!p.says(over) && !p.says(waits), 'the match started over, or its developer was told of a wait');
    });
}

// The other build has every field somewhere else, and the change names them
test("a developer's change of a value stays through a change of the data, and goes in after it", async (lay, player, until, go) => {
    const a = player('opener', mode, ['as:editor', 'open', 'in', 'players:2', 'editable', 'tally:held=1000', 'held:1000', 'reloaded',
        'held:1000', 'editable', 'tally:marks=9', 'level:7', 'shows:marks=9', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['as:editor', 'join:' + code, 'in', 'players:2', 'held:1000', 'reloaded', 'held:1000', 'shows:marks=9',
        'tally:level=7', 'level:7', until, 'leave']);
    await Promise.all([a, b].map(p => p.line(/^did held:1000/)));
    a.save(wider);
    b.save(wider);
    await Promise.all([a.line(/^did shows/), b.line(/^did level/)]);
    await go();
    await Promise.all([a.done(), b.done()]);
    for (const p of [a, b]) check(!p.says(over) && !p.says(/^changed 0|shows another/), 'the match started over, or a change was refused');
});

for (const tools of purrlay ? [] : [true, false]) test('alone in a room a change goes in at once, and coming back asks for the room as '
    + (tools ? 'it runs' : 'it was opened, where the relay is one from before'), async (lay, player, until, go) => {
    const a = player('opener', mode, ['open', 'in', 'ticks:60', 'reloaded', 'bump', 'bumps:10', 'wait:400', 'stay']);
    await a.line(/^room (\w{6})/);
    a.save(bumps);
    await a.line(/purr: reloaded/);
    a.child.kill();
    const b = player('second', mode, ['open', 'in', 'players:2', 'players:1', 'reloaded', 'bump', 'bumps:10', until, 'leave']);
    const [, room] = await b.line(/^room (\w{6})/);
    // It comes back once the room runs the change: until the one who opened it does, the room is of another build
    const runs = until + '-runs', there = runs.slice('until:'.length);
    rmSync(there, { force: true });
    const c = player('third', mode, ['join:' + room, 'in', 'players:2', 'reloaded', runs, 'leave', 'join:' + room, 'gone']);
    await c.line(/^did players:2/);
    b.save(bumps);
    c.save(bumps);
    await b.line(/^purr: reloaded/);
    writeFileSync(there, '');
    // Not refused as another build. This relay gives everyone the ticks from
    // the first, which the new code didn't run. PurrLay gives a world of after the change within five seconds
    const [, why] = await c.line(/^gone \d+, server \d: (.*)/);
    check(/^The players in this room changed the game's code a moment ago\. Join again in a few seconds/.test(why), why);
    await go();
    await Promise.all([b.done(), c.done()]);
}, { tools });

test('what a view shows goes in at once, asking nobody', async (lay, player) => {
    const a = player('opener', mode, ['open', 'in', 'players:2', 'reloaded', 'ticks:150', 'bump', 'bumps:1', 'players:1', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['join:' + code, 'in', 'players:2', 'bumps:1', 'leave']);
    await b.line(/^did players:2/);
    a.save(shown);
    await a.line(/purr: reloaded/);
    await Promise.all([a.done(), b.done()]);
});

test('a player without the change is named, holds it, and lets it in by leaving', async (lay, player, until, go) => {
    const a = player('opener', mode, ['open', 'in', 'players:2', 'players:1', 'reloaded', 'bump', 'bumps:10', 'leave']);
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['join:' + code, 'in', 'players:2', until, 'leave']);
    await b.line(/^did players:2/);
    a.save(wider); // Saved again before anyone had this one
    await new Promise(r => setTimeout(r, 500));
    a.save(bumps);
    await a.line(/your change to the game's code waits: everyone in this Consensus room has to have the same code, and player 2 didn't get it yet/);
    await b.line(/player 1 changed the game's code in this Consensus room, and this machine doesn't have that change/);
    await go();
    await Promise.all([a.done(), b.done()]);
    check(a.lines.filter(l => l.startsWith('purr: ') && waits.test(l)).length === 1, 'it said so more than once');
});

test('a change no match can take says why, and runs once the room is left', async (lay, player, until, go) => {
    const a = player('opener', mode, ['open', 'in', 'ticks:150', until, 'leave', 'start', 'wait:300', 'ticks:30']);
    await a.line(/^did ticks/);
    a.save(fewer);
    await a.line(/can't go into the match of this Consensus room: maxPlayers changed/);
    await go();
    await a.line(/^did leave/);
    await a.line(/purr: reloaded/);
    await a.done();
});

// ---- Edits one machine's tool sends the others' ----

test('an edit saved on any machine goes into the match of everyone, whoever saved it', async (lay, player) => {
    const a = player('opener', mode, ['open', 'in', 'players:3', 'bump', 'bumps:3', 'wait:1500', 'bumps:33', 'wait:1000', 'players:1', 'leave'], first, 'one');
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['join:' + code, 'in', 'players:3', 'bump', 'bumps:3', 'reloaded', 'bump', 'bumps:33', 'leave'], first, 'two');
    const c = player('third', mode, ['join:' + code, 'in', 'players:3', 'bump', 'bumps:3', 'reloaded', 'bump', 'bump', 'bumps:33', 'leave'], first, 'three');
    await Promise.all([a, b, c].map(p => p.line(/^did bumps:3/)));
    b.edit(bumps);
    await Promise.all([a, b, c].map(p => p.line(/^tool: runs\t/)));
    check([a, c].every(p => p.says(/^tool: ask/)) && !b.says(/^tool: ask/), 'the others were not asked, or its own developer was');
    await Promise.all([a, b, c].map(p => p.done()));
    for (const p of [a, b, c]) check(!p.says(over) && !p.says(/^tool: warn/), 'the match started over, or a developer was warned');
});

test('two edits at once: one goes in everywhere, and the other can follow it', async (lay, player, until, go) => {
    const steps = ['in', 'players:2', until, 'leave'];
    const a = player('opener', mode, ['open', ...steps], first, 'one');
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['join:' + code, ...steps], first, 'two');
    await Promise.all([a, b].map(p => p.line(/^did players:2/)));
    await new Promise(r => setTimeout(r, 500));
    a.edit(bumps);
    b.edit(wider);
    const [ran, same] = await Promise.all([a, b].map(p => p.line(/^tool: runs\t(\w{64})/)));
    check(ran[1] === same[1], 'the two run other builds');
    const [loser, build] = ran[1] === identity(bumps) ? [b, wider] : [a, bumps];
    loser.edit(build);
    await Promise.all([a, b].map(p => p.line(new RegExp('^tool: runs\\t' + identity(build)))));
    await go();
    await Promise.all([a.done(), b.done()]);
});

test("an edit no match can take is dropped by everyone, with why, and one that can't be sent waits for the others", async (lay, player, until, go) => {
    const steps = ['in', 'players:2', until, 'leave'];
    const a = player('opener', mode, ['open', ...steps], first, 'one');
    const [, code] = await a.line(/^room (\w{6})/);
    const b = player('joiner', mode, ['join:' + code, ...steps], first, 'two');
    await Promise.all([a, b].map(p => p.line(/^did players:2/)));
    copyFileSync(fewer, join(edits, identity(fewer)));
    a.edit(fewer);
    await a.line(/^tool: warn\t.*maxPlayers changed/);
    await b.line(/^tool: drop\t/);
    a.edit(bumps, false);
    await a.line(/^tool: warn\tyour change waits .* Player 2 didn't get it yet/);
    await b.line(/^tool: warn\tPlayer 1 changed more of the game than code inside methods/);
    check(!a.says(/purr: reloaded/), 'it went in before the other had it');
    b.edit(bumps, false);
    await Promise.all([a, b].map(p => p.line(/^tool: runs\t/)));
    await go();
    await Promise.all([a.done(), b.done()]);
});

if (purrlay) test('whoever has the code a room runs now joins it, and whoever has what it was opened with is told', async (lay, player) => {
    const a = player('opener', mode, ['open', 'in', 'ticks:60', 'wait:1500', 'bump', 'bumps:10', 'players:2', 'bumps:20', 'wait:500', 'leave'], first, 'one');
    const [, code] = await a.line(/^room (\w{6})/);
    await a.line(/^did ticks/);
    a.save(bumps); // Alone: its project's build is the match's at once
    await a.line(/^did bumps:10/);
    const old = player('old', mode, ['join:' + code, 'gone']);
    const [, why] = await old.line(/^gone \d+, server \d: (.*)/);
    check(/runs another build of the game/.test(why), why);
    const b = player('late', mode, ['join:' + code, 'in', 'bumps:10', 'bump', 'bumps:20', 'leave'], bumps, 'two');
    await Promise.all([a.done(), b.done()]);
});

const results = await Promise.all(cases.map((run, i) => run(i)));
console.log(results.every(Boolean) ? 'ok: Consensus rooms whose game changes' : 'FAILED');
await purrlay?.close();
process.exit(results.every(Boolean) ? 0 : 1);
