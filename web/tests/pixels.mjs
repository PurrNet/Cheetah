// One 2D game (tests/pixels) counted in meters, y up, and in the page's pixels, y down (`purr({ pixels: true })`), each
// shown by Phaser: what falls, bounces, flies, sleeps, hangs and is driven by joints' motors is where the other has it on
// the page, tick by tick, so the match is told all it needs of a pixel. And two builds that differ in the setting alone
// are two games, which don't play together.
//
//   node web/tests/pixels.mjs --purr <an installed purr> [--browser <chrome or edge>]

import assert from 'node:assert/strict';
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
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
const out = join(web, 'tests', '.out', 'pixels');
rmSync(out, { recursive: true, force: true });

/** Builds the game one way, as a developer would, and gives the identity a machine is let in by. */
async function built(name, settings, units, source = 'src') {
    const app = join(out, name);
    mkdirSync(app, { recursive: true });
    cpSync(join(web, 'tests', 'pixels', source), join(app, 'src'), { recursive: true });
    writeFileSync(join(app, 'src', 'units.ts'), `// How many of the match's units a meter is, and which way its y goes on the page\nexport const METER = ${units[0]};\nexport const DOWN = ${units[1]};\n`);
    writeFileSync(join(app, 'tsconfig.json'), JSON.stringify({ compilerOptions: {
        target: 'ES2022', module: 'ESNext', moduleResolution: 'Bundler', lib: ['ES2022', 'DOM', 'DOM.Iterable'], strict: true, noEmit: true, skipLibCheck: true,
    }, include: ['src'] }));
    writeFileSync(join(app, 'index.html'), '<!doctype html><html><body style="margin:0"><script type="module" src="/src/main.ts"></script></body></html>');
    await build({ logLevel: 'error', configFile: false, root: app, plugins: [purr({ mode: 'distribution', title: 'pixels', maxPlayers: 4, ...settings })] });
    return { app, id: /simulation: "(\w+)"/.exec(readFileSync(join(app, 'src', 'game', 'game.js'), 'utf8'))[1] };
}

async function played({ app }) {
    const server = await serve(folder(join(app, 'dist'), isolated));
    const page = await openChrome(browser, join(app, 'browser'), ['--window-size=800,600', '--enable-unsafe-swiftshader']);
    const until = (what, expression) => eventually(what, () => page.value(expression), { seconds: 40, sees: () => `The page said: ${page.problems.join('\n') || 'nothing'}` });
    try {
        await page.open(server.url);
        await until('the match runs', "typeof ticks === 'function' && ticks() > 0");
        await page.ask('Input.dispatchMouseEvent', { type: 'mouseMoved', x: 60, y: 45 });
        await until('240 ticks', 'ticks() >= 240');
        const seen = await page.value('seen()');
        assert.deepEqual(page.problems, [], 'the page says nothing');
        return seen;
    } finally {
        await page.close();
        await server.close();
    }
}

const ways = { meters: await built('meters', {}, [1, -1]), pixels: await built('pixels', { pixels: true }, [100, 1]) };
const [meters, pixels] = await Promise.all([played(ways.meters), played(ways.pixels)]);
const NAMES = { 1: 'a box with no size said', 2: 'a box that lands on its corner', 3: 'a ball that bounces', 4: 'a ball at 3000 pixels a second', 5: 'a box that spins',
    6: 'a box given an impulse', 7: "a hinge's motor", 8: "a slider's motor", 9: 'a cart', 10: "the cart's left wheel", 11: "the cart's right wheel", 12: 'a box on a spring', 13: 'a ball on a chain' };
for (const [kind, name] of Object.entries(NAMES)) {
    const a = meters.ways[kind], b = pixels.ways[kind];
    assert.ok(a?.length > 200 && Math.abs(a.length - b.length) < 2, `${name} is in the match both ways`);
    let far = 0, turned = 0;
    for (let i = 0; i < Math.min(a.length, b.length); i++) {
        far = Math.max(far, Math.hypot(a[i][0] - b[i][0], a[i][1] - b[i][1]));
        turned = Math.max(turned, Math.abs(a[i][2] - b[i][2]));
    }
    const [x, y] = [meters.things[kind], pixels.things[kind]];
    // Box2D takes a box's corners in another order in a world that's turned over, so one that lands tips a hair sooner
    const lands = kind === '2', most = lands ? 3 : 0.5;
    assert.ok(far < most && turned < most / 20, `${name} goes the same way: it's ${far} pixels and ${turned} radians off at most`);
    assert.ok(!x.hits === !y.hits && Math.abs(x.hits - y.hits) < 3, `${name} is sent its Hits: ${x.hits}, and ${y.hits} in pixels`);
    assert.ok(!x.slept === !y.slept && Math.abs(x.slept - y.slept) < 20, `${name} falls asleep: at tick ${x.slept}, and ${y.slept} in pixels`);
    console.log(`ok: ${name} is at most ${far.toFixed(3)} pixels and ${turned.toFixed(4)} radians off, with ${y.hits} hits${y.slept ? `, asleep at tick ${y.slept}` : ''}`);
}
assert.ok(pixels.ways[4].at(-1)[0] > 11000, 'a fast ball is as fast as it was sent');
assert.ok(pixels.ways[7][60][2] > 2 && pixels.ways[7][60][2] < 4, "a motor's speed above 0 turns clockwise");
assert.ok(meters.things[1].slept && meters.things[3].hits > 1 && pixels.ways[9].at(-1)[0] > 330, 'the boxes sleep, the ball bounces and the cart drives');
assert.ok(Math.abs(pixels.ways[13].at(-1)[1] - 188) < 1, 'a chain holds what comes from above');
for (const [name, seen] of Object.entries({ meters, pixels })) {
    const near = (a, b) => a.every((x, i) => Math.abs(x - b[i]) < 0.01);
    assert.ok(near(seen.normal, [0, -1]), `${name}: the ground's way out is up the page, not ${seen.normal}`);
    assert.ok(near(seen.pointed, [60, 45, 0]), `${name}: the pointer is where the page has it, not at ${seen.pointed}`);
    assert.ok(near(seen.seen, [240, 160, 160]), `${name}: every machine knows what the player sees, not ${seen.seen}`);
}
console.log("ok: the pointer, a ray's normal and the player's camera are the page's");
assert.equal(pixels.refused, 'PWB0010: The match counts in pixels already. Remove pixelsPerUnit from Simulation.load.');

// A match takes only machines of its own build, whose identity has the setting in it: with no physics, where it changes
// no line of the match, it's all that tells the two apart
assert.notEqual(ways.meters.id, ways.pixels.id);
const plain = [{}, { pixels: false }, { pixels: true }];
const ids = [];
for (const [i, settings] of plain.entries()) ids.push((await built(`plain${i}`, settings, [1, 1], 'plain')).id);
assert.equal(ids[0], ids[1], 'left out is false');
assert.notEqual(ids[0], ids[2], 'a game without physics is another game in pixels too');
console.log('ok: a build in pixels is another game, with physics and without');
console.log('passed');
