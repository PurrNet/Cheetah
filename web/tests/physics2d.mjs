// C09_physics_2d (Box2D) conformance E2E browser test for the Web (Three.js) frontend.
//
//   node web/tests/physics2d.mjs --purr <an installed purr> [--browser <chrome or edge>]

import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { resolveBrowser } from './browser.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const purr = args[args.indexOf('--purr') + 1];
const browser = resolveBrowser(args.includes('--browser') ? args[args.indexOf('--browser') + 1] : '');
process.env.PURR_COMMAND = resolve(purr);
process.env.PURR_HIDDEN = '1';
const { build } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);

const project = join(web, 'tests', 'physics2d');
const dist = join(web, 'tests', '.out', 'physics2d', 'dist');
await build({
    logLevel: 'warn',
    configFile: join(project, 'vite.config.ts'),
    root: project,
    build: { outDir: dist, emptyOutDir: true },
});
console.log('ok: vite build lowered the 2D physics simulation, built the game and bundled the page');
const page = join(web, 'tests', '.out', 'physics2d', 'page.html');
writeFileSync(page, readFileSync(join(dist, 'index.html'), 'utf8'));
const shown = spawnSync(process.execPath, [
    join(web, '..', 'cmake', 'run_web_served_test.mjs'),
    browser,
    page,
    join(web, 'tests', '.out', 'physics2d', 'browser'),
    '--routes',
    join(web, 'tests', 'dist-routes.mjs'),
    '--seconds',
    '90',
], { encoding: 'utf8', env: { ...process.env, PURR_TEST_DIST: dist } });
process.stdout.write(shown.stdout + shown.stderr);
const ok = shown.status === 0 && shown.stdout.includes('passed');
console.log('PURR_CONFORMANCE ' + JSON.stringify({ scenario: 'C09_physics_2d', frontend: 'web', pass: ok }));
if (!ok) {
    console.log('FAILED: C09_physics_2d (Box2D) browser conformance test');
    process.exit(1);
}
