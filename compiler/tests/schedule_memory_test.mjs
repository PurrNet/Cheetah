// A big game's schedule: with more components than a set of them holds in itself (MASK_NEAR in ast.h), each set made is
// kept until the build is done. A schedule that asked something of every pair of systems with new sets took gigabytes for a
// real game, and the system ended its build. It still says what would spare a wait, and takes next to nothing.
import assert from 'node:assert/strict';
import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';

const purrc = resolve(process.argv[2]);
const work = mkdtempSync(join(tmpdir(), 'purr-schedule-'));
const KINDS = 260, SYSTEMS = 12, MOST = 8; // MiB: it's under 1, and was 94
const range = n => [...Array(n).keys()];
const file = join(work, 'game.purr');
writeFileSync(file, `component Health { int hp; }
component Link { Entity other; }
[Sparse] component Burning { int left; }
${range(KINDS).map(i => `component Kind${i} { int value; }`).join('\n')}
scene Main { }

event(EarlySpawned) Make(with Main)
{
${range(KINDS).map(i => `    Spawn(Health { }, Link { }, Kind${i} { });`).join('\n')}
}
system Burn(Health health, without Burning) { if (health.hp == 3) this.Add(Burning { left = 2 }); }

${range(SYSTEMS).map(i => `system Hurt${i}(mut Health health, with Kind${i}) { health.hp += 1; }
system Read${i}(mut Kind${i + SYSTEMS} kind, Link link, World world) { kind.value += world.Get<Health>(link.other).hp; }`).join('\n')}
`);
try {
    const run = spawnSync(purrc, [file, '--schedule'], { encoding: 'utf8', windowsHide: true, maxBuffer: 1 << 28, env: { ...process.env, PURR_HIDDEN: '1', PURRC_TIMES: '1', PURRC_MEMORY: '1' } });
    assert.equal(run.status, 0, run.stdout + run.stderr);
    const arena = step => {
        const said = new RegExp(`^purrc memory: ${step} +arena +([0-9.]+) MiB`, 'm').exec(run.stderr);
        assert.ok(said, `purrc says what it holds after '${step}': ${run.stderr.slice(0, 2000)}`);
        return Number(said[1]);
    };
    const took = arena('scheduling') - arena('warnings');
    assert.ok(took < MOST, `scheduling ${2 * SYSTEMS} systems of a game with ${KINDS + 2} components took ${took.toFixed(1)} MiB, and has to take under ${MOST}`);
    assert.match(run.stdout, /through an 'Entity<Kind\d+>'/, 'a wait still says which reference would spare it');
} finally {
    rmSync(work, { recursive: true, force: true });
}
