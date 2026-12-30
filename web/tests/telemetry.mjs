// The web packages' telemetry (packages/vite/src/telemetry.ts, packages/cheetah/src/telemetry.ts): what the dev server says
// as it starts and a page of its match, which matches count, and that nothing is sent where it's turned off, by a program,
// on CI or in a browser with no window. That a match is counted once is consensus.mjs's.
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readdirSync, readFileSync, rmSync } from 'node:fs';
import { createServer } from 'node:http';
import { join } from 'node:path';
import { version as vite } from 'vite';
import { posted, until } from '../../tools/test_program.mjs';
import { countMatch, mayCount, transportOf } from '../packages/cheetah/dist/telemetry.js';
import purr from '../packages/vite/dist/index.js';
import { mayStart, Telemetry } from '../packages/vite/dist/telemetry.js';

const { version } = JSON.parse(readFileSync(join(import.meta.dirname, '../packages/vite/package.json'), 'utf8'));
const came = [];
const site = createServer(async (request, response) => {
    came.push({ line: `${request.method} ${request.url}`, type: request.headers['content-type'], is: JSON.parse(await posted(request)) });
    response.end('{}');
});
await new Promise(done => site.listen(0, '127.0.0.1', done));
mkdirSync(join(import.meta.dirname, '.out'), { recursive: true });
const config = mkdtempSync(join(import.meta.dirname, '.out/telemetry-'));
for (const name of ['CI', 'VITEST', 'PURR_HIDDEN']) delete process.env[name];
Object.assign(process.env, { PURRNET_API: `http://127.0.0.1:${site.address().port}/api`, PURRNET_CONFIG: config });

try {
    for (const [env, may] of [[{}, true], [{ CI: 'true' }, false], [{ CI: 'True' }, false], [{ CI: 'false' }, true], [{ PURR_HIDDEN: '1' }, false], [{ VITEST: 'true' }, false]]) {
        assert.equal(mayStart(env), may, JSON.stringify(env));
    }
    const shown = 'Mozilla/5.0 Chrome/140.0.0.0 Safari/537.36';
    for (const [browser, may] of [[{ userAgent: shown }, true], [{ userAgent: shown.replace('Chrome', 'HeadlessChrome') }, false],
        [{ userAgent: shown, webdriver: true }, false]]) assert.equal(mayCount(browser), may, JSON.stringify(browser));

    // Consensus, server, players, room
    for (const [match, by] of [[[2, false, 1, ''], 'Consensus'], [[0, false, 0, ''], ''], [[0, true, 1, ''], ''], [[1, true, 1, ''], ''], [[0, true, 1, 'ABC234'], 'PurrLay'],
        [[0, false, 2, ''], 'Direct'], [[0, false, 2, 'play.example.com:5001/1'], 'Direct']]) assert.equal(transportOf(...match), by, JSON.stringify(match));

    // What the plugin gives the page, and that one option turns off both
    const told = (options, command) => JSON.parse(JSON.stringify(purr(options).config({}, { command }).define.__PURR_TELEMETRY__));
    assert.equal(told({ telemetry: false }, 'serve'), null);
    assert.equal(told({ telemetry: false }, 'build'), null);
    assert.throws(() => purr({ telemetry: 'no' }), /purr\(\{ telemetry \}\) must be true or false, not "no"/);
    assert.deepEqual(readdirSync(config), [], 'one that is off makes no ID');
    const built = told({}, 'build');
    assert.deepEqual(built, { version, to: `${process.env.PURRNET_API}/telemetry/event`, installation: '' }, "a built page has no ID of the developer's");

    const said = [], say = text => said.push(text);
    new Telemetry(false).started(say);
    await new Telemetry(true).started(say);
    await new Telemetry(true).started(say);
    await until('the start', () => came.length > 0);
    assert.equal(said.length, 1, 'said once, as the ID is made');
    assert.match(said[0], /purr\(\{ telemetry: false \}\).*https:\/\/purrnet\.dev\/docs\/cheetah\/telemetry/);
    const id = came[0].is.installation_id;
    assert.match(id, /^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/);
    assert.ok(came[0].is.metadata.os);
    delete came[0].is.metadata.os;
    assert.deepEqual(came[0], { line: 'POST /api/telemetry/event', type: 'application/json',
        is: { installation_id: id, event_type: 'cheetah_project_start', source: 'editor', metadata: { cheetah_version: version, vite_version: vite } } });

    // A page's: the dev server's has its ID, a built one's its own for as long as it's open, and keeps nothing in the browser
    const kept = [];
    globalThis.localStorage = { getItem: name => { kept.push(name); return null; }, setItem: name => kept.push(name) };
    const dev = told({}, 'serve');
    assert.equal(dev.installation, id);
    const before = came.length;
    countMatch(null, 'Consensus', 3);
    await countMatch(dev, 'Consensus', 3, { userAgent: shown });
    await countMatch(built, 'PurrLay', 2, { userAgent: shown });
    await countMatch(built, 'PurrLay', 2, { userAgent: shown });
    await countMatch(built, 'PurrLay', 2, { userAgent: 'HeadlessChrome' });
    const pages = came.slice(before).map(c => c.is);
    assert.equal(pages.length, 3);
    assert.deepEqual(pages[0], { installation_id: id, event_type: 'cheetah_connection', source: 'editor', metadata: { cheetah_version: version, transport: 'Consensus', player_count: 3 } });
    assert.deepEqual([pages[1].source, pages[1].metadata.player_count, pages[1].installation_id], ['build', 2, pages[2].installation_id]);
    assert.notEqual(pages[1].installation_id, id);
    assert.deepEqual(kept, [], "nothing is kept in a player's browser");
    await countMatch({ ...built, to: 'http://127.0.0.1:1/' }, 'PurrLay', 2, { userAgent: shown }); // The game hears nothing of it
} finally {
    site.close();
    rmSync(config, { recursive: true, force: true });
}
console.log('ok: the web telemetry says what the page says, and nothing where it is off');
