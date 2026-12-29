// live_page.mjs's browser goes with the test that opened it, however that ends: it leaves by itself or by an error, or
// the browser stops answering as it's opened or closed. What is asked is the browser's own DevTools port, which nothing
// else has, so no other browser of the machine is looked at.
//
//   node --test web/tests/live_page.test.mjs
import assert from 'node:assert/strict';
import { existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { after, test } from 'node:test';
import { run, until } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';

const browser = resolveBrowser();
const work = mkdtempSync(join(tmpdir(), 'purr-live-page-'));
const options = { concurrency: true, skip: !browser && 'no Chrome or Edge', timeout: 120000 };
after(() => rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 }));

const answers = port => fetch(`http://127.0.0.1:${port}/json/version`, { headers: { connection: 'close' }, signal: AbortSignal.timeout(2000) })
    .then(async answer => (await answer.json()).webSocketDebuggerUrl, () => null);

// A test of its own that opens browser `name` and does `then`. What it said, and whether its browsers have gone
async function left(name, then, count = 1) {
    const script = join(work, `${name}.mjs`), ports = join(work, `${name}.ports`);
    writeFileSync(script, `import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { openPage } from ${JSON.stringify(new URL('./live_page.mjs', import.meta.url).href)};
const [exe, work, name, ports] = ${JSON.stringify([browser, work, name, ports])};
const port = i => readFileSync(join(work, 'browser-' + name + i, 'DevToolsActivePort'), 'utf8').split('\\n')[0];
const note = (...all) => writeFileSync(ports, all.map(port).join(' '));
${then}`);
    const ended = await run(process.execPath, [script], { what: name, seconds: 60 });
    assert.ok(existsSync(ports), `${name} opened no browser: ${ended.out}`);
    const open = readFileSync(ports, 'utf8').split(' ');
    assert.equal(open.length, count);
    const stayed = [];
    for (const at of open) {
        if (await until('the browser is gone', async () => !await answers(at), { seconds: 5 }).catch(() => false)) continue;
        stayed.push(at);
        const socket = new WebSocket(await answers(at)); // This test leaves none either
        await new Promise(done => { socket.onclose = done; socket.onopen = () => socket.send('{"id":1,"method":"Browser.close"}'); });
    }
    return { ...ended, stayed };
}

test('a test that fails leaves no browser', options, async () => {
    const ended = await left('failed', `await openPage(exe, work, name + 0); await openPage(exe, work, name + 1); note(0, 1); process.exit(1);`, 2);
    assert.equal(ended.code, 1, ended.why);
    assert.deepEqual(ended.stayed, []);
});

test('...nor one that throws', options, async () => {
    const ended = await left('threw', `await openPage(exe, work, name + 0); note(0); throw new Error('on purpose');`);
    assert.match(ended.out, /on purpose/);
    assert.equal(ended.late, false);
    assert.deepEqual(ended.stayed, []);
});

test('a browser that never answers as it is opened is ended, and said', options, async () => {
    const ended = await left('mute', `globalThis.WebSocket = class { constructor() { note(0); } close() {} };
await openPage(exe, work, name + 0, { seconds: 5 }).then(() => console.log('opened'), error => console.log('refused: ' + error.message));
process.exitCode = 7;`);
    assert.equal(ended.late, false, 'it waited for good');
    assert.match(ended.out, /refused: .*mute0/);
    assert.equal(ended.code, 7);
    assert.deepEqual(ended.stayed, []);
});

test('...and one that stops answering closes all the same', options, async () => {
    const ended = await left('stuck', `const page = await openPage(exe, work, name + 0); note(0);
WebSocket.prototype.send = () => {};
await page.close();
console.log('closed');`);
    assert.equal(ended.late, false, 'it waited for good');
    assert.match(ended.out, /closed/);
    assert.deepEqual(ended.stayed, []);
});
