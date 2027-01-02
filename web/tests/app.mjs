// npm create purr's project, built with @purrnet/vite (web/tests/run.mjs runs it after the packages are built):
// create-purr writes the project into tests/.out/app, linked to this checkout's packages; `vite build` lowers its
// simulated TypeScript, builds the game and bundles the page with the game's files; tsc checks the page; a game with
// an error fails `vite build` saying its TypeScript's line; and the dev server builds on start, shows an error in the
// overlay at its TypeScript's file and line, builds again when the file is fixed, and shows the game's program failing
// on the page in the overlay at the TypeScript's line. Its page of the schedule names the TypeScript, and a line that keeps a
// method on one thread is warned of once; its page of the profiler has the times of the match another page plays. The app's own node_modules aren't installed: what it imports is found in
// web/node_modules, as Node looks up the folders.
//
// The built page then runs in headless Chrome or Edge with a few lines added that wait for its HUD to count this
// machine's runner, and fail on any error the page throws.
//
//   node web/tests/app.mjs --purr <an installed purr> [--browser <chrome or edge>]

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';
import { openPage } from './live_page.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const purr = args[args.indexOf('--purr') + 1];
const browser = resolveBrowser(args.includes('--browser') ? args[args.indexOf('--browser') + 1] : '');
process.env.PURR_COMMAND = resolve(purr);
process.env.PURR_HIDDEN = '1';
const { build, createLogger, createServer } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);

const app = join(web, 'tests', '.out', 'app');
const gameFile = join(app, 'src', 'runner.ts');
const purrFile = join(app, 'node_modules', '.purr', 'game', 'game.purr');
function check(what, ok, detail = '') {
    if (!ok) {
        console.log(`FAILED: ${what}${detail ? `: ${detail}` : ''}`);
        process.exit(1);
    }
    console.log(`ok: ${what}`);
}
const quiet = { logLevel: 'silent', configFile: join(app, 'vite.config.ts'), root: app };

// The project, as npm create purr writes it
rmSync(app, { recursive: true, force: true });
const made = spawnSync(process.execPath, [join(web, 'packages', 'create-purr', 'index.mjs'), app, '--packages', web],
    { encoding: 'utf8' });
check('create-purr writes the project', made.status === 0, made.stderr);
check('it says to npm install', made.stdout.includes('  npm install\n'), made.stdout);
check('...which copies the checkout\'s packages at every install in it, a later npm i too',
    readFileSync(join(app, '.npmrc'), 'utf8').includes('install-links=true'));
check('the page has an icon of its own, so the browser asks for no /favicon.ico',
    /<link rel="icon" href="data:/.test(readFileSync(join(app, 'index.html'), 'utf8')));
// --packages takes the repository's root as well as its web/ (or the Cheetah-Web checkout's root), and names the
// folder it looks for when it's neither
const fromRoot = join(web, 'tests', '.out', 'app-from-root');
rmSync(fromRoot, { recursive: true, force: true });
const rooted = spawnSync(process.execPath, [join(web, 'packages', 'create-purr', 'index.mjs'), fromRoot, '--packages', join(web, '..')],
    { encoding: 'utf8' });
check('--packages takes the repository\'s root', rooted.status === 0
    && readFileSync(join(fromRoot, 'package.json'), 'utf8').includes('"file:../../../packages/three"'), rooted.stderr);
rmSync(fromRoot, { recursive: true, force: true });
const wrong = spawnSync(process.execPath, [join(web, 'packages', 'create-purr', 'index.mjs'), fromRoot, '--packages', join(web, 'tests')],
    { encoding: 'utf8' });
check('...and names the folder it looks for in one that isn\'t a checkout', wrong.status === 1
    && wrong.stderr.includes('packages/three/package.json') && wrong.stderr.includes('Cheetah-Web'), wrong.stderr);
for (const file of ['package.json', 'vite.config.ts', 'index.html', 'src/main.ts', 'src/runner.ts', 'src/controls.ts',
                    '.gitignore', 'tsconfig.json', 'AGENTS.md', '.mcp.json']) {
    check(`it has ${file}`, existsSync(join(app, file)));
}
check('generated shared declarations are git-ignored', readFileSync(join(app, '.gitignore'), 'utf8').includes('src/purr.generated.d.ts'));
const again = spawnSync(process.execPath, [join(web, 'packages', 'create-purr', 'index.mjs'), app], { encoding: 'utf8' });
check('a folder with files in it is refused, saying what to do', again.status === 1 && again.stderr.includes('Pick a new folder'),
    again.stderr);

// vite build: the game first, then the page with its files, saying nothing that needs fixing: no chunk over Vite's limit
// (Three.js alone is ~610 kB), no plugin timings (the game's compile isn't the bundle's)
const warned = [];
const listening = createLogger('warn');
listening.warn = text => warned.push(text);
listening.error = text => warned.push(text);
await build({ ...quiet, logLevel: 'warn', customLogger: listening });
// But where its Invite button's rooms open: the starter has no project yet
const unlinked = /: this build has no PurrNet project\. Its rooms work on a temporary link/;
check('vite build of the starter warns only of its missing project', warned.length === 1 && unlinked.test(warned[0]), warned.join('\n'));
check('the game\'s title is the project\'s name', readFileSync(purrFile, 'utf8').includes('title = "app"'));
// Built again with nothing changed, as a new `npm run build` is: the lowering and purr web are the last build's
// (node_modules/.purr/build-distribution.json), and the module purr wrote is left as it was
const gameModule = join(app, 'src', 'game', 'game.js');
const writtenAt = statSync(gameModule).mtimeMs;
const againStart = performance.now();
await build(quiet);
const againMs = performance.now() - againStart;
check('a build of a project that didn\'t change runs no purr web', statSync(gameModule).mtimeMs === writtenAt);
console.log(`   the unchanged build took ${againMs.toFixed(0)} ms`);
// A method that changes the match, with no mark and no caller, is let be. One that uses the page too is an error at that line
const starter = readFileSync(gameFile, 'utf8');
writeFileSync(gameFile, starter.replace('    @simulate ', '    update() { this.speed += 1; }\n    @simulate '));
const uncalled = await build(quiet).then(() => null, error => error);
check('a build takes a method nothing calls', !uncalled, String(uncalled));
const mixed = starter.replace('    @simulate ', '    update() { this.speed += 1; document.title = ""; }\n    @simulate ');
const mixedLine = mixed.split(/\r?\n/).findIndex(line => line.includes('update()')) + 1;
writeFileSync(gameFile, mixed);
warned.length = 0;
const mixes = await build({ ...quiet, logLevel: 'warn', customLogger: listening }).then(() => false, () => true);
check('...and refuses one that changes the match and uses the page', mixes && warned.some(text =>
    new RegExp(`src/runner\\.ts:${mixedLine}:\\d+: error PTS0003: update uses document`).test(text)), warned.join('\n'));
writeFileSync(gameFile, starter);
await build(quiet);
const assets = readdirSync(join(app, 'dist', 'assets'));
check('vite build bundles the game\'s program', assets.some(name => name.endsWith('.wasm')), assets.join(', '));
check('...and purr.js', assets.some(name => /^purr-.*\.js$/.test(name)), assets.join(', '));
check('the module purr wrote is git\'s to leave alone', readFileSync(join(app, 'src', 'game', '.gitignore'), 'utf8').includes('*'));
const bundle = readdirSync(join(app, 'dist', 'assets')).filter(name => name.endsWith('.js'))
    .map(name => readFileSync(join(app, 'dist', 'assets', name), 'utf8')).join('\n');
check('the built page counts its matches, with no ID of who built it', /installation:\s*(""|``|'')/.test(bundle) && bundle.includes('/telemetry/event'));
check('the bundle has Runner\'s view', bundle.includes('stride'));
// The page names the game's files itself, so they come beside its scripts and not after them
const indexPage = readFileSync(join(app, 'dist', 'index.html'), 'utf8');
const ahead = [...indexPage.matchAll(/<link rel="preload"[^>]*>/g)].map(link => link[0]);
const named = name => ahead.filter(link => link.includes(`href="/assets/${name}"`));
const wasmName = assets.find(name => name.endsWith('.wasm')), runtimeName = assets.find(name => /^purr-.*\.js$/.test(name));
check('the page loads the game\'s program and purr.js ahead', ahead.length === 2
    && named(wasmName)[0]?.includes('as="fetch"') && named(wasmName)[0].includes('crossorigin') && named(runtimeName)[0]?.includes('as="script"'), ahead.join('\n'));
// A page that imports the game later (after a menu) leaves it till then; one in a folder, with a relative base, finds the files
const entryFile = join(app, 'src', 'later.ts'), indexFile = join(app, 'index.html'), index = readFileSync(indexFile, 'utf8');
writeFileSync(entryFile, 'document.addEventListener("click", () => { void import("./main.ts"); });\n');
writeFileSync(indexFile, index.replace('/src/main.ts', '/src/later.ts'));
mkdirSync(join(app, 'play'), { recursive: true });
writeFileSync(join(app, 'play', 'index.html'), index);
await build({ ...quiet, base: './', build: { outDir: 'dist-later', rollupOptions: { input: { index: indexFile, play: join(app, 'play', 'index.html') } } } });
writeFileSync(indexFile, index);
rmSync(entryFile);
rmSync(join(app, 'play'), { recursive: true });
check('...not one that imports the game later', !readFileSync(join(app, 'dist-later', 'index.html'), 'utf8').includes('rel="preload"'));
const inFolder = [...readFileSync(join(app, 'dist-later', 'play', 'index.html'), 'utf8').matchAll(/<link rel="preload"[^>]*href="([^"]*)"/g)].map(link => link[1]);
check('...and one in a folder names them from there', inFolder.length === 2 && inFolder.every(href => existsSync(join(app, 'dist-later', 'play', href))), inFolder.join(', '));
check('a shipped page shares no edits', !/purr:edits|purr-edits/.test(bundle));
const shipped = WebAssembly.Module.exports(new WebAssembly.Module(readFileSync(join(app, 'dist', 'assets', assets.find(name => name.endsWith('.wasm'))))));
check('the page can say the camera it draws with, and keep an input over a reload',
    ['purr_page_player_camera', 'purr_page_input_kept', 'purr_page_input_again'].every(name => shipped.some(e => e.name === name)));
check('...and nor does its program', shipped.some(e => e.name === 'purr_page_frame_info') && !shipped.some(e => /_(edits|carr)/.test(e.name)));
check('...and none of its simulated code', !bundle.includes('this.speed * Match.deltaTime') && !bundle.includes('Runner.joined += 1'));
// The built page, in a browser: its own index.html, and lines that say how it went
const reporter = `<script>
  const post = (path, body) => fetch(path, { method: 'POST', body });
  let over = false;
  const end = (code, line) => { if (over) return; over = true; post('/log', line).then(() => post('/result', String(code))); };
  addEventListener('error', e => end(1, 'FAILED: the page threw ' + (e.error && e.error.stack || e.message)));
  addEventListener('unhandledrejection', e => end(1, 'FAILED: the page threw ' + (e.reason && e.reason.stack || e.reason)));
  const wait = setInterval(() => {
    const hud = document.querySelector('#hud').textContent;
    if (!hud.startsWith('1 playing')) return;
    clearInterval(wait);
    const came = performance.getEntriesByType('resource').filter(r => /\\.wasm$|\\/purr-[^/]*\\.js$/.test(r.name));
    if (came.length !== 2 || came.some(r => r.initiatorType !== 'link')) end(1, 'FAILED: the game\\'s files came as ' + came.map(r => r.name + ' by ' + r.initiatorType).join(', '));
    else end(0, 'the page shows: ' + hud);
  }, 50);
</script>`;
const pageFile = join(web, 'tests', '.out', 'app-page.html');
writeFileSync(pageFile, readFileSync(join(app, 'dist', 'index.html'), 'utf8').replace('<head>', `<head>${reporter}`));
const shown = spawnSync(process.execPath, [join(web, '..', 'cmake', 'run_web_served_test.mjs'), browser, pageFile,
    join(web, 'tests', '.out', 'app-browser'), '--routes', join(web, 'tests', 'dist-routes.mjs'), '--seconds', '60'],
    { encoding: 'utf8', env: { ...process.env, PURR_TEST_DIST: join(app, 'dist') } });
check('the built page plays the game in a browser', shown.status === 0 && shown.stdout.includes('the page shows: 1 playing'),
    shown.stdout + shown.stderr);
console.log(`   ${shown.stdout.split('\n').find(line => line.includes('the page shows')).trim()}`);

const tsc = spawnSync(process.execPath, [join(web, 'node_modules', 'typescript', 'bin', 'tsc'), '-p', app], { encoding: 'utf8' });
check('tsc finds nothing wrong with the page', tsc.status === 0, tsc.stdout + tsc.stderr);

// A game with an error: vite build stops, saying where in the TypeScript
const good = readFileSync(gameFile, 'utf8');
const broken = good.replace('this.going = true;', 'this.going = true;\n        console.log("going");');
const brokenLine = broken.split(/\r?\n/).findIndex(line => line.includes('console.log')) + 1;
writeFileSync(gameFile, broken);
let refused = null;
try {
    await build(quiet);
} catch (error) {
    refused = String(error && error.message || error);
}
check('vite build stops on the game\'s error', refused !== null);
check('...saying its TypeScript\'s file and line', refused.includes(`src/runner.ts:${brokenLine}:9: error PTS0003`), refused);
check('...and what to do', refused.includes('Use it in View(() => ...).'), refused);

// The dev server: built on start, the error in the overlay, built again once it's fixed
writeFileSync(gameFile, good);
const devSaid = [];
const hearing = createLogger('warn');
hearing.warn = text => devSaid.push(text);
hearing.error = text => devSaid.push(text);
const server = await createServer({ ...quiet, logLevel: 'warn', customLogger: hearing, server: { port: 0, strictPort: false } });
const sent = [];
const send = server.ws.send.bind(server.ws);
server.ws.send = (payload, ...rest) => {
    sent.push(payload);
    return send(payload, ...rest);
};
// What a name of the profiler's page opens, and no editor here
let opened = '';
server.middlewares.stack.unshift({ route: '/__open-in-editor', handle: (req, res) => {
    opened = new URL(req.url, 'http://localhost').searchParams.get('file');
    res.end();
} });
await server.listen();
// `npm run share` leaves the token that manages the game's link beside dist, in the folder the server serves
const kept = ['.purrnet-web-game-dist.json', '.key.pem']; // ...and Vite's own list still counts
for (const name of kept) writeFileSync(join(app, name), '{ "secret": "TOKEN" }');
const site = server.resolvedUrls.local[0], drive = app.replaceAll('\\', '/');
for (const name of kept) {
    const leaked = [];
    for (const address of [name, `${name}?raw`, `${name}?import`, `${name}?url&inline`, `%2e${name.slice(1)}`, `@fs/${drive}/${name}`, `@fs/${drive}/${name}?raw`]) {
        const text = await fetch(site + address, { headers: { connection: 'close' } }).then(answer => answer.text());
        if (text.includes('TOKEN') || text.includes(Buffer.from('{ "secret": "TOKEN" }').toString('base64'))) leaked.push(address);
    }
    check(`the dev server doesn't serve ${name}`, !leaked.length, leaked.join(', '));
    rmSync(join(app, name));
}
const moduleFile = join(app, 'src', 'game', 'game.js');
const built = readFileSync(moduleFile, 'utf8');
const until = (what, ready) => eventually(what, ready, { seconds: 120 }).catch(error => check(what, false, error.message));
writeFileSync(gameFile, broken);
await until('the overlay is sent the error', () => sent.some(p => p && p.type === 'error'));
const error = sent.find(p => p && p.type === 'error').err;
check('the overlay\'s error is at the TypeScript\'s file and line', error.loc && error.loc.file === gameFile.replace(/\\/g, '/')
    && error.loc.line === brokenLine, JSON.stringify(error.loc));
writeFileSync(gameFile, good.replace('    speed = 5;', '    speed = 6;'));
// Its program changed, so game.js names another file: the page reloads on it, as Vite sees game.js change
await until('the fixed game built again', () => readFileSync(moduleFile, 'utf8') !== built);
// The schedule, in the TypeScript's names, each with where it opens; and a runner that changes another's list, which
// keeps its method on one thread: a warning at the line, not said again as the line moves
const schedule = () => fetch(site + '@purrnet/vite/schedule', { headers: { connection: 'close' } }).then(answer => answer.text());
const opens = (page, name) => [...page.matchAll(/<a [^>]*data-at="([^"]+)"[^>]*>([^<]+)<\/a>/g)].filter(link => link[2] === name).map(link => link[1]);
const here = gameFile.replace(/\\/g, '/').toLowerCase();
const lineOf = (text, part) => text.split(/\r?\n/).findIndex(line => line.includes(part)) + 1;
let page = await schedule();
check('the dev server shows the schedule, a method open at its line', opens(page, 'Runner.run').some(at =>
    at.toLowerCase().startsWith(`${here}:${lineOf(readFileSync(gameFile, 'utf8'), '@simulate run(')}:`)), page);
check('...with no name or line of the Purr', !/Runner_|game\.purr/.test(page), page);
const kept1 = good.replace('    @simulate ', `    rival: Runner | null = null;
    bumps: i32[] = [];
    @simulate bump() {
        if (this.rival !== null) this.rival.bumps.push(1);
    }

    @simulate `);
const hints = () => devSaid.filter(text => text.includes('PTS0081'));
writeFileSync(gameFile, kept1);
await until('a line that keeps a method on one thread is warned of', () => hints().length > 0);
check('...at its line, by its method', hints()[0].includes(`src/runner.ts:${lineOf(kept1, 'rival.bumps')}:`) && hints()[0].includes('Runner.bump'),
    hints().join('\n'));
page = await schedule();
check('...and marked in the schedule', opens(page, `runner.ts:${lineOf(kept1, 'rival.bumps')}`).length > 0 && page.includes('&lt;- hint: '), page);
const moved = `// A comment more\n${kept1}`;
writeFileSync(gameFile, moved);
await new Promise(next => setTimeout(next, 200)); // The watcher's: the page asks for a build of its own too
page = await schedule();
check('a comment above moves the schedule with it', opens(page, `runner.ts:${lineOf(moved, 'rival.bumps')}`).length > 0, page);
check('...and says the warning no second time', hints().length === 1, hints().join('\n'));
writeFileSync(gameFile, moved.replace('.push(1)', '.push("one")'));
await new Promise(next => setTimeout(next, 200));
page = await schedule();
check('a game that doesn\'t build says why instead', page.includes('src/runner.ts:') && !page.includes('data-at='), page);
const before = readFileSync(moduleFile, 'utf8');
writeFileSync(gameFile, good.replace('    speed = 5;', '    speed = 6;'));
await until('the game is as it was', () => readFileSync(moduleFile, 'utf8') !== before && readFileSync(purrFile, 'utf8').includes('float speed = 6.0;')
    && !readFileSync(purrFile, 'utf8').includes('bumps'));
// Where the match's time goes, in one browser, of the match another plays: the engine's sentences and rows, each opening at
// its line of the TypeScript
const profiler = await openPage(browser, join(web, 'tests', '.out'), 'app-profiler');
const player = await openPage(browser, join(web, 'tests', '.out'), 'app-player');
const says = (what, expression) => profiler.until(what, expression).catch(error => check(what, false, error.message));
const cells = name => `[...document.querySelectorAll('tbody tr')].find(row => row.dataset.name === '${name}')`;
await profiler.go(`${site}@purrnet/vite/profiler`);
await says('the profiler says when no page plays the game', "document.querySelector('#says')?.textContent.startsWith('No page plays the game')");
await player.go(site);
await says("the profiler has a method of the match another page plays, and what it took", `${cells('Runner.run')}?.cells.length === 6 && +${cells('Runner.run')}.cells[1].textContent >= 0`);
const runLine = () => lineOf(readFileSync(gameFile, 'utf8'), '@simulate run(');
await says('...at its line', `${cells('Runner.run')}.cells[0].textContent.endsWith('src/runner.ts:${runLine()}')`);
const summary = await profiler.read("document.querySelector('#summary').textContent");
check("...under the engine's sentences and bars", / a tick/.test(summary) && await profiler.read("document.querySelectorAll('#bars i').length > 0 && document.querySelector('#highest').textContent !== ''"), summary);
console.log(`   ${summary}`);
const link = 'tbody tr[data-name="Runner.run"] a';
const opensAt = async what => { // Vite loads every page again for some edits, and once it has seen what the game imports: maybe as this clicks
    // A click the page heard is waited for however long its answer takes: a second one's would be the next step's. One that
    // missed its row, or whose page was loaded again, is made again
    for (const end = Date.now() + 300000; !opened && Date.now() < end;) {
        await says('...with its name a link', `document.querySelector('${link}')`);
        const heard = await profiler.read(`(addEventListener('click', event => { window.heard = !!event.target.closest('${link}'); }, { once: true, capture: true }), window.heard = false, true)`)
            .then(() => profiler.click(link)).then(() => true, () => false);
        while (heard && !opened && Date.now() < end && await profiler.read('window.heard === true').catch(() => false)) await new Promise(next => setTimeout(next, 100));
        if (!opened) await new Promise(next => setTimeout(next, 200));
    }
    check(what, opened.toLowerCase().includes(`${here}:${runLine()}:`), opened);
    opened = '';
};
await opensAt('...which opens the editor there');
writeFileSync(gameFile, `// A comment more\n${readFileSync(gameFile, 'utf8')}`);
await new Promise(next => setTimeout(next, 200)); // The watcher's: the page asks for a build of its own too
await opensAt('...at the line it is at now, after an edit that builds no other program');
// The build of an edit takes the match over: it is timed too, and the lines are the new ones
writeFileSync(gameFile, `// And another\n${readFileSync(gameFile, 'utf8').replace('    speed = 6;', '    speed = 7;')}`);
await says("an edit's build is timed too, its lines the new ones", `document.querySelector('#state').textContent === '' && ${cells('Runner.run')}?.cells[0].textContent.endsWith('src/runner.ts:${runLine()}')`);
await profiler.click('#record');
await says('Record off holds the numbers', "document.querySelector('#state').textContent === 'Record is off'");
// One it asked before the click may come after it. Quiet as long as six of them is what one that goes on asking never is
let asked = sent.length, still = Date.now();
await until('...and asks no page for more', () => {
    if (sent.slice(asked).includes('purr:profile')) asked = sent.length, still = Date.now();
    return Date.now() - still > 1500;
});
writeFileSync(gameFile, good.replace('    speed = 5;', '    speed = 6;'));
await until('the game is as it was, again', () => readFileSync(purrFile, 'utf8').includes('float speed = 6.0;'));
check('neither page throws', !profiler.said.length && !player.said.length, [...profiler.said, ...player.said].join('\n'));
// A page's failure is that page's: the other one plays on with nothing over it. One loaded again while its game still
// comes down stops coming down, which is no failure
let held = 0, holds = true;
server.middlewares.stack.unshift({ route: '', handle: (req, res, next) => {
    if (!holds || !/\.wasm(\?|$)/.test(req.url)) return next();
    held++;
    res.writeHead(200, { 'Content-Type': 'application/wasm', 'Cross-Origin-Resource-Policy': 'same-origin' });
    res.write(Buffer.from([0, 0x61, 0x73, 0x6d, 1, 0, 0, 0]));
} });
const covered = "document.querySelectorAll('vite-error-overlay').length";
devSaid.length = 0;
await profiler.go(site);
await until('a page whose game is still coming down', () => held > 0);
await new Promise(next => setTimeout(next, 500));
holds = false;
await profiler.read('location.reload()');
await says('...plays once it is loaded again', "document.readyState === 'complete' && document.querySelector('canvas')");
await new Promise(next => setTimeout(next, 1500));
check('...and nothing failed', !devSaid.some(text => text.includes('PWB0005')) && await profiler.read(covered) === 0 && await player.read(covered) === 0, devSaid.join('\n'));
// ...nor where its game begins to come down as the page already goes: an edit loads a page again as it gives it its game
let turn = 'waits', modules = 0;
server.middlewares.stack.unshift({ route: '', handle: (req, res, next) => {
    if (turn === 'waits' && /\/purr-[0-9a-f]+\.js(\?|$)/.test(req.url)) { // Until the page is asked to go
        modules++;
        void eventually('the page to go', () => turn !== 'waits').then(() => setTimeout(next, 100), next);
    } else if (turn === 'goes' && req.headers['sec-fetch-dest'] === 'document') { // ...which it does once its game comes down
        void eventually('its game to come down', () => held > 0).then(() => { turn = 'gone', holds = false; setTimeout(next, 300); }, next);
    } else next();
} });
devSaid.length = held = 0, holds = true;
await profiler.go(site);
await until('a page with no game yet', () => modules > 0);
turn = 'goes';
await profiler.read('location.reload()');
await until('the page to be loaded again as its game came down', () => turn === 'gone');
await says('...plays once it is loaded again, as its game began to come down', "document.readyState === 'complete' && document.querySelector('canvas')");
await new Promise(next => setTimeout(next, 2500));
check('...and that is no failure', !devSaid.some(text => text.includes('PWB0005')) && await profiler.read(covered) === 0, devSaid.join('\n'));
await profiler.read("dispatchEvent(new CustomEvent('purr:failure', { detail: new Error('PWB0005: on purpose') }))");
await says('the page whose game fails shows it', `${covered} === 1`);
await new Promise(next => setTimeout(next, 500));
check('...and no other page', await player.read(covered) === 0);
await Promise.all([profiler.close(), player.close()]);
// The game's program failing on the page (PWB0005, which @purrnet/cheetah says as a `purr:failure` event): the
// page's script for it, which Vite gives its hot context, sends it, and the overlay shows it at the game's line
const html = await server.transformIndexHtml('/index.html', readFileSync(join(app, 'index.html'), 'utf8'));
check('the dev server\'s page hears the game\'s failures', html.includes('/@purrnet/vite/failures.js'), html);
const client = await server.transformRequest('/@purrnet/vite/failures.js');
check('...and sends them to the server', client && client.code.includes('purr:failure') && client.code.includes('createHotContext'),
    client && client.code);
const socket = new WebSocket(`ws://localhost:${server.httpServer.address().port}/?token=${server.config.webSocketToken}`, 'vite-hmr');
await new Promise((open, refuse) => { socket.onopen = open; socket.onerror = refuse; });
// The program reports the line of the Purr the TypeScript became: the overlay says the TypeScript's
const purrLine = readFileSync(purrFile, 'utf8').split(/\r?\n/).findIndex(line => line.includes('float speed = 6.0;')) + 1;
const failedLine = readFileSync(gameFile, 'utf8').split(/\r?\n/).findIndex(line => line.includes('    speed = 6;')) + 1;
// (the map has a line for each place that differs from the one before it)
const mapped = readFileSync(`${purrFile}.map`, 'utf8').split(/\r?\n/).map(line => line.split('\t'))
    .filter(([at]) => Number(at) > 0 && Number(at) <= purrLine).at(-1) ?? [];
check('the map says which TypeScript a line of the Purr is', String(mapped[1]).endsWith('/src/runner.ts') && Number(mapped[2]) === failedLine,
    `${purrLine} is ${mapped.join(' ')}, not line ${failedLine}`);
const answers = [];
socket.onmessage = ({ data }) => answers.push(JSON.parse(data));
socket.send(JSON.stringify({ type: 'custom', event: 'purr:failure',
    data: { message: 'PWB0005: the game\'s program failed: on purpose', at: { file: purrFile, line: purrLine, column: 0 } } }));
await until('the overlay is sent the program\'s failure', () => answers.some(p => p && p.type === 'error'));
const failed = answers.find(p => p && p.type === 'error').err;
check('...with what it said, at the TypeScript\'s file and line', failed.message.includes('on purpose') && failed.loc
    && failed.loc.file === gameFile.replace(/\\/g, '/') && failed.loc.line === failedLine, JSON.stringify(failed));
check('...showing the line', new RegExp(`> +${failedLine} \\|`).test(failed.frame) && failed.frame.includes('speed'), failed.frame);
socket.close();
await server.close();
writeFileSync(gameFile, good);
console.log('passed');
