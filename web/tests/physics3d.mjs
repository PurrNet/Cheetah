// C08_physics_3d (Box3D) conformance E2E browser test runner:
// builds web/tests/physics3d with @purrnet/vite + Vite, serves it via cmake/run_web_served_test.mjs in headless
// Chrome/Edge, and emits the PURR_CONFORMANCE JSON result line.
//
//   node web/tests/physics3d.mjs --purr <an installed purr> [--browser <chrome or edge>]

import { spawnSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { resolveBrowser } from './browser.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const purrIdx = args.indexOf('--purr');
if (purrIdx < 0 || !args[purrIdx + 1]) {
    console.error('usage: node web/tests/physics3d.mjs --purr <path-to-purr> [--browser <chrome|edge>]');
    process.exit(2);
}
const purr = args[purrIdx + 1];
const browser = resolveBrowser(args.includes('--browser') ? args[args.indexOf('--browser') + 1] : '');
process.env.PURR_COMMAND = resolve(purr);
process.env.PURR_HIDDEN = '1';

const { build } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);

const project = join(web, 'tests', 'physics3d');
const dist = join(web, 'tests', '.out', 'physics3d', 'dist');
await build({
    logLevel: 'warn',
    configFile: join(project, 'vite.config.ts'),
    root: project,
    build: { outDir: dist, emptyOutDir: true },
});
console.log('ok: vite build lowered the 3D physics world, built the game and bundled the page');

const page = join(web, 'tests', '.out', 'physics3d', 'page.html');
writeFileSync(page, readFileSync(join(dist, 'index.html'), 'utf8'));

const shown = spawnSync(
    process.execPath,
    [
        join(web, '..', 'cmake', 'run_web_served_test.mjs'),
        browser,
        page,
        join(web, 'tests', '.out', 'physics3d', 'browser'),
        '--routes',
        join(web, 'tests', 'dist-routes.mjs'),
        '--seconds',
        '90',
    ],
    { encoding: 'utf8', env: { ...process.env, PURR_TEST_DIST: dist } },
);

process.stdout.write(shown.stdout + shown.stderr);
const ok = shown.status === 0 && shown.stdout.includes('passed');
console.log('PURR_CONFORMANCE ' + JSON.stringify({ scenario: 'C08_physics_3d', frontend: 'web', pass: ok }));
if (!ok) {
    console.log('FAILED: C08_physics_3d browser E2E test');
    process.exit(1);
}
