// A browser and a private page for one slot. Only the runtime and game are
// served over HTTP. The ticket and result travel over the inherited pipe.
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtemp, readFile, rm } from 'node:fs/promises';
import { createServer } from 'node:http';
import { dirname, resolve } from 'node:path';
import { resolveBrowser } from '../../../web/tests/browser.mjs';

const build = resolve(import.meta.dirname, '../../../build/web-debug');
const loopback = '127.0.0.1';

// Runs in the page. All simulation, timing decisions and verification stay
// in the same compiled client as the native peers.
async function play({ port, slot, players, seed, adaptive, impair, interrupt, script, hello, size }) {
    let socket, timer, result, phase = 'loading the runtime', received = 0;
    try {
        const url = 'ws://127.0.0.1:' + port + '/';
        window.PURR_FILES = { program: { url: '/race.wasm', size } };
        window.Purr = {
            wait: true, pageFrames: true, relay: url, arguments: ['--frames', '600', '--browser'],
            // Purr.start() waits for the page to run its first frame.
            onProgress({ stage }) {
                if (stage === 'start') queueMicrotask(() => Purr.frame());
            }
        };
        await new Promise((ok, fail) => {
            const script = document.createElement('script');
            script.src = '/purr.js';
            script.onload = ok;
            script.onerror = fail;
            document.head.appendChild(script);
        });
        phase = 'starting the WebAssembly client';
        await Purr.start();
        const api = Purr.exports(), decoder = new TextDecoder();
        const scratch = length => {
            if (length <= 0 || length > 8192) throw Error();
            const ptr = api.cr_web_buffer() >>> 0;
            return new Uint8Array(Purr.memory().buffer, ptr, length);
        };
        // A shared memory view cannot go directly to TextDecoder or WebSocket.
        const read = length => decoder.decode(scratch(length).slice());
        const ticket = new TextEncoder().encode(JSON.stringify(hello));
        const mode = script === '--false-reports' ? 2 : script === '--lifecycle' ? 1 : 0;
        if (api.cr_web_start(slot, players, seed, +adaptive, +impair, ticket.length, mode) !== 1) throw Error();
        phase = 'checking the simulation ID';
        if (read(64) !== hello.build) throw Error();
        phase = 'joining the local room';
        const connect = () => new Promise((ok, fail) => {
            let departing = false;
            socket = new WebSocket(url);
            socket.binaryType = 'arraybuffer';
            socket.onopen = () => socket.send(ticket);
            socket.onerror = () => { if (!interrupt && !result && !departing) fail(); };
            socket.onclose = () => {
                if (departing) return !socket.bufferedAmount ? ok() : fail();
                if (interrupt && !result) {
                    clearInterval(timer);
                    result = api.cr_web_interrupted();
                    return result >= 60 && result < 600 ? ok() : fail();
                }
                return result && !socket.bufferedAmount ? ok() : fail();
            };
            function drain() {
                for (let length; (length = api.cr_web_out()) !== 0;) {
                    if (socket.bufferedAmount > 256 * 1024) throw Error();
                    socket.send(scratch(length).slice());
                }
            }
            // Record receipt immediately. C batches up to eight closed ticks
            // and may already sample the next inputs on this call.
            socket.onmessage = ({ data }) => {
                try {
                    if (departing || result?.left) return; // Ignore in-flight ticks after closing.
                    if (result || !(data instanceof ArrayBuffer)) return fail();
                    phase = 'applying a relay message';
                    scratch(data.byteLength).set(new Uint8Array(data));
                    const state = api.cr_web_receive(data.byteLength, performance.now());
                    received++;
                    const left = state === 4 && script === '--lifecycle' && slot === 0;
                    if (state !== 1 && state !== 2 && state !== 3 && !left) throw Error();
                    drain();
                    if (state !== 1) {
                        clearInterval(timer);
                        departing = state === 3;
                        if (!departing) {
                            phase = left ? 'leaving the room' : 'finishing the match';
                            result = JSON.parse(read(api.cr_web_result(+left)));
                        }
                        // SimpleWeb reads a two-byte status from the close payload.
                        socket.close(1000);
                    }
                } catch { fail(); }
            };
            // Flush shorter bursts and run the clock through a downlink stall.
            timer = setInterval(() => {
                if (!received || socket.readyState !== WebSocket.OPEN) return;
                try {
                    phase = 'advancing prediction';
                    if (api.cr_web_poll(performance.now()) !== 1) throw Error();
                    drain();
                } catch { fail(); }
            }, 4);
        });
        await connect();
        if (!result && slot === 3) {
            phase = 'resuming the local room';
            await new Promise(ok => setTimeout(ok, 1000));
            await connect();
        }
        return { result };
    } catch {
        return { failure: 'Browser failed while ' + phase + ' after ' + received + ' messages.' };
    } finally {
        clearInterval(timer);
        socket?.close(1000);
        window.Purr?.dispose?.();
    }
}

// Chromium's debugging pipe uses NUL-delimited JSON on descriptors 3 and 4.
// No debugging port, room ticket in the URL or page result endpoint.
async function run(child, origin, config) {
    let id = 0, pending = '', sessionId, navigated = false;
    const answers = new Map(), loaded = Promise.withResolvers();
    function ask(method, params = {}) {
        const answer = Promise.withResolvers();
        answers.set(++id, answer);
        child.stdio[3].write(JSON.stringify({ id, method, params, sessionId }) + '\0');
        return answer.promise;
    }
    child.stdio[4].setEncoding('utf8').on('data', data => {
        pending += data;
        for (let end; (end = pending.indexOf('\0')) >= 0;) {
            const message = JSON.parse(pending.slice(0, end));
            pending = pending.slice(end + 1);
            const answer = answers.get(message.id);
            if (answer) {
                answers.delete(message.id);
                if (message.error) answer.reject(Error('Browser control failed.'));
                else answer.resolve(message.result);
            } else if (message.sessionId === sessionId) {
                if (message.method === 'Page.frameNavigated' && message.params.frame.url === origin + '/') navigated = true;
                if (navigated && message.method === 'Page.loadEventFired') loaded.resolve();
            }
        }
    });
    const { targetId } = await ask('Target.createTarget', { url: 'about:blank' });
    ({ sessionId } = await ask('Target.attachToTarget', { targetId, flatten: true }));
    await ask('Page.enable');
    const page = await ask('Page.navigate', { url: origin + '/' });
    if (page.errorText) throw Error('Could not load the local browser test page.');
    await loaded.promise;
    const { result } = await ask('Runtime.evaluate', {
        expression: `location.origin === ${JSON.stringify(origin)} && (${play})(${JSON.stringify(config)})`,
        awaitPromise: true, returnByValue: true
    });
    if (!result?.value?.result) throw Error(result?.value?.failure || 'Browser returned no result.');
    return result.value.result;
}

export async function browserPeer({ port, slot, players, seed, hello, adaptive, impair, interrupt, script, savedBuild, signal }) {
    signal?.throwIfAborted();
    if (!Number.isInteger(port) || port < 1 || port > 65535) throw Error('Invalid loopback port.');
    const browser = resolveBrowser();
    if (!browser) throw Error('Set PURR_BROWSER to Chrome or Edge to run the local browser trial.');
    const suffix = savedBuild ? '_baseline_' + savedBuild : '';
    const wasm = await readFile(resolve(build, 'bin/purr_platform_consensus_browser' + suffix + '.wasm'));
    const runtime = await readFile(new URL('../../web/purr.js', import.meta.url));
    const server = createServer((request, response) => {
        response.setHeader('Cross-Origin-Opener-Policy', 'same-origin');
        response.setHeader('Cross-Origin-Embedder-Policy', 'require-corp');
        response.setHeader('Cache-Control', 'no-store');
        if (request.url === '/') {
            response.setHeader('Content-Security-Policy', "default-src 'none'; script-src 'self' 'wasm-unsafe-eval'; " +
                "worker-src blob:; frame-ancestors 'none'; connect-src 'self' ws://" + loopback + ':' + port);
            response.writeHead(200, { 'Content-Type': 'text/html' }).end('<!doctype html><title>Local match</title>');
        } else if (request.url === '/race.wasm') response.writeHead(200, { 'Content-Type': 'application/wasm' }).end(wasm);
        else if (request.url === '/purr.js') response.writeHead(200, { 'Content-Type': 'text/javascript' }).end(runtime);
        else response.writeHead(404).end();
    });
    const profile = await mkdtemp(resolve(build, 'consensus-profile-'));
    const cancel = AbortSignal.any([AbortSignal.timeout(25000), ...(signal ? [signal] : [])]);
    let child, closed;
    try {
        cancel.throwIfAborted();
        server.listen(0, loopback);
        await once(server, 'listening', { signal: cancel });
        const origin = 'http://' + loopback + ':' + server.address().port;
        child = spawn(browser, [
            '--headless', '--mute-audio', '--no-first-run', '--no-default-browser-check', '--disable-extensions',
            '--disable-background-networking', '--disable-component-update', '--disable-sync', '--no-proxy-server',
            '--host-resolver-rules=MAP * ~NOTFOUND, EXCLUDE 127.0.0.1', '--disable-background-timer-throttling',
            '--remote-debugging-pipe', '--user-data-dir=' + profile, 'about:blank'
        ], { windowsHide: true, stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'] });
        const failed = Promise.withResolvers();
        closed = new Promise(done => child.once('close', () => {
            failed.reject(Error('Browser closed before reporting its result.'));
            done();
        }));
        child.once('error', failed.reject);
        for (const pipe of child.stdio.slice(3)) pipe.on('error', failed.reject);
        cancel.addEventListener('abort', () => failed.reject(cancel.reason), { once: true });
        return await Promise.race([failed.promise,
            run(child, origin, { port, slot, players, seed, hello, adaptive, impair, interrupt, script,
                size: wasm.length })]);
    } finally {
        server.close();
        server.closeAllConnections();
        if (child?.pid && child.exitCode === null) {
            child.stdio[3].end(JSON.stringify({ id: 100, method: 'Browser.close' }) + '\0');
            const kill = setTimeout(() => child.kill('SIGKILL'), 3000);
            await closed;
            clearTimeout(kill);
        }
        if (dirname(profile) === build) await rm(profile, { recursive: true, force: true, maxRetries: 5 });
    }
}
