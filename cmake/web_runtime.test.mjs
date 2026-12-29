import test from 'node:test';
import assert from 'node:assert/strict';
import { readFile, writeFile, mkdir, mkdtemp, rm } from 'node:fs/promises';
import { resolve, join, dirname, basename } from 'node:path';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';
import { gzipSync, gunzipSync } from 'node:zlib';
import vm from 'node:vm';

const root = fileURLToPath(new URL('../', import.meta.url));
const run = (path, args) => spawnSync(process.execPath, [resolve(root, path), ...args], { cwd: root, encoding: 'utf8' });
const release = await readFile(resolve(root, 'platform/web/purr.release.js'), 'utf8');
const context = vm.createContext({ location: { hash: '#download' } });
await vm.runInContext(release, context);

test("the program's first frame is the page's, and each says when the next one is wanted", async () => {
    const source = await readFile(resolve(root, 'platform/web/purr.js'), 'utf8');
    const begin = source.indexOf('    function frame() {');
    const end = source.indexOf('\n    const platform = {', begin);
    assert.ok(begin >= 0 && end > begin);
    const page = () => {
        const calls = { frames: 0, shown: 0, scheduled: 0, beats: 0, failed: [] };
        const made = vm.runInNewContext(`(() => {
            let stopped = false, looping = true, heartbeat = null, nextFrame = 0, seconds = 0, thrown = null;
            let shown = () => { calls.shown++; };
            class Exit {}
            const exports = { purr_web_frame() { calls.frames++; if (thrown) throw thrown; return seconds; } };
            const fail = error => { calls.failed.push(error); };
            const scheduleFrame = () => { calls.scheduled++; }, beat = () => { calls.beats++; };
            ${source.slice(begin, end)}
            return { frame, Exit, state: () => ({ looping, nextFrame, waiting: !!shown }),
                     set(values) {
                         if ('stopped' in values) stopped = values.stopped;
                         if ('heartbeat' in values) heartbeat = values.heartbeat;
                         if ('seconds' in values) seconds = values.seconds;
                         if ('thrown' in values) thrown = values.thrown;
                     } };
        })()`, { calls });
        return { calls, ...made };
    };
    const p = page();
    assert.equal(p.state().waiting, true, 'nothing ran yet');
    p.set({ seconds: 0.0164 });
    p.frame();
    assert.equal(p.calls.shown, 1, "the program's first frame is what Purr.start() promised");
    assert.equal(p.state().waiting, false);
    assert.equal(p.state().nextFrame, 17, 'a timer rounded down would come before the tick');
    assert.equal(p.calls.scheduled, 1);
    p.set({ seconds: 0 });
    p.frame();
    assert.equal(p.calls.shown, 1, 'said once');
    assert.equal(p.state().nextFrame, 0);
    p.set({ heartbeat: {} });
    p.frame();
    assert.deepEqual([p.calls.scheduled, p.calls.beats], [2, 1], "a hidden page's frames come from its worker");
    p.set({ stopped: true });
    p.frame();
    assert.equal(p.calls.frames, 3, 'a stopped program runs no frame');
    assert.equal(p.state().looping, false);

    const left = page();
    left.set({ thrown: new left.Exit() });
    left.frame();
    assert.deepEqual([left.state().looping, left.calls.failed.length, left.calls.shown], [false, 0, 0], 'exit() ends the loop, and is no mistake');
    const broke = page();
    broke.set({ thrown: new Error('controlled failure') });
    broke.frame();
    assert.deepEqual([broke.state().looping, broke.calls.failed.length, broke.calls.scheduled], [false, 1, 0]);
});

test('web loader reports what it downloaded without repeating unchanged progress', async () => {
    const source = await readFile(resolve(root, 'platform/web/purr.js'), 'utf8');
    const begin = source.indexOf("    const loader = document.getElementById('purr-loading');");
    const end = source.indexOf('\n    // A program that ended', begin);
    assert.ok(begin >= 0 && end > begin);
    const text = {}, bar = { classList: { toggle() {} }, firstElementChild: { style: {} } };
    const events = [];
    const progress = vm.runInNewContext(`(() => { ${source.slice(begin, end)}; return progress; })()`, {
        document: { getElementById: () => ({
            querySelector: id => id === '#purr-loading-text' ? text : bar,
            classList: { add() {} }, remove() {},
        }) },
        config: { onProgress: event => events.push(event) }, printErr() {}, setTimeout() {},
    });
    progress('download', 1048576, 4194304);
    assert.equal(text.textContent, 'Loading 1.0 / 4.0 MB');
    assert.equal(bar.firstElementChild.style.width, '25%');
    progress('download', 1048576, 4194304);
    assert.equal(events.length, 1, 'unchanged counts do not keep announcing a status');
    progress('download', 3145728, 4194304);
    assert.equal(text.textContent, 'Loading 3.0 / 4.0 MB');
    progress('compile');
    assert.equal(text.textContent, 'Preparing game');
    progress('start');
    assert.equal(text.textContent, 'Starting');
    progress('done');
    progress('download', 0, 3);
    assert.equal(events.at(-1).stage, 'done', "nothing reopens the loading that's over");
});

// What purr.js reads of the page's configuration when the program is released: its arguments and relay
const settling = async () => {
    const source = await readFile(resolve(root, 'platform/web/purr.js'), 'utf8');
    const begin = source.indexOf('    const address = new URLSearchParams(location.search);');
    const end = source.indexOf('\n    // `Purr.wait`', begin);
    assert.ok(begin >= 0 && end > begin, 'the production argument assembly is present');
    return source.slice(begin, end);
};

test("the page's address reaches WASI argv once and leaves the page's own arguments alone", async () => {
    const block = await settling();
    const args = (search, configured = []) => {
        const config = { arguments: [...configured] };
        const encoded = vm.runInNewContext(`(() => { ${block}\nsettle();\nreturn args; })()`, {
            config, location: { search }, URLSearchParams, encoder: new TextEncoder(),
        });
        assert.deepEqual(config.arguments, configured, 'page-owned arguments remain unchanged');
        return Array.from(encoded, bytes => {
            assert.equal(bytes[bytes.length - 1], 0, 'each WASI argument is NUL terminated');
            return Buffer.from(bytes).subarray(0, bytes.length - 1).toString('utf8');
        });
    };
    assert.deepEqual(args(''), ['program']);
    assert.deepEqual(args('?hosting'), ['program'], 'an unrelated query starts no match');
    assert.deepEqual(args('?host'), ['program', '--host']);
    assert.deepEqual(args('?join=K7QF2M%2F0'), ['program', '--join', 'K7QF2M/0']);
    assert.deepEqual(args('?join=K7-QF 2M!'), ['program', '--join', 'K7QF2M'], 'a code is letters and digits');
    assert.deepEqual(args('?host&join=K7QF2M'), ['program', '--join', 'K7QF2M'], 'a code wins over hosting');
    assert.deepEqual(args('?host', ['--join', 'CUSTOM/0']), ['program', '--join', 'CUSTOM/0'],
        "the page's own match selection wins");
    assert.deepEqual(args('?latency=80&latency=90&loss=5'), ['program', '--latency', '80', '--loss', '5'],
        'repeated query keys add one option');
    assert.deepEqual(args('?latency=80&jitter=10', ['--latency', '20']), ['program', '--latency', '20', '--jitter', '10'],
        'an explicit page argument is not duplicated');
});

test("a page that waits sets its arguments, relay and project until it releases the program", async () => {
    const block = await settling();
    // Through JSON: what the page's context made, compared as plain values
    const run = (config, search, late) => JSON.parse(JSON.stringify(vm.runInNewContext(`(() => { ${block}
        late(config);
        settle();
        const first = { words: [...words], relayUrl, onPurrLay, projectKey };
        config.arguments = ['--join', 'TOOLATE'];
        config.relay = 'wss://too-late.test';
        config.projectKey = 'TOOLATE';
        settle();
        return { first, again: { words: [...words], relayUrl, onPurrLay, projectKey } };
    })()`, { config, late, location: { search }, URLSearchParams, encoder: new TextEncoder() })));

    // Unity's WebGL player: purr-game.js runs with nothing set, and the runner sets them before Purr.start()
    const unity = run({ wait: true }, '?join=ADDRESS&latency=80', config => {
        config.arguments = ['--join', 'RUNNER'];
        config.relay = 'https://relay.test/';
        config.projectKey = 'RUNNERKEY';
    });
    assert.deepEqual(unity.first.words, ['--join', 'RUNNER', '--latency', '80'], "the runner's arguments, first and winning");
    assert.equal(unity.first.relayUrl, 'https://relay.test/');
    assert.equal(unity.first.onPurrLay, true, 'an http(s) relay is a PurrLay balancer');
    assert.equal(unity.first.projectKey, 'RUNNERKEY');
    assert.deepEqual(unity.again, unity.first, 'what the program started with stays');

    const own = run({}, '', config => { config.relay = 'ws://relay.test'; });
    assert.equal(own.first.onPurrLay, false, "a ws(s) relay is one of Purr's own");
    assert.deepEqual(own.first.words, []);
    const plain = run({ arguments: ['--host'] }, '?join=ADDRESS', () => {});
    assert.deepEqual(plain.first.words, ['--host'], 'a page that set them first is as before');
    assert.equal(plain.first.relayUrl, 'https://purrtransport.purrservers.com', "PurrLay's balancer by default");
});

// A real wasm module with shared env.memory. _start spawns a worker then calls
// purr.run(0). Each purr_web_frame increments the first byte in memory.
function lifecycleProgram() {
    const name = s => [s.length, ...Buffer.from(s)];
    const block = bytes => [bytes.length, ...bytes];
    return Buffer.from([
        0, 97, 115, 109, 1, 0, 0, 0,
        1, ...block([4, 96, 1, 127, 1, 127, 96, 1, 127, 0, 96, 0, 0, 96, 0, 1, 127]),
        2, ...block([3, ...name('env'), ...name('memory'), 2, 3, 1, 1,
            ...name('wasi'), ...name('thread-spawn'), 0, 0, ...name('purr'), ...name('run'), 0, 1]),
        3, ...block([4, 2, 3, 0, 0]),
        7, ...block([5, ...name('memory'), 2, 0, ...name('_start'), 0, 2, ...name('purr_web_frame'), 0, 3,
            ...name('purr_page_buffer'), 0, 4, ...name('purr_native_call'), 0, 5]),
        10, ...block([4, ...block([0, 65, 0, 16, 0, 26, 65, 0, 16, 1, 11]),
            ...block([0, 65, 0, 65, 0, 45, 0, 0, 65, 1, 106, 58, 0, 0, 65, 0, 11]),
            // Scratch starts at 32. Write the method id to the result pointer in its first slot.
            ...block([0, 65, 32, 11]), ...block([0, 65, 32, 40, 2, 0, 32, 0, 54, 2, 0, 65, 1, 11])]),
    ]).toString('base64');
}

for (const variant of ['debug', 'release']) test(variant + ': Godot Web close and reopen leave no ticking runtimes', async () => {
    const source = variant === 'release' ? release : await readFile(resolve(root, 'platform/web/purr.js'), 'utf8');
    const gd = await readFile(resolve(root, 'godot/addons/purr/runtime/purr_web_simulation.gd'), 'utf8');
    const bridge = gd.split('const _JS_BRIDGE := """')[1].split('"""')[0].replaceAll('\\\\', '\\');
    const workers = new Set(), urls = new Set(), listeners = new Set();
    const document = {
        hidden: false, getElementById: () => null,
        addEventListener(type, fn) { assert.equal(type, 'visibilitychange'); listeners.add(fn); },
        removeEventListener(type, fn) { assert.equal(type, 'visibilitychange'); listeners.delete(fn); },
    };
    const Purr = { wait: true, pageFrames: true };
    const page = vm.createContext({
        document, Purr, PURR_PROGRAM: lifecycleProgram(), crossOriginIsolated: true, location: { search: '' },
        TextEncoder, TextDecoder, URLSearchParams, Blob, performance, atob, console,
        URL: {
            createObjectURL(blob) { urls.add(blob); return blob; },
            revokeObjectURL(blob) { assert.ok(urls.delete(blob)); },
        },
        Worker: class {
            constructor(url) { assert.ok(urls.has(url)); workers.add(this); }
            postMessage() {}
            terminate() { assert.ok(workers.delete(this)); }
        },
    });
    page.window = page;
    vm.runInContext(source, page);
    vm.runInContext(bridge, page);
    const host = page.__purrGodot;
    await new Promise(setImmediate);
    const input = Buffer.alloc(28);
    input.writeUInt32LE(24);
    assert.deepEqual([...host.native(42, Buffer.alloc(4).toString('base64'), [[0, 4, -1, 4, 3]])], [42, 0, 0, 0]);
    assert.equal(Purr.exports(), null);
    assert.equal(workers.size, 0);
    for (let i = 0; i < 100; ++i) {
        document.hidden = false;
        assert.equal(host.start([], ''), '');
        assert.match(host.start([], ''), /close/);
        if (i % 5 === 0) { // Cancel startup before WebAssembly is ready.
            host.close();
            await new Promise(setImmediate);
        } else {
            await new Promise(setImmediate);
            assert.equal(listeners.size, 1);
            assert.equal(workers.size, 1);
            const bytes = new Uint8Array(Purr.memory().buffer);
            assert.equal(bytes[0], 0);
            Purr.frame();
            for (const hidden of [true, false, true]) {
                document.hidden = hidden;
                for (const fn of listeners) fn();
                assert.equal(workers.size, hidden ? 2 : 1);
                assert.equal(urls.size, 1);
                if (hidden) [...workers].at(-1).onmessage();
            }
            assert.equal(bytes[0], 3);
            host.close();
            Purr.frame();
            assert.equal(bytes[0], 3);
        }
        host.close();
        assert.equal(Purr.memory(), null);
        assert.equal(Purr.exports(), null);
        assert.equal(workers.size + listeners.size + urls.size, 0);
    }
});

for (const variant of ['debug', 'release']) test(variant + ': a page without threads says why once, and what to change', async () => {
    const source = variant === 'release' ? release : await readFile(resolve(root, 'platform/web/purr.js'), 'utf8');
    const warned = async page => {
        const said = [], errors = [];
        const Purr = { wait: true, pageFrames: true, printErr: line => errors.push(line) };
        const made = vm.createContext({
            document: { hidden: false, getElementById: () => null, addEventListener() {}, removeEventListener() {} },
            Purr, PURR_PROGRAM: lifecycleProgram(), TextEncoder, TextDecoder, URLSearchParams, Blob, URL, performance, atob,
            console: { log() {}, error: line => errors.push(line), warn: line => said.push(line) },
            crossOriginIsolated: false, isSecureContext: true, ...page,
            location: { search: '', protocol: 'https:', ...page.location },
        });
        vm.runInContext(source, made);
        for (let i = 0; i < 100 && !Purr.host?.workers; i++) await new Promise(setImmediate);
        for (let i = 0; i < 5; i++) await new Promise(setImmediate);
        assert.deepEqual(errors, [], 'the game still loads');
        return said;
    };
    const headers = /Cross-Origin-Opener-Policy: same-origin and Cross-Origin-Embedder-Policy: require-corp/;
    assert.deepEqual(await warned({ crossOriginIsolated: true }), [], 'a page with threads says nothing');
    for (const [page, why] of [
        [{}, /can't start outside a match\. Serve this page with the headers .*look for a SharedArrayBuffer option/],
        [{ isSecureContext: false, location: { protocol: 'http:' } }, /on http:\/\/\. Serve it over https:\/\/ or from localhost/],
        [{ isSecureContext: false, location: { protocol: 'file:' } }, /opened from disk\. Serve its folder/],
        [{ parent: {} }, /in a frame\. .*allow="cross-origin-isolated"\. .*look for a SharedArrayBuffer option/],
    ]) {
        const said = await warned(page);
        assert.equal(said.length, 1, said.join('\n'));
        assert.match(said[0], /^purr: this page has no shared memory \(SharedArrayBuffer\), so the game runs on one thread/);
        assert.match(said[0], why);
        assert.match(said[0], headers);
    }
});

test('checked-in runtime matches sources without loading minifier dependencies', () => {
    const result = run('cmake/web_runtime.mjs', ['--check']);
    assert.equal(result.status, 0, result.stderr);
    assert.match(release, /MIT License/);
    assert.match(release, /Copyright \(c\) 2026 Arjun Barrett/);
    assert.doesNotMatch(release, /<purr run>|EventSource|\/__purr\/build|debug_line_str/);
});

test('synchronous release decoder preserves bytes and checks gzip corruption', () => {
    for (const input of [Buffer.alloc(0), Buffer.from('a'), Buffer.alloc(32768, 42),
        Buffer.from(Array.from({ length: 65537 }, (_, i) => (i * 17 + (i >>> 7)) & 255))]) {
        for (const level of [0, 1, 9]) {
            const gzip = gzipSync(input, { level });
            assert.deepEqual(Buffer.from(context.PurrInflate.gunzip(gzip)), input);
            const wrongCRC = Buffer.from(gzip);
            wrongCRC[wrongCRC.length - 8] ^= 1;
            assert.throws(() => context.PurrInflate.gunzip(wrongCRC), /checksum/);
            const wrongSize = Buffer.from(gzip);
            wrongSize.writeUInt32LE(input.length + 1, wrongSize.length - 4);
            assert.throws(() => context.PurrInflate.gunzip(wrongSize), /length/);
            assert.throws(() => context.PurrInflate.gunzip(gzip.subarray(0, 9)), /truncated/);
        }
    }
    const malformed = Buffer.alloc(18);
    malformed[0] = 31;
    malformed[1] = 139;
    assert.throws(() => context.PurrInflate.gunzip(malformed), /gzip/);
});

test('page generation leaves debug payloads raw and compresses profitable release payloads', async () => {
    const base = resolve(root, 'build/web-runtime-tests');
    await mkdir(base, { recursive: true });
    const work = await mkdtemp(join(base, 'page-'));
    // Every removal is restricted to the fresh directory this test created.
    assert.equal(dirname(work), base);
    assert.ok(basename(work).startsWith('page-'));
    try {
        const wasm = Buffer.concat([Buffer.from([0, 97, 115, 109, 1, 0, 0, 0]), Buffer.alloc(4096, 23)]);
        const pack = Buffer.alloc(4096, 91);
        await writeFile(join(work, 'game.wasm'), wasm);
        await writeFile(join(work, 'game.pack'), pack);
        await writeFile(join(work, 'shell.html'), '<html><body>{{{ SCRIPT }}}</body></html>');
        for (const optimized of [false, true]) {
            const result = run('cmake/web_page.mjs', [join(work, 'game.wasm'), join(work, 'shell.html'),
                resolve(root, optimized ? 'platform/web/purr.release.js' : 'platform/web/purr.js'),
                join(work, 'game.html'), join(work, 'game.pack'), ...(optimized ? ['--release'] : [])]);
            assert.equal(result.status, 0, result.stderr);
            const page = await readFile(join(work, 'game.html'), 'utf8');
            for (const [name, expected] of [['PURR_PROGRAM', wasm], ['PURR_PACK', pack]]) {
                const encoded = page.match(new RegExp(`const ${name} = "([^"]+)";`));
                assert.ok(encoded);
                const bytes = Buffer.from(encoded[1], 'base64');
                assert.equal(bytes[0] === 31 && bytes[1] === 139, optimized);
                assert.deepEqual(optimized ? gunzipSync(bytes) : bytes, expected);
            }
            assert.equal(page.includes('MIT License'), optimized);
            assert.doesNotMatch(page, /<purr run>|\/__purr\/build/);
        }
        // An incompressible small payload stays raw, even in a release page.
        const small = Buffer.from([0, 97, 115, 109, 1, 0, 0, 0]);
        await writeFile(join(work, 'game.wasm'), small);
        const result = run('cmake/web_page.mjs', [join(work, 'game.wasm'), join(work, 'shell.html'),
            resolve(root, 'platform/web/purr.release.js'), join(work, 'small.html'), '--release']);
        assert.equal(result.status, 0, result.stderr);
        const page = await readFile(join(work, 'small.html'), 'utf8');
        assert.deepEqual(Buffer.from(page.match(/const PURR_PROGRAM = "([^"]+)";/)[1], 'base64'), small);
        assert.doesNotMatch(page, /const PURR_PACK/);
    } finally {
        await rm(work, { recursive: true, force: true });
    }
});
