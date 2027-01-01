// The whole way of a page's game into a match, played (web/tests/run.mjs runs it after the packages are built): a small Three.js
// game (tests/port/rally) is ported by `purr port`, what the tool lists is done as a developer does it (tests/port_play/by-hand.diff),
// and the page is built and played with real keys for 300 ticks. The game as it was then plays the same keys tick by tick, in a
// page of its own: everything is at the same place after each tick. (None of its waits ends right on a tick, where the match's
// 32-bit numbers and the page's 64-bit ones can be one tick apart.)
//
//   node web/tests/port_play.mjs --purr <an installed purr> [--browser <chrome or edge>] [--update]
//
// Where the porter writes something else than before, by-hand.diff may no longer fit: do by hand what it lists, in
// tests/.out/port_play/src, and run this with --update, which writes by-hand.diff from there.

import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { folder, isolated, serve, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';
import { openChrome } from './chrome.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2), update = args.includes('--update');
const browser = resolveBrowser(args.includes('--browser') ? args[args.indexOf('--browser') + 1] : '');
process.env.PURR_COMMAND = resolve(args[args.indexOf('--purr') + 1]);
process.env.PURR_HIDDEN = '1';
const { build } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);

const TICKS = 300, NEAR = 0.01;
const game = join(web, 'tests', 'port', 'rally', 'src'), own = join(web, 'tests', 'port_play'), app = join(web, 'tests', '.out', 'port_play'), hand = join(own, 'by-hand.diff');

function check(what, ok, detail = '') {
    if (!ok) {
        console.log(`FAILED: ${what}${detail ? `: ${detail}` : ''}`);
        process.exit(1);
    }
    console.log(`ok: ${what}`);
}
const copy = (from, to, only = () => true) => {
    mkdirSync(to, { recursive: true });
    for (const file of readdirSync(from).filter(only)) writeFileSync(join(to, file), readFileSync(join(from, file), 'utf8').replaceAll('\r\n', '\n'));
};
const port = (...words) => spawnSync(process.execPath, [join(web, 'packages', 'vite', 'bin', 'purr-port.mjs'), ...words], { cwd: app, encoding: 'utf8' });
// (Git takes the folder as it is, and not as one of this repository's)
const git = (...words) => spawnSync('git', words, { cwd: app, encoding: 'utf8', env: { ...process.env, GIT_CEILING_DIRECTORIES: join(app, '..') } });

const edited = join(app, 'edited');
rmSync(edited, { recursive: true, force: true });
if (update && existsSync(join(app, 'src'))) cpSync(join(app, 'src'), edited, { recursive: true, filter: path => !/[\\/](?:game|recorder\.ts|seen\.ts)$/.test(path) });
for (const part of ['src', 'before', 'ported', 'dist']) rmSync(join(app, part), { recursive: true, force: true });
copy(own, app, file => /\.(?:html|json)$|^vite\.config\.ts$/.test(file));
copy(game, join(app, 'src'));
copy(game, join(app, 'before'), file => file !== 'main.ts');
writeFileSync(join(app, 'before', 'replay.ts'), readFileSync(join(own, 'replay.ts')));

const ported = port('--write', 'src');
check('purr port writes the classes, and lists what is left', ported.status === 4, ported.stdout + ported.stderr);
if (update) {
    check(`${edited} has what was done by hand`, existsSync(edited));
    cpSync(join(app, 'src'), join(app, 'ported'), { recursive: true });
    for (const part of ['a', 'b']) rmSync(join(app, part), { recursive: true, force: true });
    cpSync(join(app, 'src'), join(app, 'a', 'src'), { recursive: true });
    cpSync(edited, join(app, 'b', 'src'), { recursive: true });
    writeFileSync(hand, git('diff', '--no-index', '--no-prefix', '--no-color', 'a', 'b').stdout);
    for (const part of ['a', 'b']) rmSync(join(app, part), { recursive: true, force: true });
}
writeFileSync(join(app, 'by-hand.diff'), readFileSync(hand, 'utf8').replaceAll('\r\n', '\n'));
const fitted = git('apply', 'by-hand.diff');
check('what was done by hand fits what purr port writes', fitted.status === 0, `${fitted.stderr}${ported.stdout}\nDo by hand what it lists, in ${join(app, 'src')}, and run this again with --update`);
const again = port('src');
check('...and the tool finds nothing more to do', again.status === 0, again.stdout + again.stderr);

for (const file of ['recorder.ts', 'seen.ts']) writeFileSync(join(app, 'src', file), readFileSync(join(own, file)));
let refused = '';
await build({ logLevel: 'silent', configFile: join(app, 'vite.config.ts'), root: app }).catch(error => { refused = String(error?.message ?? error); });
check('the page builds', !refused, refused);
const tsc = spawnSync(process.execPath, [join(web, 'node_modules', 'typescript', 'bin', 'tsc'), '-p', app], { encoding: 'utf8' });
check('...and type-checks', tsc.status === 0, tsc.stdout + tsc.stderr);

const server = await serve(folder(join(app, 'dist'), isolated));
const page = await openChrome(browser, join(app, 'browser'), ['--window-size=800,600', '--enable-unsafe-swiftshader']);
const until = (what, expression, seconds = 40) => eventually(what, () => page.value(expression), { seconds, sees: () => `The page said: ${page.problems.join('\n') || 'nothing'}` })
    .catch(error => check(what, false, error.message));
try {
    await page.open(server.url);
    await until('the match runs', "typeof ticks === 'function' && ticks() > 0");
    const press = (code, type) => page.ask('Input.dispatchKeyEvent', { type, code, key: code.slice(3).toLowerCase(), windowsVirtualKeyCode: code.charCodeAt(3) });
    // Forward over the first coin and into the ghost behind it, then round a bend, and back
    for (const [from, type, code] of [[1, 'keyDown', 'KeyW'], [130, 'keyDown', 'KeyA'], [165, 'keyUp', 'KeyA'], [170, 'keyDown', 'KeyD'], [200, 'keyUp', 'KeyW'], [205, 'keyUp', 'KeyD'], [210, 'keyDown', 'KeyS']]) {
        await until(`tick ${from}`, `ticks() >= ${from}`);
        await press(code, type);
    }
    await until(`${TICKS} ticks`, `ticks() >= ${TICKS}`);
    await press('KeyS', 'keyUp');
    const now = await page.value('seen()');
    check('the ported game is played with each key', [1, 2, 4, 8].every(key => now.keys.some(held => held & key)), now.keys.join(' '));
    check('...takes a coin, and is hit by a ghost', now.taken.includes(true) && now.scores.some((score, i) => score < now.scores[i - 1]), now.scores.join(' '));
    check('...and its page shows the score', await page.value("[...document.querySelectorAll('div')].at(-1).textContent") === `${now.scores.at(-1)}`);
    check('...with nothing in the console', !page.problems.length, page.problems.join('\n'));

    await page.open(`${server.url.replace(/\/$/, '')}/before.html`);
    await until('the page of the game as it was', "typeof replay === 'function'");
    const before = await page.value(`replay(${now.early}, ${JSON.stringify(now.keys)})`);
    for (const [i, [what, each]] of [['the car', 1], ['the coins', 3], ['the ghosts', 2]].entries()) {
        // (Each by where it is, as a match has its objects in an order of its own. A coin with whether it's taken)
        const a = now.places[i], b = before.places[i], ofTick = (all, tick) => all.slice(tick * each, tick * each + each);
        const isSame = (n, m) => a[n].every((value, axis) => Math.abs(value - b[m][axis]) <= NEAR) && (each !== 3 || now.taken[n] === before.taken[m]);
        const far = a.findIndex((_, n) => { const tick = Math.floor(n / each) * each; return !Array.from({ length: each }, (_, k) => tick + k).some(m => isSame(n, m)); }), tick = Math.floor(far / each);
        check(`${what}: at the same place after each of ${TICKS} ticks`, a.length === TICKS * each && b.length === a.length && far < 0,
            far < 0 ? `${a.length} and ${b.length} places` : `tick ${tick + 1}: ${JSON.stringify(ofTick(a, tick))}, and ${JSON.stringify(ofTick(b, tick))} before it was ported`);
    }
    check('...with the same score', `${now.scores}` === `${before.scores}`, `${now.scores}\n${before.scores}`);
} finally {
    await page.close();
    await server.close();
}
