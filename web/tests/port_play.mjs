// The whole way of a page's game into a match, played (web/tests/run.mjs runs it after the packages are built). A small game of
// tests/port is ported by `purr port`, what the tool lists is done as a developer does it (tests/port_play/<game>/by-hand.diff), and
// the page is built and played with real keys (play.mjs there). The game as it was then plays the same keys tick by tick, in a page
// of its own: everything is at the same place after each tick.
//   - rally: Three.js, whose classes have a mesh in a field.
//   - reef: Phaser, whose classes extend its game objects and are split. It counts in pixels, and two machines play it with a
//     prediction range.
//
//   node web/tests/port_play.mjs --purr <an installed purr> [--game rally] [--browser <chrome or edge>] [--update]
//
// Where the porter writes something else than before, by-hand.diff may no longer fit: do by hand what it lists, in
// tests/.out/port_play/<game>/src, and run this with --update, which writes by-hand.diff from there.

import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { folder, isolated, serve, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';
import { openChrome } from './chrome.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2), update = args.includes('--update'), option = name => args.includes(name) ? args[args.indexOf(name) + 1] : '';
const browser = resolveBrowser(option('--browser')), games = option('--game') ? [option('--game')] : ['rally', 'reef'];
process.env.PURR_COMMAND = resolve(option('--purr'));
process.env.PURR_HIDDEN = '1';
const { build } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);

for (const name of games) {
    const game = join(web, 'tests', 'port', name, 'src'), own = join(web, 'tests', 'port_play', name), app = join(web, 'tests', '.out', 'port_play', name), hand = join(own, 'by-hand.diff');
    const check = (what, ok, detail = '') => {
        if (!ok) {
            console.log(`FAILED: ${name}: ${what}${detail ? `: ${detail}` : ''}`);
            process.exit(1);
        }
        console.log(`ok: ${name}: ${what}`);
    };
    const copy = (from, to, only = () => true) => {
        mkdirSync(to, { recursive: true });
        for (const file of readdirSync(from).filter(only)) writeFileSync(join(to, file), readFileSync(join(from, file), 'utf8').replaceAll('\r\n', '\n'));
    };
    const port = (...words) => spawnSync(process.execPath, [join(web, 'packages', 'vite', 'bin', 'purr-port.mjs'), ...words], { cwd: app, encoding: 'utf8' });
    // (Git takes the folder as it is, and not as one of this repository's)
    const git = (...words) => spawnSync('git', words, { cwd: app, encoding: 'utf8', env: { ...process.env, GIT_CEILING_DIRECTORIES: join(app, '..') } });

    // What the test adds to the ported game, and the page of the game as it was
    const added = readdirSync(own).filter(file => /\.ts$/.test(file) && !/^(?:replay|vite\.config)\.ts$/.test(file)), edited = join(app, 'edited');
    rmSync(edited, { recursive: true, force: true });
    if (update && existsSync(join(app, 'src'))) cpSync(join(app, 'src'), edited, { recursive: true, filter: path => !/[\\/]game$/.test(path) && !added.some(file => path.endsWith(file)) });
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
    check('what was done by hand fits what purr port writes', fitted.status === 0, `${fitted.stderr}${ported.stdout}\nDo by hand what it lists, in ${join(app, 'src')}, and run this again with --game ${name} --update`);
    const again = port('src');
    check('...and the tool finds nothing more to do', again.status === 0, again.stdout + again.stderr);

    for (const file of added) writeFileSync(join(app, 'src', file), readFileSync(join(own, file)));
    let refused = '';
    await build({ logLevel: 'silent', configFile: join(app, 'vite.config.ts'), root: app }).catch(error => { refused = String(error?.message ?? error); });
    check('the page builds', !refused, refused);
    const tsc = spawnSync(process.execPath, [join(web, 'node_modules', 'typescript', 'bin', 'tsc'), '-p', app], { encoding: 'utf8' });
    check('...and type-checks', tsc.status === 0, tsc.stdout + tsc.stderr);

    const server = await serve(folder(join(app, 'dist'), isolated)), pages = [];
    /** A page of its own machine, and what it's waited for. */
    const open = async who => {
        const page = await openChrome(browser, join(app, 'browser', who), ['--window-size=800,600', '--enable-unsafe-swiftshader']);
        pages.push(page);
        const until = (what, expression, seconds = 40) => eventually(what, () => page.value(expression), { seconds, sees: () => `The page said: ${page.problems.join('\n') || 'nothing'}` })
            .catch(error => check(what, false, error.message));
        return Object.assign(page, { until, press: (code, type) => page.ask('Input.dispatchKeyEvent', { type, code, key: code.slice(3).toLowerCase(), windowsVirtualKeyCode: code.charCodeAt(3) }) });
    };
    try {
        const { play } = await import(new URL(`./port_play/${name}/play.mjs`, import.meta.url).href);
        await play({ web, url: server.url.replace(/\/$/, ''), open, check });
    } finally {
        await Promise.all(pages.map(page => page.close()));
        await server.close();
    }
}
