// A simulated class's fields of a page's type (`mark?: THREE.Mesh`) in a room of two pages, one of which joins late, over a
// relay far enough away that it guesses wrong: Events.Shown comes for what was there already, where Events.Spawned doesn't,
// and Events.Hidden for a spawn that a rollback takes back, where Events.Destroyed doesn't. sim.models does both by itself.
//
//   node web/tests/page_fields.mjs <an installed purr> [browser]

import assert from 'node:assert/strict';
import { cpSync, mkdirSync, mkdtempSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { createServer } from 'vite';
import { posted, until as eventually } from '../../tools/test_program.mjs';
import purr from '../packages/vite/dist/index.js';
import { resolveBrowser, showPage } from './browser.mjs';
import { startRelay } from './relay.mjs';

const browser = resolveBrowser(process.argv[3]), base = join(import.meta.dirname, '.out');
if (!browser) {
    console.log('SKIPPED: no Chrome or Edge found. Set PURR_BROWSER to run web tests.');
    process.exit(0);
}
mkdirSync(base, { recursive: true });
const folder = mkdtempSync(join(base, 'page-fields-')), root = join(folder, 'game'), now = {}, failures = [], pages = [];
cpSync(join(import.meta.dirname, 'page_fields'), root, { recursive: true });
const relay = await startRelay({ latencyMs: 60 });
const dev = await createServer({
    configFile: false, root, cacheDir: join(root, '.vite'), logLevel: process.env.PURR_TEST_LOG ?? 'silent', server: { host: '127.0.0.1', port: 0 },
    plugins: [{ name: 'results', enforce: 'pre', configureServer(server) {
        server.middlewares.use('/result', async (request, response) => {
            const said = JSON.parse(await posted(request));
            if (said.error) failures.push(said.error);
            else now[said.who] = said;
            response.end();
        });
    } }, purr({ title: 'Page fields', purr: resolve(process.argv[2]) })],
});
const show = (name, asked) => pages.push(showPage(browser, join(folder, `${name}-profile`), `${dev.resolvedUrls.local[0]}?${new URLSearchParams({ relay: relay.url, ...asked })}`));
const sees = () => JSON.stringify({ failures, now }, null, 1);
const until = (what, test) => eventually(what, test, { seconds: 90, sees, wrong: () => failures.length && sees() });
const times = (page, what) => now[page].heard.filter(line => line === what).length;

try {
    await dev.listen();
    show('host', {});
    await until('the host opens a room', () => now.host?.room && now.host.lamp?.lit > 60);
    show('joiner', { room: now.host.room });
    await until('the other joins', () => now.joiner?.state === 'connected' && now.joiner.lamp?.lit > 60);
    await until('a wrong guess is taken back, and a ghost ends', () => times('joiner', 'ghost hidden, with its mark') > 1 && times('joiner', 'ghost destroyed, with its mark') > 0
        && times('host', 'ghost destroyed, with its mark') > 0);

    assert.deepEqual([times('host', 'lamp spawned'), times('host', 'lamp shown')], [1, 1], 'the one that was there as the lamp was made heard both');
    assert.deepEqual([times('joiner', 'lamp spawned'), times('joiner', 'lamp shown')], [0, 1], 'the one that joined late heard only Shown');
    for (const page of ['host', 'joiner']) {
        const { lamp, made, came, ghosts } = now[page], [shown, hidden, gone] = ['shown', 'hidden, with its mark', 'destroyed, with its mark'].map(what => times(page, `ghost ${what}`));
        assert.ok(lamp.marked && lamp.bulb > 60 && made === 1, `${page}: the lamp has its mark, and the model that sim.models made: ${JSON.stringify(now[page])}`);
        assert.equal(shown - hidden - gone, ghosts, `${page}: each ghost shown was hidden or destroyed, and never both: ${JSON.stringify(now[page])}`);
        assert.equal(gone + ghosts, came, `${page}: those destroyed are those that really came: ${JSON.stringify(now[page])}`);
        assert.ok(!now[page].heard.includes('ghost hidden') && !now[page].heard.includes('ghost destroyed'), `${page}: a ghost still has its mark as it goes`);
    }
    assert.equal(times('host', 'ghost hidden, with its mark'), 0, 'the one who holds the key guesses nothing');
    await until('nothing of a ghost stays in the scene', () => now.joiner.ghosts === 0 && now.joiner.now === 1);
    assert.ok(now.joiner.most > 1, "...where sim.models had put it");
    console.log(`ok: page fields: Shown for one who joins late, Hidden for ${times('joiner', 'ghost hidden, with its mark')} spawns taken back`);
} finally {
    await Promise.all(pages.map(page => page.stop()));
    await dev.close();
    relay.close();
    rmSync(folder, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
}
process.exit(0);
