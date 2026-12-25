// A run nobody watches: PURR_HIDDEN in the environment (purr/page.h), as an
// agent's shell or a build server has it. A program must end by itself then.
// The standard host's runs always do: one that nothing ends is refused before
// it starts, the same with the variable and without, and a bounded run goes
// the same either way. A dedicated server runs until it's stopped, so a hidden
// one is refused unless --frames bounds it. A program that stops shows no
// dialog: it ends at once, with what it said on stderr.
//
//   node hidden.mjs <purr_platform_players> <purr_platform_hidden_server> <scratch folder>
//
// players.purr writes what it sees every frame into seen.txt in its data
// folder; X stops it, as a game that breaks would. Whoever runs this may have
// the variable set (a build shell may), so every run here says which it's
// for: a value, or taken out of the environment.

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [gameArg, serverArg, scratchArg] = process.argv.slice(2);
const game = resolve(gameArg), server = resolve(serverArg), scratch = resolve(scratchArg);
rmSync(scratch, { recursive: true, force: true });
mkdirSync(scratch, { recursive: true });

let failures = 0;
function check(ok, what) {
    console.log(`${ok ? 'ok' : 'FAIL'}: ${what}`);
    if (!ok) failures++;
}

// Runs `program` with PURR_HIDDEN as `hidden` says: a value, or undefined for
// an environment without it.
function run(program, args, hidden) {
    const env = { ...process.env };
    delete env.PURR_HIDDEN;
    if (hidden !== undefined) env.PURR_HIDDEN = hidden;
    const ran = spawnSync(program, args, { cwd: scratch, env, encoding: 'utf8', timeout: 60000 });
    return { status: ran.status, signal: ran.signal, out: ran.stdout || '', err: ran.stderr || '', error: ran.error };
}
const how = ran => `exit ${ran.status}${ran.signal ? ` (${ran.signal})` : ''}, "${(ran.err + ran.out).trim()}" ${ran.error ? ran.error.message : ''}`;
const named = hidden => (hidden === undefined ? 'unset' : `"${hidden}"`);
const script = (name, lines) => {
    writeFileSync(join(scratch, name), lines.join('\n') + '\n');
    return name;
};

// ---------------------------------------------------------------------------
// The standard host. A run that nothing ends says what would end it, with exit
// code 2, and starts nothing: with the variable, and the same without it.
const endless = [
    ['a game with nothing to end its run', []],
    ['one that hosts a match', ['--host']],
    ['one given only a size', ['--size', '320', '200']],
    ['one whose script has no quit line', ['--script', script('noquit.txt', ['3 key d'])]],
];
for (const [what, args] of endless) {
    const set = run(game, [...args, '--data-dir', 'endless'], '1'), unset = run(game, [...args, '--data-dir', 'endless'], undefined);
    const ok = set.status === 2 && !set.out && ['nothing ends this run', '--frames <n>', '`quit` line'].every(text => set.err.includes(text));
    check(ok, `${what} is refused${ok ? '' : `: ${how(set)}`}`);
    check(unset.status === 2 && unset.err === set.err && !unset.out, `and the same without the variable${unset.status === 2 && unset.err === set.err ? '' : `: ${how(unset)}`}`);
}
check(!existsSync(join(scratch, 'endless')), 'before the game starts: it made no data folder');

// What a run refuses for another reason, it refuses the same way with the variable and without
for (const args of [['--frames', 'many'], ['--frames', '5', '--players', '0'], ['--frames', '5', '--latency', 'fast']]) {
    const set = run(game, args, '1'), unset = run(game, args, undefined);
    check(set.status === 2 && unset.status === 2 && set.err === unset.err && set.err.startsWith('purr: ') && !set.err.includes('PURR_HIDDEN'),
          `\`${args.join(' ')}\` is refused as ever, with the variable and without${set.status === 2 && set.err === unset.err ? '' : `: ${how(set)}; ${how(unset)}`}`);
}

// A bounded run goes as it does without the variable: what the game saw, frame for frame
const seen = folder => (existsSync(join(scratch, folder, 'seen.txt')) ? readFileSync(join(scratch, folder, 'seen.txt'), 'utf8') : '');
const play = script('play.txt', ['5 key d down', '25 key d up', '40 quit']);
const watched = run(game, ['--script', play, '--data-dir', 'watched'], undefined);
check(watched.status === 0 && seen('watched').includes('frame 39 block 0 steps '), `a bounded run ends by itself without the variable${watched.status === 0 ? '' : `: ${how(watched)}`}`);
for (const hidden of ['1', 'yes', '0', '']) {
    const ran = run(game, ['--script', play, '--data-dir', `set-${hidden || 'empty'}`], hidden);
    check(ran.status === 0 && seen(`set-${hidden || 'empty'}`) === seen('watched') && seen('watched').length > 0,
          `and the same with PURR_HIDDEN ${named(hidden)}${ran.status === 0 ? '' : `: ${how(ran)}`}`);
}

if (process.platform === 'win32') {
    // The engine's stops end in abort(), which a debug build's runtime shows a dialog for, and waits
    for (const hidden of ['1', 'yes']) {
        const stopped = run(game, ['--script', script('stop.txt', ['5 key x', '2000 quit']), '--data-dir', `stopped-${hidden}`], hidden);
        check(stopped.status === 3 && stopped.err.includes('stopped, as the test asked'),
              `a run with PURR_HIDDEN ${named(hidden)} that stops ends at once, with abort()'s exit code 3: ${how(stopped)}`);
    }
}

// ---------------------------------------------------------------------------
// A dedicated server runs until it's stopped: hidden, it wants --frames
for (const hidden of ['1', 'yes']) {
    const ran = run(server, ['--anonymous', '--udp-only', '--port', '7791'], hidden);
    const ok = ran.status === 2 && !ran.out && ran.err.includes('with PURR_HIDDEN set') && ran.err.includes('--frames <n>');
    check(ok, `a server with PURR_HIDDEN ${named(hidden)} and nothing to end it is refused${ok ? '' : `: ${how(ran)}`}`);
}
for (const hidden of ['1', '0', undefined]) {
    const ran = run(server, ['--anonymous', '--udp-only', '--port', '7791', '--frames', '2'], hidden);
    check(ran.status === 0 && !ran.err.includes('PURR_HIDDEN'), `a server bounded by --frames runs and ends with PURR_HIDDEN ${named(hidden)}${ran.status === 0 ? '' : `: ${how(ran)}`}`);
}

process.exit(failures ? 1 : 0);
