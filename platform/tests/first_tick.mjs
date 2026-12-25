// The standard host over first_tick.purr: the game starts in a menu, where a
// script taps a key and moves the mouse, holds another key, and then starts
// the match. A view logs what the match's ticks read, a line a frame, so the
// lines say whether its first tick got what was pressed before it.
//
//   node first_tick.mjs <purr_platform_first_tick> <scratch folder>

import { spawnSync } from 'node:child_process';
import { mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

const [programArg, scratchArg] = process.argv.slice(2);
const program = resolve(programArg); // It runs in the scratch folder
const scratch = resolve(scratchArg);
rmSync(scratch, { recursive: true, force: true });
mkdirSync(scratch, { recursive: true });

let failures = 0;
function check(ok, what) {
    console.log(`${ok ? 'ok' : 'FAIL'}: ${what}`);
    if (!ok) failures++;
}

const play = join(scratch, 'play.txt');
writeFileSync(play, [
    '# In the menu, in no match: Space is tapped, and the mouse moves',
    '10 key space',
    '12 mouse 200 100',
    '',
    '# H goes down and stays down, and Enter starts the match',
    '40 key h down',
    '60 key enter',
    '',
    '# In the match, a key is the match\'s',
    '130 key space',
    '170 quit',
].join('\n') + '\n');

const ran = spawnSync(program, ['--script', play, '--size', '320', '200'], { cwd: scratch, encoding: 'utf8', timeout: 100000 });
check(ran.status === 0, `the run ends with exit code 0${ran.status === 0 ? '' : `: ${ran.status} ${ran.error || ''}\n${ran.stderr}`}`);
if (ran.status !== 0) process.exit(1);

// What the match had read by a frame: the last line logged at or before it
const lines = [...`${ran.stdout}\n${ran.stderr}`.matchAll(/\bframe (\d+) ticks (\d+) jumps (\d+) holds (\d+) moved (\d+)/g)]
    .map(found => ({ frame: Number(found[1]), ticks: Number(found[2]), jumps: Number(found[3]), holds: Number(found[4]), moved: Number(found[5]) }));
const at = frame => lines.filter(line => line.frame <= frame).at(-1) || { frame: 0, ticks: 0, jumps: 0, holds: 0, moved: 0 };
const menu = at(30), started = at(120), played = at(160);

check(menu.ticks === 0, 'the game starts in its menu: no match ticks');
check(started.ticks > 0, 'Enter starts the match');
check(started.jumps === 0, "its first tick doesn't read a key that was tapped in the menu");
check(started.ticks > 0 && started.holds === started.ticks, 'and reads the key held as it starts, from the first tick on');
check(started.moved === 0, 'nor how far the mouse moved in the menu');
check(played.jumps > 0 && played.holds === played.ticks, "a key tapped in the match is the match's");

// Four frames to a tick (--frame-rate 240). A tap is down for one frame: in
// a frame with no tick, it goes down and up between two ticks, and the next
// tick reads it, once. In a tick's frame, that tick reads it down, and the
// next reads that it was still down after: twice. The four taps are a frame
// further into a tick's four each, so one is in a tick's frame and three not.
const taps = [400, 409, 418, 427];
const fast = join(scratch, 'fast.txt');
writeFileSync(fast, ['60 key enter', ...taps.map(frame => `${frame} key space`), '500 quit'].join('\n') + '\n');
const quick = spawnSync(program, ['--script', fast, '--size', '320', '200', '--frame-rate', '240'], { cwd: scratch, encoding: 'utf8', timeout: 100000 });
check(quick.status === 0, `a run of four frames to a tick ends with exit code 0${quick.status === 0 ? '' : `: ${quick.status} ${quick.error || ''}\n${quick.stderr}`}`);
const fastLines = [...`${quick.stdout}\n${quick.stderr}`.matchAll(/\bframe (\d+) ticks (\d+) jumps (\d+) /g)]
    .map(found => ({ frame: Number(found[1]), ticks: Number(found[2]), jumps: Number(found[3]) }));
const then = frame => fastLines.filter(line => line.frame <= frame).at(-1) || { frame: 0, ticks: 0, jumps: 0 };
const ticked = frame => then(frame).ticks !== then(frame - 1).ticks;
check(then(360).ticks > 0 && then(480).ticks - then(440).ticks === 10, `its ticks come every fourth frame: ${then(480).ticks - then(440).ticks} in 40 frames`);
check(then(399).jumps === 0 && taps.filter(ticked).length === 1, `one of the four taps is in a tick's frame: ${taps.filter(ticked).join(', ')}`);
for (const tap of taps) {
    const read = then(tap + 8).jumps - then(tap - 1).jumps;
    if (ticked(tap)) check(read === 2, `a key down for a tick's frame is that tick's and the next's: ${read} ticks read frame ${tap}'s`);
    else check(read === 1, `a key that goes down and up between two ticks is the next tick's, once: ${read} ticks read frame ${tap}'s`);
}

process.exit(failures ? 1 : 0);
