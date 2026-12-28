// npm create purr's projects for renderers other than Three.js (`--renderer pixi` and the rest), built with
// @purrnet/vite: create-purr writes each into tests/.out/app-<renderer>, `vite build` builds it saying nothing, the built
// page plays in headless Chrome or Edge with a few lines added that click, and tsc checks it. No Three.js may be in the
// project or its bundle. What every project has (errors in the overlay, builds of nothing new) is app.mjs's.
//
//   node web/tests/app_renderers.mjs --purr <an installed purr> [--browser <chrome or edge>] [--renderer <only this one>] [--oldest]
//
// --oldest: with the oldest version of each that our packages take (tests/oldest/package.json), and without what's the same.

import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { resolveBrowser } from './browser.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const option = name => (args.includes(name) ? args[args.indexOf(name) + 1] : undefined);
if (!option('--purr')) {
    console.log('app_renderers test: --purr names an installed purr (bin/purr of an installation)');
    process.exit(2);
}
const browser = resolveBrowser(option('--browser'));
process.env.PURR_COMMAND = resolve(option('--purr'));
process.env.PURR_HIDDEN = '1';
const { build, createLogger, createServer } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);
function check(what, ok, detail = '') {
    if (!ok) {
        console.log(`FAILED: ${what}${detail ? `: ${detail}` : ''}`);
        process.exit(1);
    }
    console.log(`ok: ${what}`);
}

/** Each renderer's package on npm, and in the page, how a click that was the match's shows: in 2D a crate, in 3D a walk. */
const crate = "hud.includes(' 1 crate ')", walked = 'walked()';
const renderers = {
    pixi: { npm: 'pixi.js', clicked: crate },
    phaser: { npm: 'phaser', clicked: crate },
    r3f: { npm: '@react-three/fiber', clicked: walked, main: 'src/App.tsx', three: true },
    babylon: { npm: '@babylonjs/core', clicked: walked },
    pixi3d: { npm: '@pixi/3d', clicked: walked, only: true }, // The one version there is (tests/oldest.mjs)
};

const oldest = args.includes('--oldest'), oldestAt = join(web, 'tests', 'oldest');
const out = join(oldest ? oldestAt : join(web, 'tests'), '.out'); // Where a project finds the renderers beside it
mkdirSync(out, { recursive: true });
/** Our packages are web/'s, so what they and the project share is named: one copy, the oldest. */
const shared = oldest ? Object.keys(JSON.parse(readFileSync(join(oldestAt, 'package.json'), 'utf8')).devDependencies).filter(name => !name.startsWith('@types/')) : [];
const resolved = oldest ? { resolve: { dedupe: shared } } : {};
const create = (...given) => spawnSync(process.execPath, [join(web, 'packages', 'create-purr', 'index.mjs'), ...given], { encoding: 'utf8' });
const nowhere = join(out, 'app-refused');
rmSync(nowhere, { recursive: true, force: true });
const unknown = create(nowhere, '--renderer', 'canvas');
check('a renderer with no template is refused, naming those there are', unknown.status === 1 && !existsSync(nowhere)
    && ['three', 'canvas', ...Object.keys(renderers)].every(name => unknown.stderr.includes(name)), unknown.stderr);
const none = create(nowhere, '--renderer');
check('...and so is none', none.status === 1 && !existsSync(nowhere) && none.stderr.includes('--renderer'), none.stderr);

for (const [renderer, { npm, clicked, main = 'src/main.ts', three = false, only = false }] of Object.entries(renderers)) {
    if (option('--renderer') && option('--renderer') !== renderer || oldest && only) continue;
    const app = join(out, `app-${renderer}`);
    rmSync(app, { recursive: true, force: true });
    const made = create(app, '--renderer', renderer, '--packages', web);
    check(`create-purr --renderer ${renderer} writes the project`, made.status === 0, made.stderr);
    const manifest = JSON.parse(readFileSync(join(app, 'package.json'), 'utf8'));
    const needs = { ...manifest.dependencies, ...manifest.devDependencies };
    check(`it depends on ${npm} and @purrnet/${renderer}${three ? '' : ', and not on Three.js'}`, needs[npm] && needs[`@purrnet/${renderer}`]?.startsWith('file:')
        && (three || !Object.keys(needs).some(name => name.includes('three'))), JSON.stringify(needs));
    check('create-purr says where its page is', made.stdout.includes(main), made.stdout);
    for (const file of ['vite.config.ts', 'index.html', main, 'src/runner.ts', 'src/controls.ts', '.gitignore', 'tsconfig.json', 'README.md']) {
        check(`it has ${file}`, existsSync(join(app, file)));
    }
    check('its page has the project\'s name', readFileSync(join(app, 'index.html'), 'utf8').includes(`<title>app-${renderer}</title>`));

    const warned = [], logger = createLogger('warn');
    logger.warn = logger.error = text => warned.push(text);
    await build({ configFile: join(app, 'vite.config.ts'), root: app, logLevel: 'warn', customLogger: logger, ...resolved });
    // But where its Invite button's rooms open: the starter has no project yet
    check('vite build of it warns only of its missing project',
        warned.length === 1 && /: this build has no PurrNet project\. Its rooms work on a temporary link/.test(warned[0]), warned.join('\n'));
    const bundle = readdirSync(join(app, 'dist', 'assets')).filter(name => name.endsWith('.js'))
        .map(name => readFileSync(join(app, 'dist', 'assets', name), 'utf8')).join('\n');
    if (!three) check('the bundle has no Three.js', !bundle.includes('isObject3D') && !bundle.includes('__THREE__'));

    // The built page plays: its HUD counts the runner, and says what a click did. The mouse's own event follows the
    // pointer's, as in a browser: each renderer hears one of them
    const reporter = `<script>
  const post = (path, body) => fetch(path, { method: 'POST', body });
  let over = false, clicked = false;
  const end = (code, line) => { if (over) return; over = true; post('/log', line).then(() => post('/result', String(code))); };
  addEventListener('error', e => end(1, 'FAILED: the page threw ' + (e.error && e.error.stack || e.message)));
  addEventListener('unhandledrejection', e => end(1, 'FAILED: the page threw ' + (e.reason && e.reason.stack || e.reason)));
  // The 3D game's one model is its runner, which a click on the ground sends there. In Babylon.js's scene and PixiJS 3D's view it goes by name
  let sim = null, from = null;
  addEventListener('purr:loaded', e => { sim = e.detail; });
  const runner = () => { const { x, z } = (sim.view?.root.getChildByLabel('runner') ?? sim.scene.getMeshByName?.('runner') ?? sim.scene.children[0]).position; return { x, z }; };
  const walked = () => Math.hypot(runner().x - from.x, runner().z - from.z) > 0.5;
  const wait = setInterval(() => {
    const hud = document.querySelector('#hud')?.textContent ?? '', canvas = document.querySelector('canvas');
    if (!canvas || !hud.startsWith('1 playing')) return;
    if (!clicked) {
      clicked = true;
      if (${clicked === walked}) from = runner();
      const at = { clientX: innerWidth / 2, clientY: innerHeight / 3, button: 0, buttons: 1, bubbles: true };
      canvas.dispatchEvent(new PointerEvent('pointerdown', at));
      canvas.dispatchEvent(new MouseEvent('mousedown', at));
    }
    if (${clicked}) { clearInterval(wait); end(0, 'the page shows: ' + hud); }
  }, 50);
</script>`;
    const pageFile = join(out, `app-${renderer}-page.html`);
    writeFileSync(pageFile, readFileSync(join(app, 'dist', 'index.html'), 'utf8').replace('<head>', `<head>${reporter}`));
    const shown = spawnSync(process.execPath, [join(web, '..', 'cmake', 'run_web_served_test.mjs'), browser, pageFile,
        join(out, `app-${renderer}-browser`), '--routes', join(web, 'tests', 'dist-routes.mjs'), '--seconds', '60'],
        { encoding: 'utf8', env: { ...process.env, PURR_TEST_DIST: join(app, 'dist') } });
    check('the built page plays the game in a browser, and hears a click', shown.status === 0
        && shown.stdout.includes('the page shows: 1 playing'), shown.stdout + shown.stderr);

    if (oldest) {
        const config = join(app, 'tsconfig.json'), read = JSON.parse(readFileSync(config, 'utf8')), modules = join(oldestAt, 'node_modules');
        read.compilerOptions.paths = Object.fromEntries(shared.flatMap(name => {
            const types = join(modules, '@types', name), at = existsSync(types) ? types : join(modules, name);
            return [[name, [at]], [`${name}/*`, [`${at}/*`]]];
        }));
        writeFileSync(config, JSON.stringify(read));
    }
    const tsc = spawnSync(process.execPath, [join(web, 'node_modules', 'typescript', 'bin', 'tsc'), '-p', app], { encoding: 'utf8' });
    check('tsc finds nothing wrong with the page', tsc.status === 0, tsc.stdout + tsc.stderr);
    if (renderer === 'r3f' && !oldest) {
        // The component's projectKey is Simulation.load's: a build is registered with its project, or says why it isn't
        const page = join(app, 'src', 'App.tsx'), text = readFileSync(page, 'utf8');
        writeFileSync(page, text.replace('<Simulation game={game} start>', '<Simulation game={game} start projectKey={location.hash}>'));
        warned.length = 0;
        await build({ configFile: join(app, 'vite.config.ts'), root: app, logLevel: 'warn', customLogger: logger });
        check("vite build reads <Simulation>'s projectKey", warned.length === 1 && /App\.tsx:\d+:\d+: Simulation\.load's projectKey is only known once the page runs/.test(warned[0]), warned.join('\n'));
        writeFileSync(page, text);
        await refreshes(app);
    }
}

/** React's Fast Refresh takes a new module into the page as it runs: the page's own, but not a simulated class again. */
async function refreshes(app) {
    process.env.NODE_ENV = 'development'; // The build above left it production, which has no Fast Refresh
    const server = await createServer({ configFile: join(app, 'vite.config.ts'), root: app, logLevel: 'silent',
        server: { host: '127.0.0.1', port: 0, strictPort: false, hmr: true } });
    const hot = server.environments.client.hot, send = hot.send.bind(hot);
    let sent = [];
    hot.send = (payload, ...rest) => { sent.push(payload); return send(payload, ...rest); };
    await server.listen();
    for (const page of ['/src/main.tsx', '/src/App.tsx', '/src/runner.ts']) await server.transformRequest(page);
    const edited = async (file, from, to) => {
        const path = join(app, 'src', file), text = readFileSync(path, 'utf8');
        check(`${file} has the text to edit`, text.includes(from));
        sent = [];
        writeFileSync(path, text.replace(from, to));
        const told = () => sent.find(({ type }) => type === 'update' || type === 'full-reload');
        for (let i = 0; i < 200 && !told(); i++) await new Promise(next => setTimeout(next, 50));
        return told()?.type;
    };
    const page = await edited('App.tsx', '#f2a33a', '#ff0000');
    check("an edit of the page's components goes into the page as it runs", page === 'update', page);
    const view = await edited('runner.ts', '* 0.15', '* 0.25');
    check("an edit of a simulated class's @view loads the page again", view === 'full-reload', view);
    await server.close();
}
console.log('passed');
