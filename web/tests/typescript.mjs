// The simulated TypeScript page test (web/tests/run.mjs runs it after the packages are built): tests/typescript is a
// Vite project whose game is a simulated class (src/ball.ts); `vite build` lowers it, builds it with an installed purr
// and bundles the page, whose src/main.ts reads and commands the class's objects and checks each answer; the page then
// runs in headless Chrome or Edge. The project's node_modules aren't installed: what it imports is found in
// web/node_modules, as Node looks up the folders.
//
//   node web/tests/typescript.mjs --purr <an installed purr> [--browser <chrome or edge>]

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

const project = join(web, 'tests', 'typescript');
const dist = join(web, 'tests', '.out', 'typescript', 'dist');
await build({ logLevel: 'warn', configFile: join(project, 'vite.config.ts'), root: project,
              build: { outDir: dist, emptyOutDir: true } });
console.log('ok: vite build lowered the simulated class, built the game and bundled the page');
const page = join(web, 'tests', '.out', 'typescript', 'page.html');
writeFileSync(page, readFileSync(join(dist, 'index.html'), 'utf8'));
const shown = spawnSync(process.execPath, [join(web, '..', 'cmake', 'run_web_served_test.mjs'), browser, page,
    join(web, 'tests', '.out', 'typescript', 'browser'), '--routes', join(web, 'tests', 'dist-routes.mjs'), '--seconds', '90'],
    { encoding: 'utf8', env: { ...process.env, PURR_TEST_DIST: dist } });
process.stdout.write(shown.stdout + shown.stderr);
const ok = shown.status === 0 && shown.stdout.includes('passed');
for (const scenario of ['C01_lifecycle', 'C02_commands_ownership', 'C03_events_local_verified', 'C04_refs_queries_inheritance']) {
    console.log('PURR_CONFORMANCE ' + JSON.stringify({ scenario, frontend: 'web', pass: ok }));
}
if (!ok) {
    console.log('FAILED: the page test of simulated TypeScript');
    process.exit(1);
}
