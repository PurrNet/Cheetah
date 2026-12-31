// purr_unreal_rooms: Consensus rooms through Unreal's bridge (bridge.c), two machines a process each, beside a PurrLay of
// this machine's own: the build registered as Unreal's editor does it, the region asked for, and the match going on
// when who opened it leaves. Then the simulated C++ of compiler/unreal/tests/levels and streams: a room opened from a match
// that went on to another level begins there for everyone, its opening in the room's first tick or after it. Last, a match
// one of them hosts at a port: the other runs on when its host is gone.
//
//   node rooms.mjs <purr_unreal_bridge> <purr_unreal> <purr> <work folder>
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { copyFileSync, rmSync } from 'node:fs';
import { join } from 'node:path';

import { createConsensus } from '../../../platform/tests/consensus_local.mjs';
import { freePort, start, until } from '../../../tools/test_program.mjs';

const [bridge, library, purr, all] = process.argv.slice(2);
rmSync(all, { recursive: true, force: true });
const work = join(all, 'game'), source = join(all, 'levels'), levels = join(all, 'levels-built');
function run(...words) {
    const ran = spawnSync(purr, words, { encoding: 'utf8', timeout: 200000 });
    assert.equal(ran.status, 0, ran.stdout + ran.stderr);
}
run('unity', join(import.meta.dirname, 'game'), '-o', work);
const simulated = join(import.meta.dirname, '../../../compiler/unreal/tests');
run('unreal', join(simulated, 'levels'), join(simulated, 'streams'), '-o', source, '--title', 'levels');
copyFileSync(join(import.meta.dirname, 'levels.purr'), join(source, 'level.purr'));
run('unity', source, '-o', levels);

const key = 'pk_pub_' + 'a1'.repeat(32);
const lay = await createConsensus({ projects: [key], registered: [], regions: ['local', 'france'], slow: ['local'], hosts: { local: 'elsewhere.invalid' } });

function machine(who, folder, ...args) {
    const program = start(bridge, [library, folder, ...args], { what: who, seconds: 600, input: true, env: { PURR_RELAY: lay.url } });
    let at = 0;
    running.push(program);
    return {
        // The next line that matches, each heard once
        line: pattern => until(`${who} says ${pattern}`, () => {
            const m = pattern.exec(program.out.slice(at));
            if (m) at += m.index + m[0].length;
            return m;
        }, { every: 10, sees: () => program.out, wrong: () => program.over && `it ended:\n${program.out}` }),
        go: () => program.child.stdin.write('\n'),
        done: async () => {
            const { out, why } = await program.ended;
            assert(!why, `${why}:\n${out}`);
        },
        // At once: stop() asks Windows for its processes first, which took a busy machine longer than the guest listens for
        kill: () => program.child.kill('SIGKILL'),
        stop: () => program.stop(),
    };
}

const running = [];
try {
    const first = machine('the machine that opens', work, 'room', key, 'france');
    const [, build, players] = await first.line(/^build (\w{64}) (\d+)\r?$/m);
    assert(Number(players) >= 2, `${players} players`);
    first.go(); // It says the sign-in is missing, then asks again
    const again = await first.line(/^build (\w{64}) \d+\r?$/m);
    assert.equal(again[1], build);
    lay.registered.push(build);
    first.go();
    const [, code] = await first.line(/^room (\S+)\r?$/m);
    const second = machine('the machine that joins', work, 'enter', code, key);
    await Promise.all([first.line(/^both\r?$/m), second.line(/^both\r?$/m)]);
    first.go();
    await first.done();
    second.go();
    await second.done();
    const opened = lay.asked.filter(x => x.path === '/consensus/allocate');
    assert(opened.length >= 2 && opened.every(x => x.headers.region === 'france' && x.headers.build === build), JSON.stringify(opened));

    // Two that open the room of one code, as a game's start flags have them do, in any order: the first makes it
    const meeting = ['one that opens the room of a code', 'another that opens it'].map(who => machine(who, work, 'meet', 'K7QF2M', key));
    await Promise.all(meeting.map(one => one.line(/^both\r?$/m)));
    for (const one of meeting) one.go();
    for (const one of meeting) await one.done();

    for (const when of ['start', 'late']) {
        lay.strays = when === 'late' ? 0 : Infinity;
        lay.registered.length = 0;
        const opener = machine(`the machine that opens a room from another level, its opening ${when === 'late' ? 'late' : 'in time'}`, levels, 'level', key, when);
        const [, itself] = await opener.line(/^build (\w{64}) \d+\r?$/m);
        lay.registered.push(itself);
        opener.go();
        const [, room] = await opener.line(/^room (\S+)\r?$/m);
        const follower = machine('the machine that enters it', levels, when === 'late' ? 'follow-late' : 'follow', room, key);
        await follower.line(/^room \S+\r?$/m);
        opener.go();
        follower.go();
        await opener.done();
        await follower.done();
    }

    const port = String(await freePort());
    const host = machine('the machine that hosts', work, 'host', port, key);
    await host.line(/^asked\r?$/m);
    const guest = machine('the machine whose host goes', work, 'guest', port, key);
    await Promise.all([host.line(/^both\r?$/m), guest.line(/^both\r?$/m)]);
    host.kill();
    await guest.done();
} finally {
    for (const one of running) process.stdout.write(`${one.what}:\n${one.out}`);
    await Promise.all(running.map(one => one.stop()));
    lay.close();
}
