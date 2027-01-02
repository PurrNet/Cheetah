// How long a player waits for a built game: opens the starter that app.mjs built (tests/.out/app/dist), gzipped and with no
// cache, over two emulated connections in headless Chrome, and prints the milliseconds until its HUD counts the player.
// Each run is a pair, the page as built and the same page without its preloads, in turns first.
//
//   node web/tests/load_bench.mjs [--browser <chrome or edge>] [--runs 6]
import { existsSync, readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { extname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { gzipSync } from 'node:zlib';
import { resolveBrowser } from './browser.mjs';
import { openChrome } from './chrome.mjs';

const out = resolve(fileURLToPath(new URL('.out', import.meta.url))), dist = join(out, 'app', 'dist');
const option = (name, fallback) => (process.argv.includes(name) ? process.argv[process.argv.indexOf(name) + 1] : fallback);
const browser = resolveBrowser(option('--browser', '')), runs = Number(option('--runs', '6'));
if (!browser || !existsSync(join(dist, 'index.html'))) {
    console.log(browser ? 'load_bench: run web/tests/app.mjs first, which builds the page this opens' : 'load_bench: no Chrome or Edge found. Name one with --browser.');
    process.exit(2);
}
const types = { '.js': 'text/javascript', '.wasm': 'application/wasm', '.html': 'text/html' };
const sent = new Map();
const server = createServer((request, response) => {
    const { pathname, searchParams } = new URL(request.url, 'http://localhost');
    const file = join(dist, pathname === '/' ? 'index.html' : pathname), key = `${pathname}${searchParams.get('as') ?? ''}`;
    if (!existsSync(file)) return response.writeHead(404).end();
    if (!sent.has(key)) {
        const bytes = readFileSync(file);
        sent.set(key, gzipSync(searchParams.get('as') === 'without' ? bytes.toString().replace(/<link rel="preload"[^>]*>/g, '') : bytes));
    }
    response.writeHead(200, { 'Content-Type': types[extname(file)] ?? 'application/octet-stream', 'Content-Encoding': 'gzip', 'Cache-Control': 'max-age=600' });
    response.end(sent.get(key));
});
await new Promise(done => server.listen(0, '127.0.0.1', done));
const chrome = await openChrome(browser, join(out, 'load-browser'), ['--enable-unsafe-swiftshader']);
try {
    await chrome.ask('Network.enable');
    await chrome.ask('Page.addScriptToEvaluateOnNewDocument', { source: `new MutationObserver(() => {
        if (!window.playing && document.querySelector('#hud')?.textContent.startsWith('1 playing')) window.playing = performance.now();
    }).observe(document, { subtree: true, childList: true, characterData: true });` });
    for (const [name, latency, megabits, rate] of [['a phone on 4G: 10 Mbit/s, 100 ms, a quarter of this CPU', 100, 10, 4], ['at home: 50 Mbit/s, 30 ms', 30, 50, 1]]) {
        await chrome.ask('Emulation.setCPUThrottlingRate', { rate });
        await chrome.ask('Network.emulateNetworkConditions', { offline: false, latency, downloadThroughput: megabits * 125000, uploadThroughput: megabits * 125000 });
        const took = { built: [], without: [] };
        for (let run = 0; run < runs; run++) {
            for (const as of run % 2 ? ['without', 'built'] : ['built', 'without']) {
                await chrome.ask('Network.clearBrowserCache');
                await chrome.open(`http://127.0.0.1:${server.address().port}/?as=${as}&run=${run}`);
                let playing = 0;
                for (const until = performance.now() + 20000; !playing && performance.now() < until;) {
                    await new Promise(done => setTimeout(done, 50));
                    playing = await chrome.value('window.playing ?? 0').catch(() => 0); // (Between two pages there's none to ask)
                }
                if (!playing) throw new Error(`the page didn't play in 20 seconds\n${chrome.problems.join('\n')}`);
                took[as].push(Math.round(playing));
            }
        }
        const told = all => `${all.sort((a, b) => a - b)[all.length >> 1]} [${all[0]}-${all.at(-1)}] ms`;
        console.log(`${name}\n  as built         ${told(took.built)}\n  with no preload  ${told(took.without)}`);
    }
} finally {
    await chrome.close();
    server.close();
}
