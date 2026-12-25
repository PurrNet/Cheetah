// The standard host over quit.purr: the game calls Application.Quit at its
// 30th frame, so the run ends there with exit code 0, as its script's `quit`
// would, though the run had 600 frames to go and its script a later quit of
// its own. The game logs each frame it runs.
//
//   node quit.mjs <purr_platform_quit> <scratch folder>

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
writeFileSync(play, '100 quit\n');
const ran = spawnSync(program, ['--frames', '600', '--script', play], { cwd: scratch, encoding: 'utf8', timeout: 100000 });
check(ran.status === 0, `the run ends with exit code 0${ran.status === 0 ? '' : `: ${ran.status} ${ran.error || ''}\n${ran.stderr}`}`);
const frames = [...`${ran.stdout}\n${ran.stderr}`.matchAll(/\bframe (\d+)\b/g)].map(found => Number(found[1]));
check(frames.includes(20), 'the frames before the quit ran');
check(frames.includes(30), 'the frame it quit in ran whole');
check(frames.length > 0 && Math.max(...frames) === 30, `no frame after the quit ran${frames.length ? `: the last was ${Math.max(...frames)}` : ''}`);
process.exit(failures ? 1 : 0);
