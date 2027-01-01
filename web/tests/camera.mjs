// Two machines on one relay of their own, aiming with the pointer through the camera each draws with: `npx purr-relay`
// (packages/vite/bin/purr-relay.mjs) on loopback, no internet relay, and two headless browsers, one machine each, that
// meet through it and play tests/camera's twinstick game. Each has its own Three.js camera and its pointer at a pixel
// of its own; `devices.camera.pointerRay()`, `.screenToWorld(...)`, `ray.pointAtHeight(y)` and `devices.screen` in its
// input's sample are worked out on its own machine and sent as its input. Two rounds, two new machines each:
// - `three`: @purrnet/three's Simulation. The host's camera is the one its scene is drawn with; the guest names one
//   (`{ scene, camera }`) and draws with another, and the named one is asked.
// - `own`: a renderer of the page's own with @purrnet/cheetah's Simulation. The host names its camera as it loads
//   (`{ canvas, camera }`), the guest after (`sim.camera(camera)`), and then switches to a camera that looks up, so its
//   pointer's ray never reaches the ground: pointAtHeight(0) is null on both machines.
// A round passes once both machines hold each player's Shooter to what Three.js says the camera that player aims with
// answers for their pointer (the ray from the near plane, the ground under it and the height of 100 ahead of it or
// none, the middle of the screen 10 ahead, the screen's size), agree on every number of both, and each Shooter faces
// the ground under its player's pointer (the twinstick case, with no command sending the screen's size). Each Shooter
// keeps its player's PlayerCamera.of too, the camera every input carries, held to the camera that player aims with,
// and what its sample read of that camera by Three.js's names (devices.camera.position, .quaternion, .fov,
// .getWorldDirection()).
// The guest's machine predicts the Hunter that hunts its player, and the Lamps above its camera (@shouldPredict): those it
// shows some ticks ahead of the others, which are as the host last confirmed them. The host runs every tick itself, and
// shows them all alike.
//
//   node web/tests/camera.mjs --purr <an installed purr> [--browser <chrome or edge>]

import { mkdirSync, mkdtempSync, rmSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { setTimeout as delay } from 'node:timers/promises';
import { fileURLToPath } from 'node:url';
import assert from 'node:assert/strict';
import { isDeepStrictEqual } from 'node:util';
import { posted, start, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser, showPage } from './browser.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const option = name => (args.includes(name) ? args[args.indexOf(name) + 1] : undefined);
const purrExe = option('--purr');
const browser = resolveBrowser(option('--browser'));
if (!purrExe) {
    console.log('camera test: --purr names an installed purr (bin/purr of an installation)');
    process.exit(2);
}
if (!browser) {
    console.log('SKIPPED: no Chrome or Edge found. Set PURR_BROWSER to run web tests.');
    process.exit(0);
}
process.env.PURR_HIDDEN = '1';
const { createServer } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);
const { default: purr } = await import(new URL('../packages/vite/dist/index.js', import.meta.url).href);

const base = join(web, 'tests', '.out');
mkdirSync(base, { recursive: true });
const folder = mkdtempSync(join(base, 'camera-'));
let pages = {}, browsers = [], sky = false, round = '', finish = '';
const failures = [];
let relay = null, dev = null;

/** `npx purr-relay` as an installed package runs it: its bin, by this Node, on any free port. */
async function startRelay() {
    const program = start(process.execPath, [join(web, 'packages', 'vite', 'bin', 'purr-relay.mjs')], { what: 'purr-relay', seconds: 1800, env: { PORT: '0' } });
    await program.says('\n', 60);
    const first = program.out.split(/\r?\n/)[0];
    assert.match(first, /^ws:\/\/127\.0\.0\.1:\d+$/, 'purr-relay says its address first, on a line of its own');
    return { url: first, stop: program.stop };
}

async function receive(req, res) {
    const result = JSON.parse(await posted(req));
    if (result.error) failures.push(result.error);
    else if (result.page === round) pages[result.machine] = result; // not a closing machine's of the round before
    // The guest's answer: switch to the camera that looks at the sky, once the test says so
    if (finish === 'leave' && result.machine === 'host') res.end('leave');
    else if (finish === 'cancel' && result.machine === 'guest') res.end('cancel');
    else res.end(sky && result.machine === 'guest' ? 'sky' : '');
}

function launch(round, machine, query) {
    const url = `${dev.resolvedUrls.local[0]}?page=${round}&machine=${machine}&relay=${encodeURIComponent(relay.url)}${query}`;
    browsers.push(showPage(browser, join(folder, `${round}-${machine}-profile`), url, ['--enable-unsafe-swiftshader']));
}

const sees = () => JSON.stringify({ failures, pages }, null, 1);
const until = (what, test) => eventually(what, test, { seconds: 120, sees, wrong: () => failures.length && sees() });

/** Which of a machine's Hunters and Lamps are ahead of the others, by the tick each shows. */
function ahead({ player, hunters, lamps }) {
    const shown = [...hunters.map(h => [h.hunts === player ? 'my hunter' : 'their hunter', h.tick]), ...lamps.map(l => [`lamp ${l.height}`, l.tick])];
    const last = Math.min(...shown.map(([, tick]) => tick));
    return shown.filter(([, tick]) => tick > last).map(([what]) => what).sort();
}

const near = (a, b, tolerance, what) => a.forEach((x, i) => assert.ok(Math.abs(x - b[i]) <= tolerance,
    `${what}: ${JSON.stringify(a)} where Three.js says ${JSON.stringify(b)}`));

/** Both machines hold each player's Shooter to what Three.js says of the camera that player aims with. */
function check(round) {
    const { host, guest } = pages;
    assert.notEqual(host.player, guest.player, `${round}: two players`);
    const byPlayer = page => Object.fromEntries(page.shooters.map(s => [s.who, s]));
    assert.deepEqual(byPlayer(host), byPlayer(guest), `${round}: both machines have the same numbers for every Shooter`);
    for (const machine of [host, guest]) {
        const expected = machine.expected;
        for (const seen of [host, guest]) {
            const shooter = byPlayer(seen)[machine.player];
            const what = `${round}: ${machine.machine}'s Shooter on the ${seen.machine}'s machine`;
            near(shooter.origin, expected.origin, 1e-3, `${what}: the ray's origin`);
            near(shooter.direction, expected.direction, 1e-4, `${what}: the ray's direction`);
            assert.equal(shooter.hits, expected.hits, `${what}: whether the ray reaches the ground (pointAtHeight's null)`);
            near(shooter.aim, expected.aim, 1e-2, `${what}: the ground under the pointer, or none`);
            near(shooter.above, expected.above, 5e-2, `${what}: the height of 100 ahead of the ray, or none`);
            near(shooter.ahead, expected.ahead, 1e-3, `${what}: the middle of the screen, 10 ahead`);
            assert.deepEqual([shooter.width, shooter.height], [640, 480], `${what}: the screen`);
            // The camera every input carries, read back by PlayerCamera.of: a tenth of a millimetre, 1/16777216 of a
            // turn (Three.js's Euler 'YXZ' put together again as Y * X * Z), the lens to its rounding
            near(shooter.eye, expected.eye, 1e-4, `${what}: PlayerCamera.of's position`);
            const sign = Math.sign(shooter.turn.reduce((sum, x, i) => sum + x * expected.turn[i], 0)) || 1;
            near(shooter.turn.map(x => x * sign), expected.turn, 1e-5, `${what}: PlayerCamera.of's quaternion`);
            near([shooter.fov, shooter.aspect, shooter.near, shooter.far], [expected.fov, expected.aspect, expected.near, expected.far],
                 1e-3, `${what}: PlayerCamera.of's fov, aspect, near and far`);
            assert.equal(shooter.flat, false, `${what}: PlayerCamera.of's orthographic`);
            // The same camera as its sample read it, by Three.js's names (devices.camera.position, .quaternion, .fov,
            // .getWorldDirection()), sent as the input's own fields
            near(shooter.seenEye, expected.eye, 1e-4, `${what}: devices.camera.position`);
            const seenSign = Math.sign(shooter.seenTurn.reduce((sum, x, i) => sum + x * expected.turn[i], 0)) || 1;
            near(shooter.seenTurn.map(x => x * seenSign), expected.turn, 1e-5, `${what}: devices.camera.quaternion`);
            near([shooter.seenFov], [expected.fov], 1e-3, `${what}: devices.camera.fov`);
            near(shooter.seenLook, expected.look, 1e-4, `${what}: devices.camera.getWorldDirection()`);
            if (!expected.hits) continue;
            const toward = [expected.aim[0] - shooter.position[0], 0, expected.aim[2] - shooter.position[2]];
            const length = Math.hypot(...toward);
            near(shooter.facing, toward.map(x => x / length), 1e-3, `${what} faces the ground under its player's pointer`);
        }
    }
}

try {
    relay = await startRelay();
    dev = await createServer({
        configFile: false, root: join(web, 'tests', 'camera'), cacheDir: join(folder, '.vite'), logLevel: 'silent',
        server: { host: '127.0.0.1', port: 0 },
        plugins: [{ name: 'results', enforce: 'pre', configureServer(server) { server.middlewares.use('/result', receive); } },
            purr({ title: 'camera', maxPlayers: 2, purr: resolve(purrExe) })],
    });
    const { error } = dev.config.logger;
    dev.config.logger.error = (text, options) => { failures.push(text); error(text, options); };
    await dev.listen();
    for (round of ['three', 'own']) {
        pages = {};
        sky = false;
        finish = '';
        launch(round, 'host', '');
        await until(`${round}: the host opens a room on the relay`, () => pages.host?.room);
        launch(round, 'guest', `&${round === 'three' ? 'invite' : 'join'}=${pages.host.room}`);
        const settled = () => ['host', 'guest'].every(m => pages[m]?.state === 'connected' && pages[m].shooters.length === 2
            && pages[m].owned.length === 1 && pages[m].owned[0] === pages[m].player
            && pages[m].shooters.every(s => s.width === 640));
        await until(`${round}: both machines are in the match, each with both Shooters aimed`, settled);
        // Inputs come late to the other machine: what both say once nothing changes
        await delay(1500);
        check(round);
        await until(`${round}: the guest predicts its own Hunter and the Lamp above its camera, and nothing else`,
            () => isDeepStrictEqual(ahead(pages.guest), ['lamp 15', 'my hunter']));
        assert.deepEqual(ahead(pages.host), [], `${round}: the host shows every one at the same tick`);
        if (round === 'own') {
            // The guest switches to the camera that looks at the sky: its ground is none, on both machines
            sky = true;
            const guestOf = page => page?.shooters.find(s => s.who === pages.guest.player);
            await until('own: the guest switched cameras, and both machines have its pointer at the sky', () => pages.guest.switched
                && ['host', 'guest'].every(m => guestOf(pages[m]) && !guestOf(pages[m]).hits));
            await delay(1500);
            check('own, after the guest switched to the sky');
            assert.equal(pages.guest.expected.hits, false, "the sky camera's ray never reaches the ground");
            await until('own: the camera the guest switched to is below both Lamps', () => isDeepStrictEqual(ahead(pages.guest), ['lamp 15', 'lamp 5', 'my hunter']));
        }
        assert.equal(pages.guest.sockets, 1, `${round}: one guest signaling socket`);
        assert.equal(pages.guest.earlyCloses, 0);
        if (round === 'three') {
            finish = 'leave';
            await until('guest hears the host leave', () => pages.guest.departure);
            assert.equal(pages.guest.departure, 'The host left.');
            finish = 'cancel';
            await until('cancelled guest socket closes', () => pages.guest.cancelled);
            assert.equal(pages.guest.earlyCloses, 0);
        }
        await Promise.all(browsers.map(b => b.stop()));
        browsers = [];
    }
    console.log(`camera: two machines met through purr-relay (${relay.url}) with no internet relay, twice: with ` +
        "@purrnet/three's camera heard as drawn and one named over it, and with a renderer of the page's own naming its " +
        "camera as it loads and with sim.camera (switched mid-run); each player's pointer ray, ground point (null at the " +
        "sky), screenToWorld and screen are the camera they aim with, the same on both machines, and each Shooter faces " +
        "the ground under its player's pointer; the guest predicts the Hunter and the Lamps its @shouldPredict methods say, alone");
} finally {
    await Promise.all(browsers.map(b => b.stop()));
    await dev?.close();
    await relay?.stop();
    rmSync(folder, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
    // What the plugin wrote beside the project (node_modules/.purr)
    rmSync(join(web, 'tests', 'camera', 'node_modules'), { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
