// Plays web/demos/pixi, the game drawn with PixiJS, in headless Chrome or Edge: the dev server builds it as a developer's
// does, with a few lines added to its page (play, below) that throw a ball at a crate with the mouse, hold every model to
// where the match has its entity, and press Reset. No Three.js may be in what the page loads.
//
//   node web/tests/pixi.mjs --purr <an installed purr> [--browser <chrome or edge>] [--screenshot <file.png>]

import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';
import { resolveBrowser } from './browser.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const option = name => (args.includes(name) ? args[args.indexOf(name) + 1] : undefined);
const purrExe = option('--purr');
const browser = resolveBrowser(option('--browser'));
if (!purrExe) {
    console.log('pixi test: --purr names an installed purr (bin/purr of an installation)');
    process.exit(2);
}
if (!browser) {
    console.log('SKIPPED: no Chrome or Edge found. Set PURR_BROWSER to run web tests.');
    process.exit(0);
}
process.env.PURR_HIDDEN = '1';
const { createServer } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);
const { default: purr } = await import(new URL('../packages/vite/dist/index.js', import.meta.url).href);

/** Added to main.ts, whose names it uses. */
async function play() {
    const say = result => fetch('/result', { method: 'POST', body: JSON.stringify(result) });
    window.addEventListener('error', event => say({ error: String(event.error?.stack ?? event.message) }));
    window.addEventListener('unhandledrejection', event => say({ error: String(event.reason?.stack ?? event.reason) }));
    const until = async (what, test) => {
        for (const end = Date.now() + 20000; !test();) {
            if (Date.now() > end) throw Error(`never: ${what} (score ${PlayerState.score}, ${sim.entities(Crate).length} crates, ` +
                `${sim.entities(Ball).length} balls, ${JSON.stringify(sim.status)})`);
            await new Promise(requestAnimationFrame);
        }
    };
    try {
        await until('the level and the player', () => sim.entities(Crate).length === 9 && sim.entities(Player).length === 1);
        const drawn = entity => sim.modelOf(entity).toGlobal({ x: 0, y: 0 });
        const mouse = (type, at) => app.canvas.dispatchEvent(new MouseEvent(type, { clientX: at.x, clientY: at.y, button: 0,
            buttons: type === 'mousedown' ? 1 : 0, bubbles: true }));
        // Throws at the top crate, where it's drawn: it's hit only if the pointer, the camera and the models agree
        let hits = 0;
        const shown = page.hit;
        page.hit = at => { hits++; shown(at); };
        const top = sim.entities(Crate).reduce((a, b) => (a.position.y > b.position.y ? a : b));
        const before = { ...top.position };
        await until('a ball', () => {
            const at = drawn(top);
            mouse('mousemove', at);
            mouse('mousedown', at);
            return sim.entities(Ball).length > 0;
        });
        mouse('mouseup', drawn(top));
        const ball = sim.entities(Ball)[0], me = sim.entities(Player)[0];
        const from = { ...me.position }, aim = Math.atan2(before.y - from.y, before.x - from.x);
        const flown = Math.atan2(ball.position.y - from.y, ball.position.x - from.x);
        if (Math.abs(aim - flown) > 0.15) throw Error(`the ball flies at ${flown}, and the pointer is at ${aim}`);
        await until('a crate is hit', () => PlayerState.score > 0 && hits > 0);
        // Every model is where the match has its entity, turned as it is
        const px = UNIT * scene.scale.x;
        let checked = 0, turned = 0;
        for (const kind of [Ground, Wall, Crate, Ball, Player]) {
            for (const entity of sim.entities(kind)) {
                const at = drawn(entity), p = entity.position, q = entity.rotation;
                const x = scene.position.x + p.x * px, y = scene.position.y - p.y * px;
                if (Math.hypot(at.x - x, at.y - y) > 0.1) throw Error(`a model is drawn at ${at.x}, ${at.y} and belongs at ${x}, ${y}`);
                const turn = sim.modelOf(entity).rotation + 2 * Math.atan2(q.z, q.w);
                if (Math.abs(Math.sin(turn)) > 1e-3) throw Error(`a model is turned ${turn} from its entity`);
                if (Math.abs(q.z) > 1e-3) turned++;
                checked++;
            }
        }
        if (scene.children.length - bursts.length !== checked) throw Error(`${scene.children.length} children for ${checked} entities`);
        const faded = sim.entities(Crate).filter(crate => sim.modelOf(crate).alpha < 1).length;
        if (!faded) throw Error('no crate was made paler by its @view');
        await say({ ready: true }); // Answered once the picture is taken
        document.querySelector('#reset').click();
        await until('Reset', () => PlayerState.score === 0 && sim.entities(Crate).length === 9 && sim.entities(Crate).every(c => c.alive && sim.modelOf(c).alpha === 1));
        const three = performance.getEntriesByType('resource').map(entry => entry.name).filter(name => /[/_]three[./_]/.test(name));
        await say({ done: true, checked, turned, faded, hits, three });
    } catch (error) {
        await say({ error: String(error.stack ?? error) });
    }
}

const base = join(web, 'tests', '.out');
mkdirSync(base, { recursive: true });
const folder = mkdtempSync(join(base, 'pixi-'));
const root = join(web, 'demos', 'pixi');
// What the plugin writes beside the project. A developer's own copy of the demo keeps what it had
const written = [join(root, 'node_modules', '.purr'), join(root, 'node_modules'), join(root, 'src', 'game')].filter(path => !existsSync(path));
let dev = null, child = null, timer, settle;
const result = new Promise(done => { settle = done; });

/** --screenshot: the page as Chrome draws it, asked through its own protocol on loopback. */
async function picture(file) {
    const active = join(folder, 'profile', 'DevToolsActivePort');
    for (const end = Date.now() + 10000; !existsSync(active);) {
        if (Date.now() > end) throw Error('Chrome never said its DevTools port');
        await delay(50);
    }
    const port = readFileSync(active, 'utf8').split('\n')[0].trim();
    const tabs = await (await fetch(`http://127.0.0.1:${port}/json`)).json();
    const socket = new WebSocket(tabs.find(tab => tab.url === dev.resolvedUrls.local[0]).webSocketDebuggerUrl);
    await once(socket, 'open');
    socket.send(JSON.stringify({ id: 1, method: 'Page.captureScreenshot', params: { format: 'png' } }));
    const [{ data }] = await once(socket, 'message');
    writeFileSync(file, Buffer.from(JSON.parse(data).result.data, 'base64'));
    socket.close();
}

let failed = '';
try {
    dev = await createServer({
        configFile: false, root, cacheDir: join(folder, '.vite'), logLevel: 'error', server: { host: '127.0.0.1', port: 0 },
        plugins: [{
            name: 'play', enforce: 'post',
            configureServer(server) {
                server.middlewares.use('/result', (request, response) => {
                    let body = '';
                    request.on('data', chunk => { body += chunk; });
                    request.on('end', async () => {
                        const said = JSON.parse(body);
                        try {
                            if (!said.ready) settle(said);
                            else if (option('--screenshot')) await picture(option('--screenshot'));
                        } catch (error) {
                            settle({ error: String(error) });
                        }
                        response.end();
                    });
                });
            },
            transform: (code, id) => (/pixi[\\/]src[\\/]main\.ts$/.test(id.split('?')[0]) ? `${code}\n;(${play})();` : null),
        }, purr({ title: 'PurrNet Pixi Crates', maxPlayers: 4, purr: resolve(purrExe) })],
    });
    dev.config.logger.error = text => settle({ error: text });
    dev.config.logger.warn = text => settle({ error: `a warning: ${text}` });
    await dev.listen();
    timer = setTimeout(() => settle({ error: 'nothing from the page for two minutes' }), 120000);
    child = spawn(browser, ['--headless', '--mute-audio', '--no-first-run', '--no-default-browser-check', '--disable-extensions',
        '--enable-unsafe-swiftshader', '--window-size=1280,760', ...(option('--screenshot') ? ['--remote-debugging-port=0'] : []),
        `--user-data-dir=${join(folder, 'profile')}`, dev.resolvedUrls.local[0]], { windowsHide: true, stdio: 'ignore' });
    const said = await result;
    if (said.error) failed = said.error;
    else if (said.three.length) failed = `the page loads Three.js: ${said.three}`;
    else console.log(`pixi: ${said.checked} models where the match has them (${said.turned} turned), ${said.hits} hits aimed with the ` +
        `mouse, ${said.faded} crates changed by @view, Reset, and no Three.js on the page`);
} catch (error) {
    failed = String(error.stack ?? error);
} finally {
    clearTimeout(timer);
    if (child && child.exitCode === null) { child.kill(); await once(child, 'exit'); }
    await dev?.close();
    for (const made of [folder, ...written]) rmSync(made, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
if (failed) {
    console.log(`FAILED: ${failed}`);
    process.exit(1);
}
