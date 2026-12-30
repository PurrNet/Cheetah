// The program's log and what a crash leaves (purr_platform_log_begin,
// platform/src/log.c), with tests/log.c:
//
//   node log.mjs <purr_platform_log> <scratch folder>
//
// A run's stderr still reaches whoever ran it and is in Player.log too, under
// a line naming the version and the system; the run before is Player-prev.log;
// a crash and an abort each leave a folder in Crashes with what they said, the
// stack and a copy of the log, and on Windows a minidump. Every run has
// PURR_HIDDEN, so no crash shows the system's dialog.

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [programArg, scratchArg] = process.argv.slice(2);
const program = resolve(programArg), scratch = resolve(scratchArg);
rmSync(scratch, { recursive: true, force: true });
mkdirSync(scratch, { recursive: true });

let failures = 0;
function check(ok, what) {
    console.log(`${ok ? 'ok' : 'FAIL'}: ${what}`);
    if (!ok) failures++;
}

function run(how) {
    const ran = spawnSync(program, [scratch, how], {
        cwd: scratch, env: { ...process.env, PURR_HIDDEN: '1' }, encoding: 'utf8', timeout: 60000,
    });
    return { status: ran.status, signal: ran.signal, out: ran.stdout || '', err: ran.stderr || '' };
}
const read = path => existsSync(path) ? readFileSync(path, 'utf8') : '';
const log = join(scratch, 'Player.log'), previous = join(scratch, 'Player-prev.log'), crashes = join(scratch, 'Crashes');
const folders = () => existsSync(crashes) ? readdirSync(crashes).filter(name => name.startsWith('Crash_')).sort() : [];

// A run that ends
const first = run('end');
check(first.status === 0, `a run with a log ends as it would (exit ${first.status})`);
check(first.out.includes('Player.log'), `and names its log: ${first.out.trim()}`);
check(first.err.includes('said before the end: end'), 'its stderr still reaches whoever ran it');
const text = read(log);
check(/^Purr \S+, dev\.purrnet\.logtest, \S+ \S+, started \d{4}-\d\d-\d\d \d\d:\d\d:\d\d UTC\r?\n/.test(text),
    `the log begins with the version, the game and the system: ${text.split('\n')[0]}`);
check(text.includes('said before the end: end'), 'and has what it said');
for (const [all, where] of [[first.err, 'on stderr'], [text, 'in the log']]) {
    const [logged, said] = ['logged by a game', 'said before the end: end'].map(line => JSON.stringify(new RegExp(`${line}([\\r\\n]*)`).exec(all)?.[1]));
    check(logged && logged === said, `what a game logs ends as any line does ${where} (${logged}, ${said})`);
}
check(folders().length === 0, 'and no crash folder');

// The next keeps it as the previous run's
run('end');
check(read(previous) === text, 'the next run keeps the last one\'s log as Player-prev.log');

// Two threads at once, one of them with C's own `fprintf`, which MinGW writes a letter at a time
const beside = run('threads');
for (const [all, where] of [[beside.err, 'on stderr'], [read(log), 'in the log']]) {
    const whole = all.match(/^(printed|logged) beside: \d+$/gm)?.length;
    check(whole === 4000, `what one thread logs stays out of another's lines ${where} (${whole} of 4000 whole)`);
}

// A crash. AddressSanitizer catches one first and ends the program itself
let crashed = [];
if (first.out.includes('sanitized')) console.log('skipped: a crash, in a build with AddressSanitizer');
else {
    const crash = run('crash');
    check(crash.status !== 0, `a crash still ends the program as a crash (exit ${crash.status}${crash.signal ? `, ${crash.signal}` : ''})`);
    check(crash.err.includes('purr: crashed:'), 'it says it crashed where it was run');
    crashed = folders();
    check(crashed.length === 1, `and leaves a folder in Crashes: ${crashed.join(', ')}`);
    if (crashed.length === 1) {
        const folder = join(crashes, crashed[0]);
        check(/^Crash_\d{4}-\d\d-\d\d_\d{6}(_\d)?$/.test(crashed[0]), 'named by its UTC time');
        const report = read(join(folder, 'crash.txt'));
        check(report.startsWith('purr: crashed: '), `with what it was: ${report.split('\n')[0]}`);
        check(report.split('\n').length > 2, 'and the stack');
        const copy = read(join(folder, 'Player.log'));
        check(copy.includes('said before the end: crash') && copy.includes('purr: crashed:'),
            'and a copy of the log, with what was said before it and the crash');
        if (process.platform === 'win32') {
            const dump = join(folder, 'crash.dmp');
            check(existsSync(dump) && statSync(dump).size > 1000 && readFileSync(dump).subarray(0, 4).toString() === 'MDMP',
                'and a minidump');
        }
    }
    check(read(log).includes('crash details are in'), 'the log says where it is');
}

// An abort, as every stop of the engine's ends
const aborted = run('abort');
check(aborted.status !== 0, `an abort still ends the program (exit ${aborted.status}${aborted.signal ? `, ${aborted.signal}` : ''})`);
const after = folders().filter(name => !crashed.includes(name));
check(after.length === 1, `in a folder of its own, though it may be the same second: ${after.join(', ')}`);
const abortFolder = after.length ? join(crashes, after[0]) : '';
const abortReport = abortFolder ? read(join(abortFolder, 'crash.txt')) : '';
check(/purr: crashed: .*abort/i.test(abortReport), `and leaves what it was: ${abortReport.split('\n')[0]}`);
check(read(join(abortFolder, 'Player.log')).includes('said before the end: abort'), 'with the log');
check(abortReport.includes('\nsaid before it: said before the end: abort\n'), 'and what was said last before it');
check(/\nmemory: this program has \d/.test(abortReport), `and how much memory there was: ${abortReport.split('\n')[2]}`);

// Running out of memory: what couldn't be had, after how long, and how much memory there was, in its report too
const outOf = run('out');
check(outOf.status !== 0, `running out of memory ends the program (exit ${outOf.status}${outOf.signal ? `, ${outOf.signal}` : ''})`);
const outLine = outOf.err.split('\n').find(l => l.includes('out of memory')) ?? '';
check(/^purr: out of memory: a test's 12 bytes after waiting 2 s for more\. This program has \d/.test(outLine),
    `saying what, after how long, and how much memory there is: ${outLine}`);
const outFolders = folders().filter(name => !crashed.includes(name) && !after.includes(name));
const outReport = outFolders.length === 1 ? read(join(crashes, outFolders[0], 'crash.txt')) : '';
check(outReport.includes('\nsaid before it: purr: out of memory: a test') && outReport.includes('\nmemory: '),
    `its report says so: ${outReport.split('\n').slice(0, 3).join(' | ')}`);

console.log(failures ? `${failures} failed` : 'all passed');
process.exit(failures ? 1 : 0);
