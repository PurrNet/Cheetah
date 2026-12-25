// Canonical 3D Arena E2E + 2-peer multiplayer browser conformance test (C07_arena_multiplayer):
// builds web/tests/arena with Vite (@purrnet/vite lowers simulated TypeScript -> Purr -> WASM),
// starts local PurrLay (platform/tests/purrlay_local.mjs), serves dist/ over HTTP with COOP/COEP,
// launches two headless Chrome/Edge peers (--mute-audio) connected over PurrLay, coordinates host->joiner
// room code handoff and phase barriers, checks PurrLay counted bytes both ways, and emits PURR_CONFORMANCE.
//
//   node web/tests/arena.mjs --purr <path-to-purr> [--browser <chrome|edge>] [--rounds 100]

import { spawn } from 'node:child_process';
import { existsSync, mkdirSync, rmSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createPurrLay } from '../../platform/tests/purrlay_local.mjs';
import { folder, isolated, killTrees, posted, serve } from '../../tools/test_program.mjs';
import { resolveBrowser } from './browser.mjs';

const web = resolve(fileURLToPath(new URL('..', import.meta.url)));
const args = process.argv.slice(2);
const option = name => {
    const i = args.indexOf(name);
    return i >= 0 ? args[i + 1] : undefined;
};
const purr = option('--purr');
const rounds = args.includes('--rounds') ? Number(option('--rounds')) : 1;
if (!Number.isInteger(rounds) || rounds < 1 || rounds > 10000) {
    throw new Error('--rounds takes a whole number between 1 and 10000');
}
const browser = resolveBrowser(option('--browser'));
if (!purr || !existsSync(purr)) {
    console.log(`arena test: --purr names an installed purr, and was ${purr ?? 'not given'}`);
    process.exit(2);
}
if (!browser || !existsSync(browser)) {
    if (args.includes('--rounds')) throw new Error('Set PURR_BROWSER to Chrome or Edge to run the arena soak.');
    console.log('SKIPPED: no Chrome or Edge found. Set PURR_BROWSER to run web tests.');
    process.exit(0);
}

process.env.PURR_COMMAND = resolve(purr);
process.env.PURR_HIDDEN = '1';

const emitConformance = pass => {
    console.log('PURR_CONFORMANCE ' + JSON.stringify({ scenario: 'C07_arena_multiplayer', frontend: 'web', pass }));
};

const { build } = await import(new URL('../node_modules/vite/dist/node/index.js', import.meta.url).href);

const project = join(web, 'tests', 'arena');
const outRoot = join(web, 'tests', '.out', 'arena');
const dist = join(outRoot, 'dist');

try {
    await build({
        logLevel: 'error',
        configFile: join(project, 'vite.config.ts'),
        root: project,
        build: { outDir: dist, emptyOutDir: true },
    });
} catch (err) {
    console.log(`FAILED: vite build of web/tests/arena: ${err?.message ?? err}`);
    emitConformance(false);
    process.exit(1);
}

const indexHtml = await readFile(join(dist, 'index.html'));
const files = folder(dist);

const purrlay = await createPurrLay();
const counted = [];
const began = performance.now();
const logs = [];
const summaries = new Map();
const record = (who, line) => {
    if (logs.length === 500) logs.splice(0, 100);
    logs.push(`${((performance.now() - began) / 1000).toFixed(3).padStart(7)} [${who}] ${line}`);
};

// Phase barriers: each phase unlocks once both peers report the corresponding milestone event
const milestoneToBarrier = {
    spawned: 'move',
    moved: 'fire',
    hit: 'restart',
    restarted: 'done',
};
const arrived = new Map();       // milestone -> Set<who>
const openedBarriers = new Set(); // barrier name
const waitingBarriers = new Map(); // barrier -> ServerResponse[]

function releaseBarrier(name) {
    openedBarriers.add(name);
    const waiters = waitingBarriers.get(name);
    if (!waiters) return;
    waitingBarriers.delete(name);
    for (const res of waiters) {
        res.writeHead(200, { 'content-type': 'application/json' });
        res.end(JSON.stringify({ phase: name }));
    }
}

let finishAll;
const finished = new Promise(done => { finishAll = done; });
let settled = false;
const settle = (ok, reason = '') => {
    if (settled) return;
    settled = true;
    if (reason) record('runner', reason);
    finishAll(ok);
};

const peerResults = new Map();
let joinerLaunched = false;
let launchJoiner = null;

const server = await serve(async (request, response, parsed) => {
    const path = parsed.pathname;
    const who = parsed.searchParams.get('who') || 'page';

    if (path === '/') {
        response.writeHead(200, { 'content-type': 'text/html; charset=utf-8', ...isolated });
        response.end(indexHtml);
        return;
    }
    if (path === '/favicon.ico' || path.startsWith('/assets/')) return files(request, response, parsed);
    if (path === '/log' && request.method === 'POST') {
        const line = await posted(request);
        record(who, line);
        response.end();
        return;
    }
    if (path === '/event' && request.method === 'POST') {
        const text = await posted(request);
        response.end();
        let data = {};
        try { data = JSON.parse(text); } catch { /* ignore */ }
        record(who, `event ${data.type} round=${data.round ?? '-'}`);
        if (data.type === 'summary') summaries.set(who, data);
        if (data.type === 'room' && who === 'host' && data.room && !joinerLaunched) {
            // Keep the live counters before either peer can close the room and remove it from the relay.
            counted.push(...purrlay.rooms.values());
            joinerLaunched = true;
            launchJoiner?.(String(data.room));
        }
        const barrier = milestoneToBarrier[data.type];
        if (barrier) {
            const key = `${data.round}-${barrier}`;
            let set = arrived.get(key);
            if (!set) arrived.set(key, set = new Set());
            set.add(who);
            if (set.has('host') && set.has('joiner')) {
                arrived.delete(key);
                openedBarriers.delete(`${data.round - 1}-${barrier}`);
                releaseBarrier(key);
            }
        }
        return;
    }
    if (path === '/wait') {
        const phase = parsed.searchParams.get('phase') || '';
        if (openedBarriers.has(phase)) {
            response.writeHead(200, { 'content-type': 'application/json' });
            response.end(JSON.stringify({ phase }));
            return;
        }
        let list = waitingBarriers.get(phase);
        if (!list) waitingBarriers.set(phase, list = []);
        list.push(response);
        return;
    }
    if (path === '/result' && request.method === 'POST') {
        const code = (await posted(request)).trim();
        response.end();
        record(who, `result=${code}`);
        peerResults.set(who, code);
        if (code !== '0') {
            settle(false, `${who} failed with result ${code}`);
        } else if (peerResults.get('host') === '0' && peerResults.get('joiner') === '0') {
            settle(true);
        }
        return;
    }
    response.writeHead(404);
    response.end();
});

const baseUrl = server.url;

function launchPeer(who, url) {
    url += `&rounds=${rounds}`;
    const profileDir = resolve(outRoot, `browser-${who}`);
    rmSync(profileDir, { recursive: true, force: true });
    mkdirSync(profileDir, { recursive: true });
    const child = spawn(browser, [
        '--headless',
        '--no-first-run',
        '--no-default-browser-check',
        '--disable-extensions',
        '--mute-audio',
        '--remote-debugging-pipe',
        `--user-data-dir=${profileDir}`,
        'about:blank',
    ], { stdio: ['ignore', 'ignore', 'pipe', 'pipe', 'pipe'] });

    let exited = false;
    const gone = new Promise(done => child.on('exit', (code, signal) => {
        exited = true;
        if (!settled && peerResults.get(who) !== '0') {
            settle(false, `${who} browser ended${signal ? ` on ${signal}` : ` with ${code}`} before reporting result`);
        }
        done();
    }));
    child.on('error', err => settle(false, `${who} browser error: ${err.message}`));
    child.stdio[3].on('error', () => {});
    let stderr = '';
    child.stderr.on('data', chunk => { stderr = (stderr + chunk).slice(-2000); });

    let cmdId = 0;
    let session = null;
    const answers = new Map();
    const ask = (method, params = {}, browserLevel = false) => new Promise(done => {
        const id = ++cmdId;
        answers.set(id, done);
        child.stdio[3].write(JSON.stringify({ id, method, params, ...(!browserLevel && session ? { sessionId: session } : {}) }) + '\0');
    });

    let resolveTarget;
    const targetReady = new Promise(done => { resolveTarget = done; });
    let unread = '';
    child.stdio[4].setEncoding('utf8');
    child.stdio[4].on('data', chunk => {
        unread += chunk;
        for (let end; (end = unread.indexOf('\0')) >= 0;) {
            const text = unread.slice(0, end);
            unread = unread.slice(end + 1);
            let msg;
            try { msg = JSON.parse(text); } catch { continue; }
            if (msg.id) {
                const cb = answers.get(msg.id);
                answers.delete(msg.id);
                cb?.(msg);
            } else if (msg.method === 'Target.targetCreated' && msg.params.targetInfo.type === 'page' && !session) {
                resolveTarget(msg.params.targetInfo.targetId);
            } else if (msg.method === 'Target.targetCrashed' || msg.method === 'Inspector.targetCrashed') {
                settle(false, `${who} page crashed`);
            } else if (msg.method === 'Runtime.exceptionThrown') {
                const d = msg.params.exceptionDetails;
                record(who, `exception: ${d.exception?.description || d.text}`);
            } else if (msg.method === 'Runtime.consoleAPICalled' && (msg.params.type === 'error' || msg.params.type === 'warning')) {
                record(who, `console.${msg.params.type}: ${msg.params.args.map(a => a.value ?? a.description).join(' ')}`);
            }
        }
    });

    (async () => {
        ask('Target.setDiscoverTargets', { discover: true }, true);
        const targetId = await targetReady;
        const attached = await ask('Target.attachToTarget', { targetId, flatten: true }, true);
        session = attached.result.sessionId;
        await Promise.all(['Page', 'Runtime', 'Log', 'Inspector'].map(domain => ask(`${domain}.enable`)));
        for (let attempt = 1; ; attempt++) {
            const nav = await ask('Page.navigate', { url });
            const why = nav.error ? nav.error.message : nav.result?.errorText;
            if (!why) break;
            if (attempt >= 5 || !/ERR_NO_BUFFER_SPACE|ERR_INSUFFICIENT_RESOURCES/.test(why)) {
                settle(false, `${who} navigation failed: ${why}`);
                break;
            }
            await new Promise(r => setTimeout(r, 1000));
        }
    })().catch(err => settle(false, `${who} DevTools failed: ${err.message}`));

    return {
        who,
        stderr: () => stderr,
        async close() {
            if (exited) return;
            try { child.stdio[3].write(JSON.stringify({ id: ++cmdId, method: 'Browser.close' }) + '\0'); } catch { /* ignore */ }
            const closed = await Promise.race([gone.then(() => true), new Promise(r => setTimeout(() => r(false), 15000))]);
            if (!closed) killTrees(child);
        },
    };
}

const peers = [];
launchJoiner = roomCode => {
    const joinUrl = `${baseUrl}/?mode=join&join=${encodeURIComponent(roomCode)}&room=${encodeURIComponent(roomCode)}&relay=${encodeURIComponent(purrlay.url)}`;
    // Exercise the invite's one-way delay in the normal run. Keep the soak's timing baseline unchanged.
    peers.push(launchPeer('joiner', rounds === 1 ? joinUrl + '&latency=80' : joinUrl));
};

const hostUrl = `${baseUrl}/?mode=host&relay=${encodeURIComponent(purrlay.url)}`;
peers.push(launchPeer('host', hostUrl));

const timeoutSeconds = 90 + 5 * (rounds - 1);
const timeout = setTimeout(() => settle(false, `timed out after ${timeoutSeconds}s`), timeoutSeconds * 1000);

let passed = await finished;
clearTimeout(timeout);
for (const who of ['host', 'joiner']) {
    const data = summaries.get(who);
    if (!data || data.rounds !== rounds || !(data.frames > 0) || !(data.wasmBytes > 0)) {
        passed = false;
        record(who, `expected ${rounds} completed rounds, received ${JSON.stringify(data)}`);
    } else {
        console.log(`${who}: ${rounds} round${rounds === 1 ? '' : 's'}, ${data.frames} frames, sim.frame p95 ${data.p95} ms, p99 ${data.p99} ms, ` +
            `max ${data.maxFrameMs.toFixed(2)} ms, WASM bytes ${data.initialBytes} -> ${data.wasmBytes}`);
    }
}

// Verify PurrLay counted bytes both ways across the 2-peer session
if (passed && !counted.some(r => r.bytesIn > 0 && r.bytesOut > 0)) {
    passed = false;
    record('runner', `PurrLay counted no bytes both ways: ${JSON.stringify(counted.map(r => [r.bytesIn, r.bytesOut]))}`);
}

for (const list of waitingBarriers.values()) {
    for (const res of list) {
        try { res.writeHead(410); res.end(); } catch { /* ignore */ }
    }
}
waitingBarriers.clear();

await Promise.all(peers.map(p => p.close()));
purrlay.close();
await server.close();

if (!passed) {
    for (const line of logs) console.log(line);
    for (const p of peers) {
        const err = p.stderr().trim();
        if (err) console.log(`--- ${p.who} browser stderr:\n${err}`);
    }
    console.log('FAILED: C07_arena_multiplayer (web)');
} else {
    console.log(`ok: C07_arena_multiplayer 2-peer PurrLay session passed in ${((performance.now() - began) / 1000).toFixed(1)} s (${counted.map(r => `${r.bytesIn}B in / ${r.bytesOut}B out`).join(', ')})`);
}
emitConformance(passed);
process.exit(passed ? 0 : 1);
