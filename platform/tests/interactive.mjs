// The standard host's --interactive runs (purr/run.h): the run waits on stdin
// between frames, queues what it's told for the frames to come, goes on by
// `step`, and writes a script that replays the whole of it. Over players.purr,
// whose every frame writes what its machine sees into seen.txt in its data
// folder: so what a command did is read off the file once the run says it's
// ready again, and a replay is the same file.
//
//   node interactive.mjs <purr_platform_players> <scratch folder>

import assert from 'node:assert/strict';
import { spawn, spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [programArg, scratchArg] = process.argv.slice(2);
const program = resolve(programArg); // It runs in the scratch folder
const scratch = resolve(scratchArg);
rmSync(scratch, { recursive: true, force: true });
mkdirSync(scratch, { recursive: true });
const children = [];
const env = { ...process.env, PURR_HIDDEN: '1' };

// A run that waits: `command` sends a line and gives the run's answer to it,
// which has to be of the kind expected (ok, error, or ready after a step)
async function session(name, extra = []) {
    const replay = join(scratch, `${name}.txt`);
    const child = spawn(program, ['--interactive', replay, '--data-dir', name, '--size', '320', '200', ...extra],
                        { cwd: scratch, env, stdio: ['pipe', 'pipe', 'pipe'] });
    children.push(child);
    let output = '', errors = '', pending;
    const lines = [], gets = [];
    const exited = new Promise((accept, reject) => {
        child.on('error', reject);
        child.on('exit', (code, signal) => {
            if (pending) pending.reject(new Error(`unexpected exit ${code}/${signal}: ${errors}`));
            accept(code);
        });
    });
    child.stderr.on('data', data => { errors += data; });
    child.stdout.on('data', data => {
        output += data;
        for (;;) {
            const end = output.indexOf('\n');
            if (end < 0) break;
            const line = output.slice(0, end).trimEnd();
            output = output.slice(end + 1);
            if (line.startsWith('purr: get ')) gets.push(JSON.parse(line.slice('purr: get '.length)));
            if (!line.startsWith('purr: interactive ')) continue;
            if (pending) { const take = pending; pending = null; take.accept(line); }
            else lines.push(line);
        }
    });
    const next = () => lines.length ? Promise.resolve(lines.shift()) : new Promise((accept, reject) => { pending = { accept, reject }; });
    const command = async (text, expected = 'ok') => {
        child.stdin.write(text + '\n');
        const line = await next();
        assert.ok(line.startsWith(`purr: interactive ${expected} `), `${text.slice(0, 80)}: ${line}; ${errors}`);
        return line;
    };
    assert.equal(await next(), 'purr: interactive ready 1');
    // What `get` answered: its lines come before its `ok`
    const get = async (name, player) => {
        gets.length = 0;
        await command(`${player ? `player ${player} ` : ''}get ${name}`);
        return gets.slice();
    };
    return { child, replay, command, get, gets, exited, errors: () => errors };
}

// The same run from the script an interactive run wrote
function replay(file, folder, extra = []) {
    const ran = spawnSync(program, ['--script', file, '--data-dir', folder, '--size', '320', '200', ...extra],
                          { cwd: scratch, env, encoding: 'utf8', timeout: 30000 });
    assert.equal(ran.status, 0, ran.stderr);
}

// What a player's game wrote (player 0: a run of one's), and of it a block's
// steps at a frame and the last frame written
const text = (folder, player = 0) => readFileSync(join(scratch, folder, ...(player ? [`player-${player}`] : []), 'seen.txt'), 'utf8');
const steps = (folder, frame, seat, player = 0) => {
    const found = new RegExp(`^frame ${frame} block ${seat} steps (\\d+)$`, 'm').exec(text(folder, player));
    return found ? Number(found[1]) : -1;
};
const last = (folder, player = 0) => Math.max(0, ...[...text(folder, player).matchAll(/^frame (\d+) /gm)].map(found => Number(found[1])));

const timer = setTimeout(() => { console.error('interactive test timed out'); process.exit(1); }, 90000);
try {
    // One player. The run is ready once its first frame has run: `ready <n>` says how many have.
    const s = await session('solo');
    assert.equal(last('solo'), 1);
    // Queued out of order: D goes down at frame 12 and up at frame 18
    assert.equal(await s.command('18 key d up'), 'purr: interactive ok 1');
    await s.command('12 key d down');
    assert.equal(await s.command('step 10', 'ready'), 'purr: interactive ready 11');
    assert.equal(last('solo'), 11);
    assert.equal(steps('solo', 11, 0), 0);
    // status and a refused command don't advance the run
    const before = text('solo');
    assert.equal(await s.command('status'), 'purr: interactive ok 11');
    assert.match(await s.command('11 key d', 'error'), /use one from 12 to 1000000000/);
    assert.match(await s.command('12 key blorp', 'error'), /blorp/);
    assert.match(await s.command('key d', 'error'), /use `<frame> <event>` to queue input/);
    assert.match(await s.command('step 0', 'error'), /step takes 1 to 1000000 frames/);
    await s.command('step 1 trailing', 'error');
    await s.command('step', 'error');
    await s.command('1000000001 key d', 'error'); // Past the last frame a run has
    await s.command('4294967295 key d', 'error');
    assert.match(await s.command('status now', 'error'), /status takes no arguments/);
    assert.match(await s.command('clear now', 'error'), /clear takes no arguments/);
    assert.match(await s.command('quit now', 'error'), /quit takes no arguments/);
    assert.match(await s.command('20 quit', 'error'), /`quit` to end/);
    assert.match(await s.command('20 player 2 key d', 'error'), /there's no player 2 in a run of one/);
    assert.match(await s.command('20 leave', 'error'), /--players 2 or more/);
    assert.match(await s.command('x'.repeat(5000), 'error'), /command is too long/);
    await s.command('');
    await s.command('# a comment');
    assert.equal(await s.command('status'), 'purr: interactive ok 11');
    assert.equal(text('solo'), before);
    // The key held from frame 12 moves the block, and released at 18 stops it
    assert.equal(await s.command('step 6', 'ready'), 'purr: interactive ready 17');
    const held = steps('solo', 16, 0);
    assert.ok(held > 0 && held < 10, `steps ${held} at frame 16`);
    assert.equal(await s.command('step 13', 'ready'), 'purr: interactive ready 30');
    const released = steps('solo', 29, 0);
    assert.ok(released > held && released < 12 && steps('solo', 24, 0) === released, `steps ${released} at frame 29`);
    // The state by name: the class, a field of it, and what isn't one. It moves nothing, and no replay has it.
    const [block] = await s.get('Block');
    assert.deepEqual(block, { frame: 30, tick: block.tick, type: 'Block', entity: block.entity, value: { seat: 0, steps: released } });
    assert.deepEqual((await s.get('Block.steps')).map(line => line.value), [{ steps: released }]);
    assert.deepEqual((await s.get('Frames')).map(line => [line.local, line.value]), [[true, { count: 30 }]]);
    assert.match(await s.command('get block', 'error'), /there's no class 'block' in the simulation; did you mean 'Block'\?/);
    assert.match(await s.command('get Block.step', 'error'), /Block has no field 'step'; its fields are seat, steps/);
    assert.match(await s.command('get', 'error'), /`get` needs a class.*Here now: .*Block \(1\)/);
    assert.match(await s.command('get Block steps', 'error'), /unexpected 'steps'/);
    assert.equal(await s.command('status'), 'purr: interactive ok 30');
    // A checkpoint with no frame is this frame's
    await s.command('checkpoint save spot');
    // What `clear` took out of the queue never happens
    await s.command('35 key d down');
    await s.command('clear');
    assert.equal(await s.command('step 15', 'ready'), 'purr: interactive ready 45');
    assert.equal(steps('solo', 44, 0), released);
    s.child.stdin.end('quit\n');
    assert.equal(await s.exited, 0);
    assert.equal(last('solo'), 45);
    // The replay script: what happened, in the order of its frames, and nothing that didn't
    const transcript = readFileSync(s.replay, 'utf8');
    const lines = transcript.trimEnd().split('\n');
    assert.equal(lines[0], '# Interactive play; replay with the same seed and players.');
    assert.deepEqual(lines.slice(1), ['12 key d down', '18 key d up', '30 checkpoint save spot', '45 quit'], transcript);
    replay(s.replay, 'solo-replay');
    assert.equal(text('solo-replay'), text('solo'));
    console.log('ok: one player: an ordered queue, held and released input, status, clear, errors, a checkpoint, quit and an exact replay');

    // Two players: a line with `player <n>` is that player's, and every player steps together
    const m = await session('multi', ['--players', '2']);
    await m.command('2 player 2 key d down');
    await m.command('20 player 2 key d up');
    assert.match(await m.command('5 player 3 key d', 'error'), /there's no player 3 in this run of 2 players/);
    assert.match(await m.command('5 leave', 'error'), /`player <n>` before the event/);
    assert.equal(await m.command('step 40', 'ready'), 'purr: interactive ready 41');
    for (const player of [1, 2]) {
        assert.equal(last('multi', player), 41);
        assert.equal(steps('multi', 40, 0, player), 0);
        assert.ok(steps('multi', 40, 1, player) > 10 && steps('multi', 40, 1, player) === steps('multi', 40, 1, 1));
    }
    // Each player's machine answers for itself, the second's a guest's, which guesses ahead
    const seen = await m.get('Block'), theirs = await m.get('Block', 2);
    assert.deepEqual(seen.map(line => line.player), [1, 1]);
    assert.deepEqual(theirs.map(line => line.player), [2, 2]);
    assert.deepEqual(theirs.map(line => line.value), seen.map(line => line.value));
    assert.ok(theirs[0].tick >= seen[0].tick, `ticks ${theirs[0].tick} and ${seen[0].tick}`);
    assert.match(await m.command('player 2 get Blok', 'error'), /there's no class 'Blok' in the simulation. Here now: .*Block \(2\)/);
    // One asked for a frame to come is answered there, and is in the replay
    m.gets.length = 0;
    await m.command('42 get Block.steps');
    await m.command('42 player 2 leave');
    assert.equal(await m.command('step 2', 'ready'), 'purr: interactive ready 43');
    m.child.stdin.end(); // The end of stdin ends every player's, with no frame more
    assert.equal(await m.exited, 0);
    assert.deepEqual(readFileSync(m.replay, 'utf8').trimEnd().split('\n').slice(1),
                     ['2 player 2 key d down', '20 player 2 key d up', '42 get Block.steps', '42 player 2 leave', '43 quit']);
    assert.deepEqual(m.gets.map(line => [line.frame, line.player]), [[42, 1], [42, 1]]);
    assert.equal(last('multi', 1), 43);
    replay(m.replay, 'multi-replay', ['--players', '2']);
    for (const player of [1, 2]) assert.equal(text('multi-replay', player), text('multi', player));
    console.log("ok: two players: one player's input, a refused line, leave, the end of stdin and an exact replay");

    // A script's `get`, and one that asks for what isn't there, which ends its run
    const asks = join(scratch, 'asks.txt');
    writeFileSync(asks, '2 key d down\n10 get Block.steps\n12 quit\n');
    const asked = spawnSync(program, ['--script', asks, '--data-dir', 'asks'], { cwd: scratch, env, encoding: 'utf8', timeout: 30000 });
    assert.equal(asked.status, 0, asked.stderr);
    const answer = JSON.parse(/^purr: get (.*)$/m.exec(asked.stdout)[1]);
    assert.ok(answer.frame === 10 && answer.value.steps > 5 && answer.value.steps <= 9, asked.stdout);
    writeFileSync(asks, '3 get Blocks\n12 quit\n');
    const wrong = spawnSync(program, ['--script', asks, '--data-dir', 'asks'], { cwd: scratch, env, encoding: 'utf8', timeout: 30000 });
    assert.ok(wrong.status === 2 && wrong.stderr.includes("purr: frame 3: get: there's no class 'Blocks' in the simulation"), wrong.stderr);
    console.log("ok: a script's get, and one of a class that isn't there, which ends the run with 2");

    // --frames bounds an interactive run: a step past it ends there
    const capped = await session('capped', ['--frames', '3']);
    capped.child.stdin.end('step 100\n');
    assert.equal(await capped.exited, 0);
    assert.equal(last('capped'), 3);
    assert.ok(readFileSync(capped.replay, 'utf8').endsWith('\n3 quit\n'));
    console.log('ok: a frame cap ends a step asked past it, and the replay ends there');

    // A run is a script's or interactive, and a replay file that can't be written is said
    const both = spawnSync(program, ['--interactive', 'both.txt', '--script', s.replay, '--data-dir', 'both'], { cwd: scratch, env, encoding: 'utf8', timeout: 30000 });
    assert.ok(both.status === 2 && both.stderr.includes('use --interactive or --script, not both'), both.stderr);
    const nowhere = spawnSync(program, ['--interactive', join('no', 'such', 'folder.txt'), '--data-dir', 'nowhere'], { cwd: scratch, env, encoding: 'utf8', timeout: 30000 });
    assert.ok(nowhere.status === 2 && nowhere.stderr.includes("--interactive: can't write replay"), nowhere.stderr);
    const unnamed = spawnSync(program, ['--interactive'], { cwd: scratch, env, encoding: 'utf8', timeout: 30000 });
    assert.ok(unnamed.status === 2 && unnamed.stderr.includes('a replay file, like --interactive play.txt'), unnamed.stderr);
    assert.ok(!existsSync(join(scratch, 'both')) && !existsSync(join(scratch, 'nowhere')));
    console.log('ok: --interactive with --script, with a file it cannot write and with no file are refused before anything runs');
} finally {
    clearTimeout(timer);
    for (const child of children) if (child.exitCode === null) child.kill();
}
