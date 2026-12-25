// A car on Physics3D.WheelCollider that stands, drives, steers and brakes (web/tests/wheels): played in headless Chrome or
// Edge, where main.ts checks it by value, and natively from the same lowering, where what it found is the same to the bit.
//
//   node web/tests/wheels.mjs --purr <an installed purr> [--browser <chrome or edge>]

import { spawnSync } from 'node:child_process';
import { mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { resolveBrowser } from './browser.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const option = name => (args.includes(name) ? args[args.indexOf(name) + 1] : undefined);
if (!option('--purr')) {
    console.error('usage: node web/tests/wheels.mjs --purr <path-to-purr> [--browser <chrome|edge>]');
    process.exit(2);
}
const purr = resolve(option('--purr'));
const browser = resolveBrowser(option('--browser') ?? '');
process.env.PURR_COMMAND = purr;
process.env.PURR_HIDDEN = '1';
function fail(what, said) {
    console.log(`FAILED: ${what}\n${said}`);
    process.exit(1);
}

const project = join(web, 'tests', 'wheels');
const out = join(web, 'tests', '.out', 'wheels');
const { build } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);
await build({ logLevel: 'warn', configFile: join(project, 'vite.config.ts'), root: project, build: { outDir: join(out, 'dist'), emptyOutDir: true } });
console.log('ok: vite build lowered the car, built the game and bundled the page');

const page = join(out, 'page.html');
writeFileSync(page, readFileSync(join(out, 'dist', 'index.html'), 'utf8'));
const shown = spawnSync(process.execPath, [
    join(web, '..', 'cmake', 'run_web_served_test.mjs'), browser, page, join(out, 'browser'),
    '--routes', join(web, 'tests', 'dist-routes.mjs'), '--seconds', '90',
], { encoding: 'utf8', env: { ...process.env, PURR_TEST_DIST: join(out, 'dist') } });
process.stdout.write(shown.stdout + shown.stderr);
const drove = /drove ([^\r\n]+)/.exec(shown.stdout)?.[1];
if (shown.status !== 0 || !shown.stdout.includes('passed') || !drove) fail('the car in a browser', 'see above');

// The same game on this machine, with a line of its own that says what the car found
const { Frontend } = await import(new URL('../packages/vite/dist/lower/index.js', import.meta.url).href);
const lowered = new Frontend(project).lower({ title: 'wheels' });
if (lowered.problems.length) fail('the lowering', JSON.stringify(lowered.problems));
const native = join(out, 'native');
mkdirSync(native, { recursive: true });
const fields = ['load', 'sprung', 'speed', 'rpm', 'forwardSlip', 'drove.x', 'drove.y', 'drove.z', 'steered.x', 'steered.z', 'stopped.x', 'stopped.z', 'sideways.x'];
writeFileSync(join(native, 'game.purr'), `${lowered.purr}
system Tell(CarState car)
{
    if (car.ticks == 401)
    {
        Debug.Log($"drove ${fields.map(field => `{car.${field}}`).join(' ')}");
    }
}
`);
const ran = spawnSync(purr, ['run', native, '--frames', '460'], { encoding: 'utf8', timeout: 180000 });
const there = /drove ([^\r\n]+)/.exec(ran.stdout + ran.stderr)?.[1];
if (ran.status !== 0 || !there) fail('the car natively', ran.stdout + ran.stderr);
const bits = said => said.trim().split(' ').map(n => Math.fround(Number(n)));
if (bits(drove).join() !== bits(there).join()) fail('the car goes the same way natively and in a browser', `browser: ${drove}\nnative:  ${there}`);
console.log(`ok: the car went the same way natively, to the bit: ${there}`);
console.log('passed');
