// The web packages' test: builds the packages (tsc), fetches @purrnet/vite's purr from a server of its own (fetch.mjs),
// builds the runners game with an installed purr (purr web), checks what TypeScript sees of them (types.ts), lowers
// the simulated TypeScript of tests/lower and builds what it became (lower.mjs), makes and builds npm create purr's
// project with @purrnet/vite (app.mjs), plays the simulated class of tests/typescript in a page (typescript.mjs), aims
// through two machines' cameras on `npx purr-relay` (camera.mjs), then
// runs page.js in headless Chrome or Edge (cmake/run_web_served_test.mjs).
//
//   node web/tests/run.mjs --purr <an installed purr> [--browser <chrome or edge>] [--jobs <how many at once>] [--part <i>/<n>]
//
// --part: a machine's share of the steps, with what they need: the others' are the other machines'.
//
// Its steps run several at a time, each one's output whole where it ends, and all of them whichever fails: `after` names
// what a step needs done, and what measures runs at the end, `alone`.
//
// CTest runs it as purr_web_packages (compiler/cli/CMakeLists.txt) when the configure names an installation with the
// web platform in it (PURR_TEST_INSTALLATION), and a browser. It needs
// web/'s packages installed: `npm ci` in web/ and in web/tests/oldest/.
import { existsSync, mkdirSync, rmSync } from 'node:fs';
import { availableParallelism } from 'node:os';
import { basename, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { start } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const repository = resolve(web, '..');
const args = process.argv.slice(2);
const option = name => {
    const i = args.indexOf(name);
    return i >= 0 ? args[i + 1] : undefined;
};
let purr = option('--purr');
if (purr && !existsSync(purr) && existsSync(`${purr}.exe`)) purr += '.exe';
const browser = resolveBrowser(option('--browser'));
if (!purr || !existsSync(purr)) {
    console.log(`web tests: --purr names an installed purr (bin/purr of an installation), and was ${purr ?? 'not given'}`);
    process.exit(2);
}
if (!existsSync(join(web, 'node_modules', 'typescript')) || !existsSync(join(web, 'node_modules', 'three'))) {
    console.log("SKIPPED: web/'s packages aren't installed: run `npm ci` in web/ once, then the test again");
    process.exit(0);
}
if (!existsSync(join(web, 'tests', 'oldest', 'node_modules', 'three'))) {
    console.log("SKIPPED: web/tests/oldest's packages aren't installed: run `npm ci --prefix web/tests/oldest` once, then the test again");
    process.exit(0);
}
process.env.PURR_HIDDEN = '1';

const steps = [];
const run = (what, command, commandArgs, { after = [packages], alone = false, env = {} } = {}) => {
    steps.push({ what, command, commandArgs, after, alone, env });
    return what;
};

const out = join(web, 'tests', '.out');
rmSync(out, { recursive: true, force: true });
mkdirSync(out, { recursive: true });

// TypeScript's own script, run by this Node: no shell for a .cmd on Windows
const tsc = join(web, 'node_modules', 'typescript', 'bin', 'tsc');
const packages = 'building the packages (tsc -b)';
run(packages, process.execPath, [tsc, '-b', 'packages/cheetah', 'packages/three', 'packages/pixi', 'packages/pixi3d', 'packages/phaser', 'packages/r3f', 'packages/babylon', 'packages/vite', 'packages/ts-plugin', 'packages/consensus'], { after: [] });
run('view_want + view_again filtering (tests/view_want.mjs)', process.execPath, [join(web, 'tests', 'view_want.mjs')]);
run("the packages' functions outside simulated code (tests/plain_calls.mjs)", process.execPath, [join(web, 'tests', 'plain_calls.mjs')]);
run("the game's values on the page (tests/values.mjs)", process.execPath, [join(web, 'tests', 'values.mjs')]);
run("the packets a page sends others' (tests/packets.mjs)", process.execPath, [join(web, 'tests', 'packets.mjs')]);
run('models of any renderer, and of PixiJS (tests/models.mjs)', process.execPath, [join(web, 'tests', 'models.mjs')]);
run('a kind of entity drawn by one InstancedMesh (tests/instances.mjs)', process.execPath, [join(web, 'tests', 'instances.mjs')]);
if (browser) for (const [version, page] of [['', 'instances_draw'], [' of the oldest version', 'instances_draw_oldest']]) {
    run(`...and drawn by Three.js's renderers${version} (tests/${page}.html)`, process.execPath, [
        join(repository, 'cmake', 'run_web_served_test.mjs'), browser, join(web, 'tests', `${page}.html`), join(web, 'tests', '.out', page),
        '--routes', join(web, 'tests', 'routes.mjs'), '--seconds', '60',
    ]);
}
run("models that are Phaser's game objects (tests/phaser.mjs)", process.execPath, [join(web, 'tests', 'phaser.mjs')]);
run('a kind of entity drawn by one Babylon.js mesh (tests/instances_babylon.mjs)', process.execPath, [join(web, 'tests', 'instances_babylon.mjs')]);
if (browser) for (const [version, page] of [['', 'instances_draw_babylon'], [' of the oldest version', 'instances_draw_babylon_oldest']]) {
    run(`...and drawn by Babylon.js's engines${version} (tests/${page}.html)`, process.execPath, [
        join(repository, 'cmake', 'run_web_served_test.mjs'), browser, join(web, 'tests', `${page}.html`), join(web, 'tests', '.out', page),
        '--routes', join(web, 'tests', 'routes.mjs'), '--seconds', '60',
    ]);
}
run('a match shown by React components (tests/r3f.mjs)', process.execPath, [join(web, 'tests', 'r3f.mjs')]);
run("models that are Babylon.js's nodes (tests/babylon.mjs)", process.execPath, [join(web, 'tests', 'babylon.mjs')]);
run("models that are PixiJS 3D's nodes (tests/pixi3d.mjs)", process.execPath, [join(web, 'tests', 'pixi3d.mjs')]);
if (browser) run("...and drawn by PixiJS 3D's renderers, with a 2D HUD over them (tests/pixi3d_draw.html)", process.execPath, [
    join(repository, 'cmake', 'run_web_served_test.mjs'), browser, join(web, 'tests', 'pixi3d_draw.html'), join(web, 'tests', '.out', 'pixi3d_draw'),
    '--routes', join(web, 'tests', 'routes.mjs'), '--seconds', '60',
]);
run('the oldest version of each renderer (tests/oldest.mjs)', process.execPath, [join(web, 'tests', 'oldest.mjs')]);
run('what the packages count, and where they send nothing (tests/telemetry.mjs)', process.execPath, [join(web, 'tests', 'telemetry.mjs')]);
run('taps shorter than a frame (tests/input.mjs)', process.execPath, [join(web, 'tests', 'input.mjs')]);
run('a page that never says its camera (tests/camera_missing.mjs)', process.execPath, [join(web, 'tests', 'camera_missing.mjs')]);
run("purr-relay's copy of the relay (tests/relay_copy.mjs)", process.execPath, [join(web, 'tests', 'relay_copy.mjs')]);
run('time travel & inspect (tests/time_travel.mjs)', process.execPath, [join(web, 'tests', 'time_travel.mjs')]);
run('a project lowered again as it changes (tests/relower.mjs)', process.execPath, [join(web, 'tests', 'relower.mjs')]);
run("an animator's clips, sampled for purr (tests/animator_clips.mjs)", process.execPath, [join(web, 'tests', 'animator_clips.mjs'), '--purr', resolve(purr)]);
run('a dev server started again (tests/restart.mjs)', process.execPath, [join(web, 'tests', 'restart.mjs'), '--purr', resolve(purr)]);
run('what the match reads of a constant, which the page can\'t change (tests/locks.mjs)', process.execPath, [join(web, 'tests', 'locks.mjs'), '--purr', resolve(purr)]);
run('TypeScript language-service plugin (tests/ts_plugin.mjs)', process.execPath, [join(web, 'tests', 'ts_plugin.mjs')]);
run('purr port of TypeScript classes (tests/port.mjs)', process.execPath, [join(web, 'tests', 'port.mjs'), '--purr', resolve(purr)]);
if (browser) for (const [game, what] of [['rally', 'a Three.js game'], ['reef', "a Phaser game whose classes extend Phaser's"]]) {
    run(`${what} ported by purr port, played beside itself before it was (tests/port_play/${game})`, process.execPath, [
        join(web, 'tests', 'port_play.mjs'), '--purr', resolve(purr), '--browser', browser, '--game', game,
    ]);
}
run('live hot reload & checkpoint migration (tests/hot_reload.mjs)', process.execPath, [join(web, 'tests', 'hot_reload.mjs')]);
run("the wheels of a car's model (tests/wheel_meshes.mjs)", process.execPath, [join(web, 'tests', 'wheel_meshes.mjs')]);
run("a class's workers on the page (tests/workers.mjs)", process.execPath, [join(web, 'tests', 'workers.mjs')]);
run('struct & match value reads on the page (tests/struct_read_bench.mjs)', process.execPath, [join(web, 'tests', 'struct_read_bench.mjs')], { alone: true });
if (browser) run('a browser ends with the test that opened it (tests/live_page.test.mjs)', process.execPath, ['--test', join(web, 'tests', 'live_page.test.mjs')],
    { after: [], env: { PURR_BROWSER: browser } });
if (browser) run('Shared Play between Vite servers', process.execPath, [join(web, 'tests', 'shared_play.mjs'), resolve(purr), browser]);
if (browser) run("fields of a page's type, made as they're shown (tests/page_fields.mjs)", process.execPath, [join(web, 'tests', 'page_fields.mjs'), resolve(purr), browser]);
if (browser) run('Consensus rooms of a page (tests/consensus.mjs)', process.execPath, [join(web, 'tests', 'consensus.mjs'), resolve(purr), browser]);
run('dedicated server build & run (tests/dedicated_server.mjs)', process.execPath, [
    join(web, 'tests', 'dedicated_server.mjs'), '--purr', resolve(purr),
]);
run("a match checked on a studio's own server (tests/consensus_check.mjs)", process.execPath, [
    join(web, 'tests', 'consensus_check.mjs'), '--purr', resolve(purr),
]);
run('a match played from code (tests/consensus_play.mjs)', process.execPath, [
    join(web, 'tests', 'consensus_play.mjs'), '--purr', resolve(purr),
]);
run('playable Three.js Arena demo check (tests/arena_demo_check.mjs)', process.execPath, [join(web, 'tests', 'arena_demo_check.mjs')]);
run('C11_frame_perf benchmark (tests/bench.mjs)', process.execPath, [join(web, 'tests', 'bench.mjs')], { alone: true });
run("@purrnet/vite's own purr, fetched (tests/fetch.mjs)", process.execPath, [join(web, 'tests', 'fetch.mjs')]);
const runners = run('building the runners game (purr web)', resolve(purr), ['web', join(web, 'tests', 'runners'), '-o', join(out, 'game')]);
run('what TypeScript sees of the module and the packages (tests/types.ts)', process.execPath, [tsc, '-p', 'tests'], { after: [packages, runners] });
run('simulated TypeScript, lowered and built (tests/lower.mjs)', process.execPath, [
    join(web, 'tests', 'lower.mjs'), '--purr', resolve(purr),
]);
run('no line lost without a word (tests/lost_lines.mjs)', process.execPath, [
    join(web, 'tests', 'lost_lines.mjs'), '--purr', resolve(purr),
]);
run('a call in every place a member takes a value (tests/effects_coverage.mjs)', process.execPath, [
    join(web, 'tests', 'effects_coverage.mjs'), '--purr', resolve(purr),
]);
run('shared Purr library (tests/shared.mjs)', process.execPath, [
    join(web, 'tests', 'shared.mjs'), '--purr', resolve(purr),
]);
if (browser) run("a page of a game's .purr files (tests/purr_page.mjs)", process.execPath, [
    join(web, 'tests', 'purr_page.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
if (browser) run('what a page is told of the game and of the engine (tests/game_log.mjs)', process.execPath, [
    join(web, 'tests', 'game_log.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run("npm create purr's project, built with @purrnet/vite (tests/app.mjs)", process.execPath, [
    join(web, 'tests', 'app.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run("npm create purr's projects drawn with other renderers (tests/app_renderers.mjs)", process.execPath, [
    join(web, 'tests', 'app_renderers.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run("...and with the oldest version of each (tests/app_renderers.mjs --oldest)", process.execPath, [
    join(web, 'tests', 'app_renderers.mjs'), '--purr', resolve(purr), '--browser', browser, '--oldest',
]);
run("the developer pages' whole games, made from what the pages show (tests/docs_game.mjs)", process.execPath, [
    join(web, 'tests', 'docs_game.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
const dev = run("the dev console in a page", process.execPath, [
    join(web, 'tests', 'typescript.mjs'), '--purr', resolve(purr), '--browser', browser,
], { env: { PURR_TEST_DEV: '1' } });
run('a simulated class played in a page (tests/typescript.mjs)', process.execPath, [
    join(web, 'tests', 'typescript.mjs'), '--purr', resolve(purr), '--browser', browser,
], { after: [packages, dev] }); // In the same folder
if (browser) run('pointer aiming through the camera, two machines on purr-relay (tests/camera.mjs)', process.execPath, [
    join(web, 'tests', 'camera.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
if (browser) run('bullets made whole by new and by spawn, with Three.js and on a canvas (tests/guns.mjs)', process.execPath, [
    join(web, 'tests', 'guns.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
if (browser) run('one game counted in meters and in pixels (tests/pixels.mjs)', process.execPath, [
    join(web, 'tests', 'pixels.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
if (browser) run('the 2D demo drawn with PixiJS (tests/pixi.mjs)', process.execPath, [
    join(web, 'tests', 'pixi.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run('Animator clip bake and Three.js pose playback (tests/animator.mjs)', process.execPath, [
    join(web, 'tests', 'animator.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run('agents that walk ground laid in code, as the page reads them (tests/agents.mjs)', process.execPath, [
    join(web, 'tests', 'agents.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run('who joins, checked by the game on a page and beside a dedicated server (tests/auth.mjs)', process.execPath, [
    join(web, 'tests', 'auth.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run('3D Arena 2-peer multiplayer over PurrLay (tests/arena.mjs)', process.execPath, [
    join(web, 'tests', 'arena.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run('3D physics conformance with Box3D (tests/physics3d.mjs)', process.execPath, [
    join(web, 'tests', 'physics3d.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run('a car on Physics3D.WheelCollider (tests/wheels.mjs)', process.execPath, [
    join(web, 'tests', 'wheels.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run('2D physics conformance with Box2D (tests/physics2d.mjs)', process.execPath, [
    join(web, 'tests', 'physics2d.mjs'), '--purr', resolve(purr), '--browser', browser,
]);
run('the page in a browser (tests/page.js)', process.execPath, [
    join(repository, 'cmake', 'run_web_served_test.mjs'), browser, join(web, 'tests', 'page.html'), join(out, 'browser'),
    '--routes', join(web, 'tests', 'routes.mjs'), '--seconds', '120',
], { after: [packages, runners] });

if (option('--part')) {
    const [part, parts] = option('--part').split('/').map(Number);
    if (!(part >= 1 && part <= parts)) throw new Error('--part is <i>/<n>, i from 1 to n');
    // The longest step alone is more than a machine's share: a piece of it for each
    const whole = steps.splice(steps.findIndex(step => step.commandArgs.some(word => basename(String(word)) === 'lower.mjs')), 1)[0];
    for (let i = 1; i <= parts; i++) steps.push({ ...whole, what: `${whole.what}, ${i}/${parts}`, commandArgs: [...whole.commandArgs, '--shard', `${i}/${parts}`] });
    // Seconds on GitHub's Linux machines, of those that take more than some 10; every step is some machine's, timed or not
    const seconds = { 'lower.mjs': 750 / parts, 'shared_play.mjs': 135, 'app_renderers.mjs': 91, 'auth.mjs': 77, 'wheels.mjs': 63, 'dedicated_server.mjs': 59, 'app.mjs': 57,
        'consensus.mjs': 51, 'docs_game.mjs': 51, 'animator.mjs': 49, 'shared.mjs': 39, 'camera.mjs': 30, 'physics3d.mjs': 29, 'pixi.mjs': 24, 'pixels.mjs': 22, 'guns.mjs': 16, 'typescript.mjs': 20, 'physics2d.mjs': 23, 'port_play.mjs': 20 };
    const cost = step => seconds[step.commandArgs.filter(Boolean).map(word => basename(String(word))).find(word => word in seconds)] ?? 3;
    const machines = Array.from({ length: parts }, () => ({ cost: 0, steps: new Set() }));
    const taking = (step, into) => {
        if (into.has(step)) return;
        into.add(step);
        for (const one of step.after) taking(steps.find(other => other.what === one), into);
    };
    for (const step of [...steps].sort((a, b) => cost(b) - cost(a))) {
        if (machines.some(machine => machine.steps.has(step))) continue; // With one that needs it
        const least = machines.reduce((a, b) => b.cost < a.cost ? b : a);
        least.cost += cost(step);
        taking(step, least.steps);
    }
    const mine = machines[part - 1].steps;
    console.log(`web tests: ${mine.size} of ${steps.length} steps, part ${part} of ${parts}`);
    steps.splice(0, steps.length, ...steps.filter(step => mine.has(step)));
}
const jobs = Number(option('--jobs')) || Math.max(1, Math.min(4, Math.floor(availableParallelism() / 4)));
const running = new Set(), state = new Map(); // What a step came to, by its name: true where it passed
async function play(step) {
    const result = await start(step.command, step.commandArgs.filter(word => word !== undefined), { what: step.what, cwd: web, env: step.env, seconds: 3000 }).ended;
    state.set(step.what, !result.why);
    console.log(`${result.out.trimEnd()}\nweb tests: ${result.why ?? `${step.what} passed`} (${Math.round(result.seconds)} s)`);
}
for (;;) {
    for (const step of steps.filter(step => !state.has(step.what) && step.after.some(one => state.get(one) === false))) {
        console.log(`web tests: ${step.what} wasn't run, as it needs what failed: ${step.after.find(one => state.get(one) === false)}`);
        state.set(step.what, false);
    }
    const waiting = steps.filter(step => !state.has(step.what) && ![...running].some(one => one.step === step));
    if (!waiting.length && !running.size) break;
    const next = waiting.find(step => step.after.every(one => state.get(one))
        && (step.alone ? !running.size && waiting.every(one => one.alone) : running.size < jobs && ![...running].some(one => one.step.alone)));
    if (next) {
        const one = { step: next };
        one.over = play(next).finally(() => running.delete(one));
        running.add(one);
    } else {
        await Promise.race([...running].map(one => one.over));
    }
}
const failed = steps.filter(step => !state.get(step.what));
if (failed.length) {
    console.log(`web tests: ${failed.length} of ${steps.length} failed:\n${failed.map(step => `  ${step.what}`).join('\n')}`);
    process.exit(1);
}
console.log(`web tests: ${steps.length} passed`);
