// PurrNavMeshAgent in a page: agents walk ground that code laid, sent by their own code and another's, and what the page
// reads of them (page-agent.ts) is what simulated code has (packages/navigation). And PurrNavMeshObstacle in another: a door
// that shuts and opens on someone's way, and what's gone around (page-obstacle.ts). And PurrNavMeshLink in a third: agents that
// cross one by themselves, in their own way and side by side, and one that's switched off before it's reached (page-link.ts).
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { parseArgs } from 'node:util';
import { build } from 'vite';
import { resolveBrowser } from './browser.mjs';

const { values } = parseArgs({ options: { purr: { type: 'string' }, browser: { type: 'string' }, only: { type: 'string' } } });
if (!values.purr) throw new Error('pass --purr <installed purr>');
process.env.PURR_COMMAND = resolve(values.purr);
const web = fileURLToPath(new URL('../', import.meta.url));
const browser = resolveBrowser(values.browser);
if (!browser) throw new Error('pass --browser <Chrome or Edge>');
for (const page of values.only ? [values.only] : ['agents', 'obstacles', 'links']) {
    const out = join(web, 'tests', '.out', page);
    const dist = join(out, 'dist');
    await build({ root: join(web, 'tests', page), logLevel: 'error', build: { outDir: dist, emptyOutDir: true } });
    const result = spawnSync(process.execPath, [
        join(web, '..', 'cmake', 'run_web_served_test.mjs'), browser, join(dist, 'index.html'), join(out, 'browser'),
        '--routes', join(web, 'tests', 'dist-routes.mjs'), '--seconds', '45',
    ], { stdio: 'inherit', env: { ...process.env, PURR_TEST_DIST: dist } });
    assert.equal(result.status, 0, `${page} on a page`);
}
