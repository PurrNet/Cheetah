// What the Box2D package's Weigh costs a tick where no body has a Weight: builds weigh_cost's four programs in the
// release preset (packages/CMakeLists.txt: the package as it is and without Weigh, each with and without a weighed
// body's archetype), runs them turn about, and prints, for each scene, the ticks' p50 with Weigh and without it, the
// difference, and Weigh's own time as a profile measures it (the clock's cost taken off).
//
//   node packages/box2d/test/weigh_cost.mjs [--rounds <n>] [--no-build] [<bodies>...]
//
// With PURR_HIDDEN=1 and an empty PURR_EXTERNAL_DIRS, on a machine with nothing else building. Configure
// the preset first where build/release has none (`cmake --preset release`).

import { execFileSync } from 'node:child_process';
import { existsSync } from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../..');
const args = process.argv.slice(2);
let rounds = 7;
let build = true;
const bodies = [];
for (let i = 0; i < args.length; i++) {
    if (args[i] === '--rounds') rounds = Number(args[++i]);
    else if (args[i] === '--no-build') build = false;
    else bodies.push(args[i]);
}
if (!bodies.length) bodies.push('0', '1000');

const variants = ['', '_without', '_weighable', '_weighable_without'];
const targets = variants.map(v => `purr_box2d_perf_weigh${v}`);
if (build) execFileSync('cmake', ['--build', '--preset', 'release', '--target', ...targets], { cwd: root, stdio: 'inherit' });
const exe = t => {
    const file = path.join(root, 'build/release/bin', t + (process.platform === 'win32' ? '.exe' : ''));
    if (!existsSync(file)) throw new Error(`no ${file}: build it (cmake --preset release, then without --no-build)`);
    return file;
};

// Each round runs every program once, in turn, so a machine that gets busier slows them alike
const runs = Object.fromEntries(targets.map(t => [t, []]));
for (let r = 0; r < rounds; r++) {
    for (const t of targets) {
        const out = execFileSync(exe(t), bodies, { encoding: 'utf8' });
        runs[t].push(out.trim().split('\n').map(line => JSON.parse(line)));
    }
}

const median = xs => [...xs].sort((a, b) => a - b)[Math.floor((xs.length - 1) / 2)];
const us = ns => (ns / 1000).toFixed(2);
for (const [k, n] of bodies.entries()) {
    for (const archetype of ['', '_weighable']) {
        const withIt = runs[`purr_box2d_perf_weigh${archetype}`].map(r => r[k]);
        const without = runs[`purr_box2d_perf_weigh${archetype}_without`].map(r => r[k]);
        const a = median(withIt.map(s => s.tick.p50)), b = median(without.map(s => s.tick.p50));
        const weigh = median(withIt.map(s => s.weigh - s.clock));
        const systems = median(withIt.map(s => s.systems));
        console.log(`${n} bodies${archetype ? ', a weighed body\'s archetype with no row' : ', no Weight in the game'}: ` +
            `tick p50 ${us(a)} us with Weigh, ${us(b)} us without (${a - b >= 0 ? '+' : ''}${a - b} ns, ` +
            `${(100 * (a - b) / b).toFixed(2)}%); Weigh alone ${weigh.toFixed(1)} ns ` +
            `(${(100 * weigh / a).toFixed(3)}% of the tick), all ${withIt[0].system_count} systems ${us(systems)} us; ` +
            `p50s with ${withIt.map(s => s.tick.p50).join(' ')}, without ${without.map(s => s.tick.p50).join(' ')}`);
    }
}
