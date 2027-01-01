// A gun whose bullets are made with `new Bullet(at, speed)` and `Bullet.spawn({ ... })` (tests/guns), of a class that one
// defineEntity has: with Three.js in meters, and on a plain canvas in pixels. Each bullet is the whole entity, with the body that
// flies it into a target, from where its constructor put it. Played in a browser with the space bar held down.
//
//   node web/tests/guns.mjs --purr <an installed purr> [--browser <chrome or edge>]

import assert from 'node:assert/strict';
import { cpSync, mkdirSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { folder, isolated, serve, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';
import { openChrome } from './chrome.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const option = name => (args.includes(name) ? args[args.indexOf(name) + 1] : undefined);
const browser = resolveBrowser(option('--browser'));
if (!browser) {
    console.log('SKIPPED: no Chrome or Edge found. Set PURR_BROWSER to run web tests.');
    process.exit(0);
}
process.env.PURR_COMMAND = resolve(option('--purr'));
process.env.PURR_HIDDEN = '1';
const { build } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);
const { default: purr } = await import(new URL('../packages/vite/dist/index.js', import.meta.url).href);
const out = join(web, 'tests', '.out', 'guns');
rmSync(out, { recursive: true, force: true });

async function played(name, settings, { at, far }) {
    const app = join(out, name);
    mkdirSync(app, { recursive: true });
    cpSync(join(web, 'tests', 'guns', name, 'src'), join(app, 'src'), { recursive: true });
    writeFileSync(join(app, 'tsconfig.json'), JSON.stringify({ compilerOptions: {
        target: 'ES2022', module: 'ESNext', moduleResolution: 'Bundler', lib: ['ES2022', 'DOM', 'DOM.Iterable'], strict: true, noEmit: true, skipLibCheck: true,
    }, include: ['src'] }));
    writeFileSync(join(app, 'index.html'), '<!doctype html><html><body><script type="module" src="/src/main.ts"></script></body></html>');
    await build({ logLevel: 'error', configFile: false, root: app, plugins: [purr({ mode: 'distribution', title: name, maxPlayers: 4, ...settings })], build: { target: 'es2022' } });
    const server = await serve(folder(join(app, 'dist'), isolated));
    const page = await openChrome(browser, join(app, 'browser'), ['--window-size=800,600', '--enable-unsafe-swiftshader']);
    const until = (what, expression) => eventually(what, () => page.value(expression), { seconds: 40, sees: () => `The page said: ${page.problems.join('\n') || 'nothing'}` });
    const space = type => page.ask('Input.dispatchKeyEvent', { type, code: 'Space', key: ' ', windowsVirtualKeyCode: 32 });
    try {
        await page.open(server.url);
        await until('the match runs', "typeof ticks === 'function' && ticks() > 5");
        await space('keyDown');
        await until('thirty shots', 'seen().fired >= 30');
        await space('keyUp');
        await until('each of them hits', 'seen().landed.length === seen().fired');
        const { fired, landed, frames, targets, plain } = await page.value('seen()'), lanes = [0, 1, 2].map(lane => Math.ceil((fired - lane) / 3));
        // (A plain canvas has no camera to name)
        assert.deepEqual(page.problems.filter(said => !/which camera it draws with/.test(said)), [], 'the page says nothing');
        assert.ok(frames.every(([all, whole]) => all === whole), `${name}: each bullet is the whole entity`);
        assert.ok(frames.filter(([, , fly]) => fly > 0).length > 20, `${name}: the page sees their bodies fly: ${JSON.stringify(frames.slice(-20))}`);
        assert.ok(landed.every(way => way > far[0] && way < far[1]), `${name}: each flew from where its constructor put it to a target: ${landed}`);
        assert.deepEqual(targets.sort((a, b) => a[0] - b[0]), [0, 1, 2].map(lane => [lane, 50 + lane - lanes[lane] * (lane === 2 ? 2 : 1), ...at(lane)]), `${name}: the targets are where their constructor put them, and were hit`);
        assert.equal(plain, 3);
        console.log(`ok: ${name}: ${fired} bullets made with new and with spawn flew ${Math.min(...landed).toFixed(1)} to ${Math.max(...landed).toFixed(1)} into their targets`);
    } finally {
        await page.close();
        await server.close();
    }
}

await Promise.all([
    played('three', {}, { at: lane => [10, lane * 3], far: [8, 10] }),
    played('canvas', { pixels: true }, { at: lane => [500, 100 + lane * 100], far: [430, 480] }), // (One that's spawned at 40 has 0 from its constructor, which ran before it was put there)
]);
console.log('passed');
