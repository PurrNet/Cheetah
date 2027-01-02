// What a frame costs on a real page: builds the game of tests/crowd with @purrnet/vite and an installed purr (its real
// WebAssembly, which writes the packet), serves it and plays each scene in headless Chrome, a page of its own a scene.
// Each frame is a frame's time after the last by the program's clock (120 a second, 60 ticks), so half the frames run a
// tick and half none, told apart below. Prints the median and p95 of a frame and of its parts, in microseconds:
//
//   program   the program's frame: the match's ticks and writing the packet (the core's)
//   read      reading the packet (packet.ts)
//   heard     the frame's events, to the page's methods
//   show      the models placed, and their @view methods (@purrnet/three, @purrnet/babylon)
//   page      the page's own code reading the match (S7)
//   matrices  the renderer's own work on where its objects are, which a draw does each frame: Three.js's
//             scene.updateMatrixWorld(), Babylon.js's mesh.computeWorldMatrix() of each
//   draw      with --draw: renderer.render(), scene.render()
//
//   node web/tests/page_bench.mjs --purr <an installed purr> [--browser <chrome or edge>] [--scenes S1,S2] [--runs 5]
//       [--entities 10000] [--frames 480] [--warmup 240] [--threads on,off] [--hand] [--heap] [--draw] [--instances]
//       [--renderer three|babylon] [--against <another checkout's web folder, built>] [--against-purr <another installed purr>]
//       [--json <file>] [--profile]
//
// With --instances every scene that shows models without a @view that takes them is also played by sim.instances: one
// InstancedMesh for them all, or one mesh of Babylon.js's thin instances. With --against (or --against-purr) every run is a
// pair, this checkout's page and the other's, in turns first; what both show, hear and run must be the same.
// --profile builds the game with its names and prints, after each scene, the functions a run of it spent its time in.
import { spawnSync } from 'node:child_process';
import { existsSync, readdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { gzipSync } from 'node:zlib';
import { folder, isolated, posted, serve } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';
import { openChrome } from './chrome.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const flag = name => args.includes(name);
const option = (name, fallback) => (args.indexOf(name) >= 0 ? args[args.indexOf(name) + 1] : fallback);
const exe = path => (path && !existsSync(path) && existsSync(`${path}.exe`) ? `${path}.exe` : path);
const purr = exe(option('--purr'));
const browser = resolveBrowser(option('--browser', ''));
if (!purr || !existsSync(purr)) {
    console.log(`page_bench: --purr names an installed purr with the web platform, and was ${purr ?? 'not given'}`);
    process.exit(2);
}
if (!browser) {
    console.log('page_bench: no Chrome or Edge found. Name one with --browser or PURR_BROWSER.');
    process.exit(2);
}
const SCENES = {
    S1: 'standing', S2: 'walking', S3: 'one in a hundred walking', S4: 'one arriving and one leaving a tick',
    S5: 'a @view that reads a field', S6: 'an event a tick heard', S7: "page code reading a field of each",
};
const scenes = option('--scenes', Object.keys(SCENES).join(',')).split(',');
for (const scene of scenes) if (!SCENES[scene]) throw new Error(`--scenes takes ${Object.keys(SCENES).join(', ')}, not ${scene}`);
const runs = Number(option('--runs', '5')), frames = Number(option('--frames', '480')), warmup = Number(option('--warmup', '240'));
const threads = option('--threads', 'on').split(',').map(t => t !== 'off');
const profiles = flag('--profile');
const entities = option('--entities', ''), renderer = option('--renderer', 'three');
if (!['three', 'babylon'].includes(renderer)) throw new Error(`--renderer takes three or babylon, not ${renderer}`);
process.env.PURR_HIDDEN = '1';
if (process.env.PURR_EXTERNAL_DIRS) process.env.PURR_EXTERNAL_DIRS = '';

/** A page to time: a checkout's packages, built, and the purr that builds the game. */
const sides = [{ name: 'this', web, purr: resolve(purr) }];
if (flag('--against') || flag('--against-purr')) {
    sides.push({ name: 'other', web: resolve(option('--against', web)), purr: resolve(exe(option('--against-purr', purr))) });
}

const out = join(web, 'tests', '.out', 'crowd');
if (flag('--build-only') || !flag('--built')) {
    for (const side of sides) await build(side);
    if (flag('--build-only')) process.exit(0);
}

/** Bundles the page with `side`'s packages. Each side is another process: a Vite plugin is a module of its checkout. */
async function build(side) {
    const project = join(web, 'tests', 'crowd');
    const dist = join(out, side.name);
    rmSync(dist, { recursive: true, force: true });
    const from = path => pathToFileURL(join(side.web, 'packages', path)).href;
    const alias = [
        ['@purrnet/cheetah/binding', 'cheetah/dist/binding.js'],
        ['@purrnet/cheetah', 'cheetah/dist/index.js'],
        ['@purrnet/three', 'three/dist/index.js'],
        ['@purrnet/babylon', 'babylon/dist/index.js'],
    ].map(([find, path]) => `{ find: /^${find.replace(/[/@]/g, '\\$&')}$/, replacement: ${JSON.stringify(join(side.web, 'packages', path).replaceAll('\\', '/'))} }`);
    const script = `
        const { build } = await import(${JSON.stringify(pathToFileURL(join(web, 'node_modules/vite/dist/node/index.js')).href)});
        const { default: purr } = await import(${JSON.stringify(from('vite/dist/index.js'))});
        await build({ configFile: false, logLevel: 'warn', root: ${JSON.stringify(project)}, base: './',
            resolve: { alias: [${alias.join(', ')}], dedupe: ['three', '@babylonjs/core'] },
            plugins: [purr({ mode: '${profiles ? 'release' : 'distribution'}', title: 'crowd', maxPlayers: 4, purr: ${JSON.stringify(side.purr)} })],
            build: { outDir: ${JSON.stringify(dist)}, emptyOutDir: true } });`;
    const made = spawnSync(process.execPath, ['--input-type=module', '-e', script], { cwd: project, stdio: 'inherit' });
    if (made.status !== 0) throw new Error(`the page of ${side.web} didn't build`);
}

let answered = () => {};
const files = folder(out, isolated);
const server = await serve(async (request, response, url) => {
    if (url.pathname !== '/result') return files(request, response, url);
    const result = JSON.parse(await posted(request));
    response.end();
    answered(result);
});

const chrome = await openChrome(browser, join(out, 'browser'), ['--enable-precise-memory-info', '--js-flags=--expose-gc']);

/** One page: `side`'s, or the scene with no framework. */
async function play(side, scene, how) {
    const query = new URLSearchParams({ scene, frames, warmup, renderer, ...(entities ? { entities } : {}), ...how });
    const said = new Promise(done => { answered = done; });
    await chrome.open(`${server.url}/${side.name}/?${query}`);
    let timer;
    const result = await Promise.race([said, new Promise(done => { timer = setTimeout(() => done({ error: 'no result in 120 seconds' }), 120000); })]);
    clearTimeout(timer);
    if (result.error) throw new Error(`${scene} of ${side.name}: ${result.error}\n${chrome.problems.join('\n')}`);
    return result;
}

/** The functions one run of `scene` spent its time in themselves, the most first. Its start is in it, so it runs longer. */
async function profile(side, scene, how) {
    await chrome.ask('Profiler.enable');
    await chrome.ask('Profiler.setSamplingInterval', { interval: 200 });
    await chrome.ask('Profiler.start');
    await play(side, scene, { ...how, frames: frames * 4 });
    const { profile: { nodes, samples, timeDeltas } } = await chrome.ask('Profiler.stop');
    await chrome.ask('Profiler.disable');
    const names = new Map(nodes.map(n => [n.id, `${n.callFrame.functionName || '(anonymous)'}${n.callFrame.url.startsWith('wasm') ? ' [wasm]' : ''}`]));
    const spent = new Map();
    let total = 0;
    samples.forEach((id, i) => {
        const name = names.get(id);
        if (name === '(idle)') return;
        total += timeDeltas[i];
        spent.set(name, (spent.get(name) ?? 0) + timeDeltas[i]);
    });
    console.log(`  profile of ${side.name}, ${(total / 1000).toFixed(0)} ms:`);
    for (const [name, time] of [...spent].sort((a, b) => b[1] - a[1]).slice(0, 25)) {
        console.log(`    ${(time / total * 100).toFixed(1).padStart(5)}%  ${name}`);
    }
}

const at = (sorted, p) => sorted[Math.min(sorted.length - 1, Math.ceil(sorted.length * p) - 1)];
const middle = values => at(values.slice().sort((a, b) => a - b), 0.5);
/** Each part's median and p95 over the frames that ran a tick, and over those that ran none. */
function told(result) {
    const of = (rows, i) => {
        const sorted = rows.map(r => r[i + 1]).sort((a, b) => a - b);
        return { p50: at(sorted, 0.5), p95: at(sorted, 0.95) };
    };
    const kinds = { tick: result.rows.filter(r => r[0] === 1), between: result.rows.filter(r => r[0] === 0) };
    return Object.fromEntries(Object.entries(kinds).filter(([, rows]) => rows.length)
        .map(([kind, rows]) => [kind, Object.fromEntries(result.parts.map((part, i) => [part, of(rows, i)]))]));
}

const shownParts = ['frame', 'program', 'read', 'heard', 'show', 'page', 'matrices', ...(flag('--draw') ? ['draw'] : [])];
const us = n => (n >= 100 ? Math.round(n) : Math.round(n * 10) / 10).toString();
const report = [];
let same = true;
try {
    // A page before the first that counts: the browser's own start is in it
    await play(sides[0], scenes[0], { frames: 60 });
    for (const on of threads) {
        for (const scene of scenes) {
            const how = { threads: on ? 1 : 0, ...(flag('--draw') ? { draw: 1 } : {}) };
            const taken = sides.map(() => []), first = [];
            for (let run = 0; run < runs; run++) {
                for (const i of run % 2 ? sides.map((_, i) => i).reverse() : sides.map((_, i) => i)) {
                    const result = await play(sides[i], scene, how);
                    taken[i].push({ ...result, told: told(result) });
                    first[i] ??= result;
                }
            }
            if (sides.length === 2) {
                for (const key of ['shown', 'tick', 'entities', 'total', 'seen']) {
                    if (JSON.stringify(first[0][key]) !== JSON.stringify(first[1][key])) {
                        same = false;
                        console.log(`DIFFERENT: ${scene}'s ${key} is ${JSON.stringify(first[0][key])} here and ${JSON.stringify(first[1][key])} there`);
                    }
                }
            }
            const { packet, memory, shared } = first[0];
            console.log(`\n${scene} ${SCENES[scene]}, ${first[0].entities} entities, ${shared ? 'threads' : 'one thread'}, ` +
                `packet ${packet} bytes, program ${(memory / 1048576).toFixed(0)} MiB; Chrome, ${renderer}, ${runs} runs of ${frames} frames, us`);
            const instanced = [];
            if (flag('--instances') && !['S5', 'S7'].includes(scene)) {
                for (let run = 0; run < runs; run++) instanced.push(told(await play(sides[0], scene, { ...how, instances: 1 })));
            }
            const line = (who, kind, parts) => console.log(`  ${`${who} ${kind}`.padEnd(20)}` + shownParts.map(p => `${p} ${parts(p)}`).join('  '));
            const hands = [];
            if (flag('--hand')) for (let run = 0; run < Math.min(runs, 3); run++) hands.push(told(await play(sides[0], scene, { ...how, by: 'hand' })));
            const all = flag('--hand') && (scene === 'S1' || scene === 'S2') ? told(await play(sides[0], scene, { ...how, by: 'hand', all: 1 })) : null;
            for (const kind of ['tick', 'between']) {
                sides.forEach((side, i) => {
                    const of = (part, p) => taken[i].map(t => t.told[kind]?.[part][p] ?? 0);
                    line(sides.length === 2 ? side.name : 'page', kind, part => {
                        const medians = of(part, 'p50');
                        return `${us(middle(medians))} [${us(Math.min(...medians))}-${us(Math.max(...medians))}] p95 ${us(middle(of(part, 'p95')))}`;
                    });
                });
                if (instanced.length) {
                    line('instances', kind, part => {
                        const medians = instanced.map(h => h[kind]?.[part].p50 ?? 0);
                        return `${us(middle(medians))} [${us(Math.min(...medians))}-${us(Math.max(...medians))}] p95 ${us(middle(instanced.map(h => h[kind]?.[part].p95 ?? 0)))}`;
                    });
                }
                if (hands.length) line('by hand', kind, part => us(middle(hands.map(h => h[kind]?.[part].p50 ?? 0))));
                if (all) line('all by hand', kind, part => us(all[kind]?.[part].p50 ?? 0));
            }
            const row = { scene, threads: shared, runs, frames, packet, sides: sides.map((side, i) => ({ name: side.name,
                parts: Object.fromEntries(['tick', 'between'].map(kind => [kind, Object.fromEntries(shownParts.map(part =>
                    [part, taken[i].map(t => t.told[kind]?.[part])]))])) })), hand: hands };
            if (flag('--heap')) {
                row.heap = [];
                for (const side of sides) row.heap.push((await play(side, scene, { ...how, heap: 1 })).heap);
                if (instanced.length) row.heap.push((await play(sides[0], scene, { ...how, heap: 1, instances: 1 })).heap);
                console.log(`  heap a frame         ${row.heap.map((h, i) => `${i >= sides.length ? 'instances ' : sides.length === 2 ? sides[i].name + ' ' : ''}${h} bytes`).join(', ')}`);
            }
            if (profiles) for (const side of sides) await profile(side, scene, how);
            report.push(row);
            const starts = taken[0].map(t => t.start);
            row.start = starts;
            if (scene === scenes[0]) {
                console.log(`  start                load ${us(middle(starts.map(s => s.load)))} ms, first frame ${us(middle(starts.map(s => s.first)))} ms`);
            }
        }
    }
    console.log('');
    for (const side of sides) {
        for (const file of readdirSync(join(out, side.name, 'assets'))) {
            const bytes = readFileSync(join(out, side.name, 'assets', file));
            console.log(`${side.name}: ${file} ${bytes.length} bytes, ${gzipSync(bytes, { level: 9 }).length} gzipped`);
        }
    }
    if (option('--json')) writeFileSync(option('--json'), JSON.stringify(report, null, 1));
} finally {
    await chrome.close();
    await server.close();
}
process.exit(same ? 0 : 1);
