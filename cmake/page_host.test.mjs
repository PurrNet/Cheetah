// The page's one way into a running game (platform/web/purr.js, `Purr.host`), and what Unity's and Godot's glue and
// @purrnet/cheetah make of it.
//   node --test cmake/page_host.test.mjs
import assert from 'node:assert/strict';
import { test } from 'node:test';
import { godotPage, page, pageHost, pageProgram, unityPage } from './page_host.mjs';

const base64 = bytes => Buffer.from(bytes).toString('base64');

test('what the packet carries is both of its halves, whatever the last call left in the buffer', () => {
    let heard = null;
    const program = pageProgram({
        purr_page_command: () => 1,
        purr_page_view_want(at, types, prefabs) {
            const words = types + 63 >>> 6, view = new DataView(program.memory.buffer);
            const read = (from, n) => Array.from({ length: n }, (_, i) => view.getBigUint64(at + (from + i) * 8, true));
            heard = at ? { match: read(0, words), local: read(words, words), prefabs: read(words * 2, prefabs + 63 >>> 6) } : null;
        },
    });
    const window = { Purr: { host: pageHost(program) } };
    const left = () => window.Purr.host.command(0, 0, 0, 0, 0, new Uint8Array(256).fill(0xff));

    const godot = godotPage(window), bits = new Uint8Array(new BigUint64Array([5n, 1n]).buffer);
    left();
    godot(`window.Purr.host.viewWant(70, window.__purrGodot.bytes('${base64(bits)}'), null, 0, null)`);
    assert.deepEqual(heard, { match: [5n, 1n], local: [0n, 0n], prefabs: [] });
    godot('window.Purr.host.viewWant(0, null, null, 0, null)');
    assert.equal(heard, null, 'all of the match');

    left();
    const { library, HEAPU8 } = unityPage(window);
    HEAPU8.set(new Uint8Array(new BigUint64Array([5n, 1n, 6n, 2n, 9n]).buffer), 512);
    library.PurrWebViewWant(512, 70, 3);
    assert.deepEqual(heard, { match: [5n, 1n], local: [6n, 2n], prefabs: [9n] });
});

test('a long answer of the console comes whole', () => {
    const program = pageProgram({
        purr_page_console(line) {
            const bytes = new Uint8Array(program.memory.buffer);
            assert.equal(bytes[line], 'h'.charCodeAt(0));
            bytes.fill('a'.charCodeAt(0), 4096, 24096)[24096] = 0;
            return 4096;
        },
    });
    const window = { Purr: { host: pageHost(program) } };
    assert.equal(godotPage(window)('window.Purr.host.console("help", 0)').length, 20000);
    const unity = unityPage(window);
    assert.equal(unity.UTF8ToString(unity.library.PurrWebConsole(unity.write(512, 'help'), 0)).length, 20000);
});

test("where the time went comes in bytes, of a development build's program alone", () => {
    const asked = [];
    const program = pageProgram({
        purr_page_profile: on => { asked.push(on); },
        purr_page_profile_window(seconds) {
            asked.push(seconds);
            if (!seconds) return 0; // Before there is any
            new Uint8Array(program.memory.buffer).set([1, 0, 0, 0, 9], 4096);
            return 4096;
        },
        purr_page_profile_window_size: () => 5,
    });
    const window = { Purr: { host: pageHost(program) } };
    window.Purr.host.ask('profile', 1);
    assert.deepEqual([...window.Purr.host.profileWindow(5)], [1, 0, 0, 0, 9]);
    assert.equal(window.Purr.host.profileWindow(0), null);
    assert.deepEqual(asked, [1, 5, 0]);
    assert.equal(pageHost(pageProgram({})).profileWindow(1), null);
});

// A compiled method (purr/native.h) that adds each value of its first buffer to its second's, and gives how many there were
function adder(grows) {
    const program = pageProgram({
        purr_native_call(id, base, count) {
            if (id !== 7) return 0;
            if (grows) program.memory.grow(1);
            const view = new DataView(program.memory.buffer), at = i => view.getUint32(base + i * 24, true), n = view.getInt32(base + 24 + 8, true);
            assert.equal(count, 3);
            for (let i = 0; i < n; i++) view.setFloat32(at(2) + i * 4, view.getFloat32(at(2) + i * 4, true) + view.getFloat32(at(1) + i * 4, true), true);
            view.setInt32(at(0), n, true);
            return 1;
        },
    });
    return program;
}
const slot = (data, count, shape) => ({ data: data && new Uint8Array(data.buffer, data.byteOffset, data.byteLength), count, stride: 4, shape });

for (const grows of [false, true]) test(`a compiled method's results come back${grows ? " when the program's memory grows in the call" : ''}`, () => {
    const window = { Purr: { host: pageHost(adder(grows)) } };
    const result = new Int32Array(1), from = new Float32Array([1, 2, 3]), to = new Float32Array([10, 20, 30]);
    assert.equal(window.Purr.host.native(7, [slot(result, -1, 3), slot(from, 3, 5), slot(to, 3, 5)]), 1);
    assert.deepEqual([result[0], ...to, ...from], [3, 11, 22, 33, 1, 2, 3]);
    assert.equal(window.Purr.host.native(8, []), 0, 'a method the program has not');

    const godot = godotPage(window), frame = Buffer.alloc(4 + 12 + 12);
    [1, 2, 3, 10, 20, 30].forEach((x, i) => frame.writeFloatLE(x, 4 + i * 4));
    const out = Buffer.from(godot(`window.__purrGodot.native(7, '${frame.toString('base64')}', [[0,4,-1,4,3],[4,12,3,4,5],[16,12,3,4,5]])`));
    assert.deepEqual([out.readInt32LE(0), out.readFloatLE(16), out.readFloatLE(24)], [3, 11, 33]);

    const { library, HEAPU32, HEAP32, HEAPU8 } = unityPage(window), floats = new Float32Array(HEAPU8.buffer);
    floats.set([1, 2, 3, 10, 20, 30], 256);
    [[768, -1, 3], [1024, 3, 5], [1036, 3, 5]].forEach(([at, count, shape], i) => {
        HEAPU32.set([at, 0, count >>> 0, 4, shape, 0], 128 + i * 6);
    });
    assert.equal(library.PurrWebNative(7, 512, 3), 1);
    assert.deepEqual([HEAP32[192], floats[259], floats[261]], [3, 11, 33]);
});

test('buffers that share bytes share them in the call, and a call takes so much', () => {
    const both = new Float32Array([1, 2, 3, 4]), result = new Int32Array(1);
    const host = pageHost(adder(true));
    // Its second buffer is the first's, from its second value on: each sum is in the next one
    assert.equal(host.native(7, [slot(result, -1, 3), slot(both.subarray(0, 3), 3, 5), slot(both.subarray(1), 3, 5)]), 1);
    assert.deepEqual([...both], [1, 3, 6, 10]);
    const large = new Float32Array(17 << 20);
    assert.equal(host.native(7, [slot(result, -1, 3), slot(large, large.length, 5), slot(large, large.length, 5)]), -2);
});

test('settings said before the program is there are given with its first frame, the last of each', () => {
    const calls = [];
    let there = false;
    const heard = name => (...values) => { calls.push([name, ...values]); };
    const program = pageProgram({ purr_page_travel_keep: heard('keep'), purr_page_tick_rate: heard('rate'), purr_page_frame_info: heard('frame') });
    const host = pageHost(() => there ? program : null);
    host.keep('travel_keep', 3);
    host.keep('tick_rate', 60);
    host.keep('travel_keep', 5);
    assert.equal(host.frame(0, 4, 2), true);
    assert.equal(host.ask('tick_rate', 1), null, 'no program to ask');
    there = true;
    host.keep('tick_rate', 30); // Newer than the one that waits
    host.frame(0, 4, 2);
    host.frame(0, 4, 2);
    assert.deepEqual(calls, [['rate', 30], ['keep', 5], ['frame', 0, 4, 2], ['frame', 0, 4, 2]]);
});

test("what a Godot page shows is asked for and comes in bytes, and Unity's asks for events again by their places", () => {
    const asked = [];
    let steps = 0;
    const program = pageProgram({
        purr_page_shown_follow(at, size, flags) { asked.push([...new Uint8Array(program.memory.buffer, at, size), flags]); return 1; },
        purr_page_shown_step() {
            new Uint8Array(program.memory.buffer).set([7, 8, 9], 4096);
            return steps++ ? 0 : 4096;
        },
        purr_page_shown_step_size: () => 3,
        purr_page_hear_again: (at, size) => { asked.push([...new Uint32Array(program.memory.buffer, at, size / 4)]); },
    });
    const window = { Purr: { host: pageHost(program) } }, godot = godotPage(window);
    assert.equal(godot(`window.Purr.host.ask('shown_follow', window.__purrGodot.bytes('${base64([4, 5, 6])}'), 2)`), 1);
    assert.deepEqual([...godot('window.Purr.host.shownStep()')], [7, 8, 9]);
    assert.equal(godot('window.Purr.host.shownStep()'), null, 'a frame with nothing of the match');
    const { library, HEAPU32 } = unityPage(window);
    HEAPU32.set([3, 9], 128);
    library.PurrWebHearAgain(512, 2);
    assert.deepEqual(asked, [[4, 5, 6, 2], [3, 9]]);
    window.Purr.host = pageHost(pageProgram()); // A game that shows nothing in Godot has neither
    assert.deepEqual([godot("window.Purr.host.ask('shown_follow', new Uint8Array(1), 2)"), godot('window.Purr.host.shownStep()')], [null, null]);
});

test('text and bytes go in for a call to read, and too many are refused', () => {
    let seen = null;
    const program = pageProgram({
        purr_page_request(kind, at, port) {
            const bytes = new Uint8Array(program.memory.buffer);
            seen = [kind, at && new TextDecoder().decode(bytes.slice(at, bytes.indexOf(0, at))), port];
            return 1;
        },
        purr_page_replay: (at, size) => { seen = [new Uint8Array(program.memory.buffer)[at + size - 1], size]; return 1; },
    });
    const host = pageHost(program);
    assert.equal(host.ask('request', 2, 'K7QF2M é', 9), 1);
    assert.deepEqual(seen, [2, 'K7QF2M é', 9]);
    host.ask('request', 5, 0, 0);
    assert.deepEqual(seen, [5, 0, 0]);
    host.ask('replay', new Uint8Array([4, 5, 6]));
    assert.deepEqual(seen, [6, 3]);
    seen = null;
    assert.equal(host.ask('replay', new Uint8Array(host.work.most)), 0);
    assert.equal(seen, null);
});

test('a program that stops for a fault says why in every page, once and from then on', async () => {
    const program = pageProgram({
        purr_web_frame() { if (++program.frames === 2) throw new WebAssembly.RuntimeError('divide by zero'); return 0.01; },
        purr_page_view: () => 4096, purr_page_view_size: () => 48, purr_native_call: () => 1, frames: 0,
    });
    const aborted = [];
    const { window, Purr } = await page(program, { onAbort: (error, failure) => aborted.push(failure) });
    const unity = unityPage(window), godot = godotPage(window);
    assert.equal(godot('window.__purrGodot.start([], "")'), '');
    await new Promise(setImmediate);
    assert.equal(unity.library.PurrWebFrame(0, 0, 4, 1, 1), 0);
    assert.equal(unity.library.PurrWebFailure(), 0);
    assert.equal(godot('window.Purr.host.view()').length, 48);

    assert.equal(unity.library.PurrWebFrame(0, 0, 4, 1, 1), -1);
    const said = unity.UTF8ToString(unity.library.PurrWebFailure());
    assert.match(said, /^the game's program failed: the browser stopped it: divide by zero\n/);
    assert.equal(godot('window.Purr.host.failure().message'), said);
    assert.equal(godot('window.Purr.host.frame(0, 1, 1, null)'), false);
    assert.equal(godot('window.Purr.host.view()'), null);
    assert.equal(Purr.host.native(1, []), -3);
    assert.deepEqual([aborted.length, aborted[0].message, program.frames], [1, said, 2]);
});

test('...and so does one that stops in a call between two frames', async () => {
    const program = pageProgram({ purr_page_command() { throw new WebAssembly.RuntimeError('unreachable'); } });
    const { window, Purr } = await page(program);
    assert.equal(godotPage(window)('window.__purrGodot.start([], "")'), '');
    await new Promise(setImmediate);
    assert.equal(Purr.host.command(0, 0, 0, 0, 0, new Uint8Array(8)), null);
    assert.match(Purr.host.failure().message, /it stopped without a reason \(wasm trap `unreachable`\)/);
    assert.equal(Purr.host.frame(0, 1, 1), false);
    assert.equal(Purr.host.ready(), false);
});

// The runtime says why before it stops itself, and before a fault of the browser's it only warned of something else
for (const [name, warning, error, reason] of [
    ['its own words where it stopped itself', 'purr: out of memory:\n  a list of 9 GB\n', new WebAssembly.RuntimeError('unreachable'), 'out of memory:\n  a list of 9 GB'],
    ["the browser's where that did", 'purr: SendPacket: frame takes 606 bytes\n', new WebAssembly.RuntimeError('memory access out of bounds'), 'the browser stopped it: memory access out of bounds'],
    ["the browser's where it called too deep", 'purr: SendPacket: frame takes 606 bytes\n', new RangeError('Maximum call stack size exceeded'), 'Maximum call stack size exceeded'],
]) test(`the reason a program stopped is ${name}`, async () => {
    const program = pageProgram({ purr_web_frame() { program.print(warning); throw error; } });
    const { window, Purr } = await page(program);
    assert.equal(godotPage(window)('window.__purrGodot.start([], "")'), '');
    await new Promise(setImmediate);
    assert.equal(Purr.host.frame(0, 1, 1), false);
    assert.equal(Purr.host.failure().reason, reason);
});

test('the page has the program that runs, whichever it is by now', () => {
    let program = null;
    const host = pageHost(() => program);
    assert.deepEqual([host.ready(), host.status(), host.view(), host.frame(0, 1, 1), host.has('request')], [false, null, null, true, false]);
    program = pageProgram({ purr_page_view: () => 0, purr_page_view_size: () => 0 });
    assert.deepEqual([host.ready(), host.status().length, host.view(), host.travel()], [true, 416, null, null]);
});

const utf8 = bytes => bytes && new TextDecoder().decode(bytes);
// Writes text where a program keeps it, and gives where
function write(program, at, text) {
    new Uint8Array(program.memory.buffer).set(new TextEncoder().encode(`${text}\0`), at);
    return at;
}

test('a call that did nothing has why, from the program or, with none that runs, from the page', () => {
    let program = null, fault = null;
    const host = pageHost(() => program, { failure: () => fault });
    assert.equal(host.ask('request', 7, 0, 2), null);
    assert.equal(utf8(host.refused()), 'The page is still loading the game, so this does nothing. Try again once it has shown a frame.');
    program = pageProgram({
        purr_page_request: () => 0, purr_page_command: () => 0, purr_page_work: () => 0, purr_page_work_high: () => 0,
        purr_page_refused: () => write(program, 4096, 'Session.kick: another machine runs this match é'),
    });
    assert.equal(host.ask('request', 7, 0, 2), 0);
    assert.equal(utf8(host.refused()), 'Session.kick: another machine runs this match é');
    assert.equal(host.command(0, 0, 0, 0, 0, new Uint8Array(host.most)), 0);
    assert.equal(utf8(host.refused()), "Its values are more than the 64 MB a page's game takes at once. Send less.");
    assert.equal(host.command(0, 0, 0, 0, 0, new Uint8Array(8)), 0);
    assert.equal(utf8(host.refused()), 'Session.kick: another machine runs this match é', "the last call's own");
    assert.equal(host.work.start(0, 0, new Uint8Array(host.most)), 0);
    assert.match(utf8(host.work.refused()), /^Its values are more than/);
    program = null;
    fault = { message: 'it divided by zero' };
    assert.equal(utf8(host.refused()), "The page's game has stopped: it divided by zero");
});

test('what became of the session comes one at a time, whole, and the match says its state', () => {
    const size = 336, at = { kind: 0, number: 4, text: 80 }; // purr_embed_session_event
    const told = [[2, 3, 'Kicked: spam'], [2, 5, '']];
    const program = pageProgram({
        purr_page_session_next() {
            const next = told.shift();
            if (!next) return 0;
            new Uint8Array(program.memory.buffer, 4096, size).fill(0);
            new Uint32Array(program.memory.buffer, 4096, 2).set(next.slice(0, 2));
            write(program, 4096 + at.text, next[2]);
            return 4096;
        },
        purr_page_words: kind => write(program, 8192, kind === 0 ? 'Connected' : ''),
    });
    const read = bytes => [new DataView(bytes.buffer, bytes.byteOffset).getUint32(at.kind, true),
        new DataView(bytes.buffer, bytes.byteOffset).getUint32(at.number, true), utf8(bytes.slice(at.text, bytes.indexOf(0, at.text)))];
    const host = pageHost(program), heard = [];
    for (let next; (next = host.sessionNext());) heard.push([next.length, ...read(next)]);
    assert.deepEqual(heard, [[size, 2, 3, 'Kicked: spam'], [size, 2, 5, '']]);
    assert.deepEqual([utf8(host.words(0)), utf8(host.words(1))], ['Connected', '']);
    const unity = unityPage({ Purr: { host } });
    told.push([2, 7, 'The match is full.']);
    assert.equal(unity.library.PurrWebSessionNext(512, size), 1);
    assert.deepEqual([unity.HEAPU32[128], unity.HEAPU32[129], unity.UTF8ToString(512 + at.text)], [2, 7, 'The match is full.']);
    assert.equal(unity.library.PurrWebSessionNext(512, size), 0);
});

test('packets go and come with who they are to and from, and nobody is not everyone', () => {
    const sent = [], came = [[3, 0xfedcba98, [1, 2]], [4, 7, []]];
    let size = 0;
    const bytes = (at, count) => [...new Uint8Array(program.memory.buffer, at, count)];
    const program = pageProgram({
        purr_page_packet_type(name, shape) {
            const all = new Uint8Array(program.memory.buffer);
            sent.push([name, shape].map(at => utf8(all.slice(at, all.indexOf(0, at)))));
            return 0xfedcba98 | 0;
        },
        purr_page_hear_packets: (at, count) => sent.push([count, bytes(at, count * 4)]),
        purr_page_send_packet: (type, players, count, at, length) => {
            sent.push([type >>> 0, players ? bytes(players, count * 4) : null, bytes(at, length)]);
            return 1;
        },
        purr_page_packet_next() {
            const next = came.shift();
            if (!next) return 0;
            new Uint32Array(program.memory.buffer, 4096, 2).set(next.slice(0, 2));
            new Uint8Array(program.memory.buffer, 4104).set(next[2]);
            size = 8 + next[2].length;
            return 4096;
        },
        purr_page_packet_size: () => size,
    });
    const host = pageHost(program), type = 0xfedcba98, two = new Uint8Array([5, 0, 0, 0, 6, 0, 0, 0]);
    assert.equal(host.packetType('Voice.Vöice', 'data:bytes'), type);
    assert.equal(host.packetType('Voice.Ping', ''), type);
    assert.deepEqual(sent.splice(0), [['Voice.Vöice', 'data:bytes'], ['Voice.Ping', '']]);
    host.hearPackets(two);
    host.hearPackets(new Uint8Array(0));
    assert.deepEqual(sent.splice(0), [[2, [...two]], [0, []]]);
    assert.equal(host.sendPacket(type, null, new Uint8Array([9])), 1);
    assert.equal(host.sendPacket(type, two, new Uint8Array([9, 8, 7])), 1);
    assert.equal(host.sendPacket(type, new Uint8Array(0), new Uint8Array(0)), 1);
    assert.deepEqual(sent.splice(0), [[type, null, [9]], [type, [...two], [9, 8, 7]], [type, [], []]]);
    assert.deepEqual([...host.packetNext()], [3, 0, 0, 0, 0x98, 0xba, 0xdc, 0xfe, 1, 2]);
    assert.equal(host.packetNext().length, 8);
    assert.equal(host.packetNext(), null);

    const unity = unityPage({ Purr: { host } }), heap = unity.HEAPU8;
    came.push([3, 7, [1, 2, 3]]);
    assert.equal(unity.library.PurrWebPacketNext(512, 520), 11);
    assert.deepEqual([unity.HEAPU32[128], unity.HEAPU32[129], ...heap.subarray(520, 523)], [3, 7, 1, 2, 3]);
    assert.equal(unity.library.PurrWebPacketNext(512, 520), 0);
    heap.set(two, 512);
    unity.library.PurrWebHearPackets(512, 2);
    assert.equal(unity.library.PurrWebSendPacket(type, 1, 0, 0, 520, 2), 1);
    assert.equal(unity.library.PurrWebSendPacket(type, 0, 512, 1, 520, 2), 1);
    assert.equal(unity.library.PurrWebSendPacket(type, 0, 512, 0, 520, 0), 1);
    assert.deepEqual(sent.splice(0), [[2, [...two]], [type, null, [1, 2]], [type, [5, 0, 0, 0], [1, 2]], [type, [], []]]);

    const none = pageHost(() => null);
    assert.deepEqual([none.packetType('A', ''), none.hearPackets(two), none.sendPacket(type, null, two), none.packetNext()], [0, 0, 0, null]);
});

test('work goes on in the next build by its name and shape', () => {
    let seen = null;
    const program = pageProgram({
        purr_page_work_again(name, low, high, priority, at, size) {
            const bytes = new Uint8Array(program.memory.buffer);
            seen = [utf8(bytes.slice(name, bytes.indexOf(0, name))), low >>> 0, high >>> 0, priority, [...bytes.slice(at, at + size)]];
            return 5;
        },
        purr_page_work_high: () => 2,
    });
    const host = pageHost(program);
    assert.equal(host.work.again('Sum', 'f0000001a0000002', 3, new Uint8Array([1, 2, 3])), 2 * 4294967296 + 5);
    assert.deepEqual(seen, ['Sum', 0xa0000002, 0xf0000001, 3, [1, 2, 3]]);
    host.work.again('Sum', '2', 0, null);
    assert.deepEqual(seen, ['Sum', 2, 0, 0, []]);
});
