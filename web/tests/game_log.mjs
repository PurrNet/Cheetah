// Where a page is told what the game says: its own log goes to `print`, and the engine's lines and every error to
// `printErr`. In a build with names and in one without, where no file comes with a line to tell whose it is.
//
//   node web/tests/game_log.mjs --purr <an installed purr> --browser <chrome or edge>   (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { build, preview } from 'vite';
import { isolated, posted, until as eventually } from '../../tools/test_program.mjs';
import { resolveBrowser, showPage } from './browser.mjs';
import purr from '../packages/vite/dist/index.js';

const option = name => process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : undefined;
const exe = resolve(option('--purr')), browser = resolveBrowser(option('--browser'));
const base = join(import.meta.dirname, '.out');
mkdirSync(base, { recursive: true });
const root = mkdtempSync(join(base, 'game-log-'));

// Each kind of line, all of one tick: the game's own, of code and of a text made as it runs; what a front end writes for its
// language's warnings and errors; Purr of Cheetah's own (Time.SetScale) and its C (the hull); and an error that has a kind
const game = `namespace Said;
singleton Told { int ticks; }
Entity Solid(List<float3> points) { return Spawn(Box3D.Body { }, Box3D.HullCollider { vertices = points }); }
system Tick(mut Told told, mut Time.Scale speed)
{
    told.ticks += 1;
    if (told.ticks != 3) return;
    Debug.Log("the game's own");
    Debug.Log($"tick {told.ticks}\\nin two lines");
    Debug.Log("Warning: the game's warning");
    Debug.Log("Error: the game's error");
    Time.SetScale(speed, -1, "Time.scale");
    mut List<float3> ball = [];
    for (int i = 0; i < 300; i++)
    {
        float up = 1 - (i + 0.5) / 150;
        float wide = Math.Sqrt(1 - up * up);
        ball.Add(float3(wide * Math.Cos(i * 2.4), up, wide * Math.Sin(i * 2.4)));
    }
    Solid(ball);
    Spawn(Box3D.Body { position = float3(9, 0, 0) }, Box3D.Sphere { radius = 0 });
    Debug.Log("the last");
}
`;
const main = `import { Session, Simulation } from "@purrnet/cheetah";
import { game } from "./game/game.js";
const print: string[] = [], printErr: string[] = [];
const sim = await Simulation.load(game, { hosting: "single-player", print: line => { print.push(line); }, printErr: line => { printErr.push(line); } });
Session.start();
let frame = 0;
setInterval(() => {
    sim.frame();
    if (++frame % 10 === 0) void report({ print, printErr });
}, 16);
`;
const html = `<html><head><script>
window.report = body => fetch("/result", { method: "POST", body: JSON.stringify(body) });
onerror = e => report({ error: String(e) });
onunhandledrejection = e => report({ error: String(e.reason && e.reason.stack || e.reason) });
</script></head><body><script type="module" src="/src/main.ts"></script></body></html>`;
mkdirSync(join(root, 'src'));
for (const [file, text] of Object.entries({
    'index.html': html, 'src/main.ts': main, 'src/said.purr': game, 'src/page.d.ts': 'declare function report(body: object): Promise<Response>;\n',
    'tsconfig.json': JSON.stringify({ compilerOptions: { target: 'ES2022', module: 'ESNext', moduleResolution: 'Bundler', lib: ['ES2022', 'DOM'],
        types: ['vite/client'], strict: true, noEmit: true }, include: ['src'] }),
})) writeFileSync(join(root, file), text);

const ends = [];
/** What a page built in `mode` was told, once the tick that says it all has been. */
async function told(mode) {
    let now = null;
    const failures = [];
    const results = { name: 'results', enforce: 'pre', configurePreviewServer: server => void server.middlewares.use('/result', async (req, res) => {
        const result = JSON.parse(await posted(req));
        if (result.error) failures.push(result.error);
        else now = result;
        res.end();
    }) };
    await build({ root, configFile: false, logLevel: 'error', build: { target: 'esnext', outDir: `dist-${mode}` }, plugins: [purr({ title: 'Said', purr: exe, mode })] });
    const served = await preview({ root, configFile: false, logLevel: 'error', build: { outDir: `dist-${mode}` },
        preview: { host: '127.0.0.1', port: 0, headers: isolated }, plugins: [results] });
    ends.push(() => served.close());
    const shown = showPage(browser, join(root, `${mode}-profile`), served.resolvedUrls.local[0], []);
    ends.push(() => shown.stop());
    await eventually(`the ${mode} build's log`, () => now && [...now.print, ...now.printErr].includes('the last'),
        { seconds: 90, sees: () => JSON.stringify([failures, now]), wrong: () => failures.length && failures.join('\n') });
    await shown.stop();
    return now;
}

try {
    for (const mode of ['release', 'distribution']) {
        const { print, printErr } = await told(mode);
        assert.deepEqual(print, ["the game's own", 'tick 3', 'in two lines', "Warning: the game's warning", 'the last'], `print, in a ${mode} build`);
        const kinds = [/^Error: the game's error$/, /^Time\.scale can't be -1, so it stays 1\./, /^purr: Box3D: the hull of a HullCollider of 300 points is over/,
            /^purr: Box3D: the .* collides with nothing: /];
        assert.deepEqual(printErr.map(line => kinds.findIndex(kind => kind.test(line))).sort(), [0, 1, 2, 3], `printErr, in a ${mode} build: ${JSON.stringify(printErr, null, 2)}`);
        console.log(`game_log: a ${mode} build's log is print's, and the engine's lines and the errors printErr's`);
    }
} finally {
    for (const end of ends.reverse()) await end();
    rmSync(root, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 });
}
