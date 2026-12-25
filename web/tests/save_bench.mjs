// What a saved change costs a developer: Vite's dev server on a copy of the arena demo (web/demos/arena), its page open
// in headless Chrome, and one number of its game's code changed and saved, some times over. Prints, in milliseconds,
//
//   first      the project's first build, nothing kept from another
//   start      the dev server started again with nothing changed
//   save       from the file written to the page told of the new build, and of that
//   lower      the TypeScript lowered to Purr (@purrnet/vite)
//   purr web   the Purr built to WebAssembly (the core's)
//   page       from there to the page's match going on in the new program
//
//   node web/tests/save_bench.mjs --purr <an installed purr> [--browser <chrome or edge>] [--saves 9]
//       [--packages <another checkout's web folder, built>] [--classes 16]
//
// --classes adds a game's worth of classes under one base, each overriding what a long helper calls.
import childProcess from 'node:child_process';
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { syncBuiltinESMExports } from 'node:module';
import { join, resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { resolveBrowser } from './browser.mjs';
import { openChrome } from './chrome.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const option = (name, fallback) => (args.indexOf(name) >= 0 ? args[args.indexOf(name) + 1] : fallback);
const purr = option('--purr');
const packages = resolve(option('--packages', web), 'packages');
const saves = Number(option('--saves', '9')), classes = Number(option('--classes', '0'));
const browser = resolveBrowser(option('--browser', ''));
if (!purr) {
    console.log('save_bench: --purr names an installed purr with the web platform');
    process.exit(2);
}
process.env.PURR_HIDDEN = '1';

// purr's own time: each run of it, seen from its start to its end
const ran = { purr: 0, lower: 0 };
const spawn = childProcess.spawn;
childProcess.spawn = (command, words, options) => {
    const from = performance.now();
    const child = spawn(command, words, options);
    if (words?.[0] === 'web') child.on('close', () => { ran.purr += performance.now() - from; });
    return child;
};
syncBuiltinESMExports();
const at = path => pathToFileURL(join(packages, path)).href;
const { Frontend } = await import(at('vite/dist/lower/index.js'));
const lower = Frontend.prototype.lower;
Frontend.prototype.lower = function (...given) {
    const from = performance.now();
    try { return lower.apply(this, given); } finally { ran.lower += performance.now() - from; }
};
const { default: plugin } = await import(at('vite/dist/index.js'));
const { createServer } = await import(pathToFileURL(join(web, 'node_modules/vite/dist/node/index.js')).href);

const project = join(web, 'tests', '.out', 'save', 'arena');
rmSync(project, { recursive: true, force: true });
mkdirSync(project, { recursive: true });
cpSync(join(web, 'demos', 'arena'), project, { recursive: true, filter: path => !/node_modules|[\\/]game([\\/]|$)/.test(path) });
if (classes) writeFileSync(join(project, 'src', 'units.ts'), units(classes));

/** `count` classes under one base, whose helper of 200 lines calls a method each of them overrides. */
function units(count) {
    const lines = Array.from({ length: 200 }, (_, i) => `        this.sum += this.cost(${i}) * ${(i % 7) + 1};`);
    return `import { simulate, Simulated, type i32 } from "@purrnet/cheetah";
export abstract class Unit extends Simulated {
    sum: i32 = 0;
    @simulate tick() { this.work(); }
    cost(of: i32): i32 { return of; }
    work() {
${lines.join('\n')}
    }
}
${Array.from({ length: count }, (_, i) => `export class Unit${i} extends Unit {
    own${i}: i32 = ${i};
    override cost(of: i32): i32 { return of + this.own${i}; }
}`).join('\n')}
`;
}

const alias = [
    [/^@purrnet\/cheetah\/binding$/, 'cheetah/dist/binding.js'], [/^@purrnet\/cheetah$/, 'cheetah/dist/index.js'],
    [/^@purrnet\/three$/, 'three/dist/index.js'],
].map(([find, path]) => ({ find, replacement: join(packages, path).replaceAll('\\', '/') }));
let told = () => {};
async function serve() {
    ran.purr = ran.lower = 0;
    const from = performance.now();
    const server = await createServer({
        configFile: false, root: project, logLevel: 'error', resolve: { alias, dedupe: ['three'] },
        plugins: [plugin({ title: 'arena', maxPlayers: 8, purr: resolve(purr) })],
        server: { port: 0, host: '127.0.0.1', hmr: { overlay: false } },
    });
    await server.listen();
    const took = performance.now() - from;
    const send = server.ws.send.bind(server.ws);
    server.ws.send = (...given) => {
        if (given[0]?.event === 'purr:reload') told(performance.now());
        if (given[0]?.type === 'error') told(new Error(given[0].err.message));
        return send(...given);
    };
    return { server, took, lower: ran.lower, purr: ran.purr };
}

const ms = n => Math.round(n).toString();
const middle = values => values.slice().sort((a, b) => a - b)[values.length >> 1];
const first = await serve();
console.log(`first: ${ms(first.took)} ms, of it lower ${ms(first.lower)}, purr web ${ms(first.purr)}`);
await first.server.close();
const again = await serve();
console.log(`start, nothing changed: ${ms(again.took)} ms, of it lower ${ms(again.lower)}, purr web ${ms(again.purr)}`);

const chrome = browser ? await openChrome(browser, join(web, 'tests', '.out', 'save', 'browser')) : null;
const { port } = again.server.httpServer.address();
if (chrome) {
    await chrome.open(`http://127.0.0.1:${port}/`);
    await chrome.value(`new Promise(done => {
        window.reloaded = [];
        addEventListener("purr:reloaded", () => reloaded.push(Date.now()));
        const ask = () => document.querySelector("#players")?.textContent === "1" ? done(true) : setTimeout(ask, 20);
        ask();
    })`);
}
const file = join(project, 'src', 'arena.ts');
const taken = { save: [], lower: [], purr: [], page: [] };
for (let i = 0; i < saves; i++) {
    await new Promise(done => setTimeout(done, 400));
    ran.purr = ran.lower = 0;
    const text = readFileSync(file, 'utf8').replace(/speed: f32 = [\d.]+;/, `speed: f32 = ${(7.5 + (i + 1) / 8).toString()};`);
    const heard = new Promise(done => { told = done; });
    const from = performance.now(), wall = Date.now();
    writeFileSync(file, text);
    const when = await heard;
    if (when instanceof Error) throw when;
    taken.save.push(when - from);
    taken.lower.push(ran.lower);
    taken.purr.push(ran.purr);
    if (chrome) {
        const seen = await chrome.value(`new Promise(done => {
            const ask = () => reloaded.length > ${i} ? done(reloaded[${i}]) : setTimeout(ask, 5);
            ask();
        })`);
        taken.page.push(seen - wall - (when - from));
    }
}
const range = values => `${ms(middle(values))} [${ms(Math.min(...values))}-${ms(Math.max(...values))}]`;
console.log(`save, ${saves} times: ${range(taken.save)} ms, of it lower ${range(taken.lower)}, purr web ${range(taken.purr)}` +
    (chrome ? `; then the page ${range(taken.page)}` : ''));
await chrome?.close();
await again.server.close();
process.exit(0);
