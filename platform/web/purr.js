// Purr's web runtime. It runs a WebAssembly program built with clang and
// wasi-libc (cmake/wasi-toolchain.cmake) in a page, and gives it:
//
// - what platform/web/purr_web.h declares: the frame loop, files, fetches, rooms and threads;
// - the few WASI functions wasi-libc needs: output, the clock, arguments, exit.
//
// The program draws nothing and reads no input of the page's: what shows a game and takes its
// input is the page's own program (an engine's), which runs the simulation's frames itself
// (`pageFrames`, below) and hands it what it read (purr/embed.h).
//
// The page defines `var Purr = { print, printErr, arguments, onExit,
// onAbort, onProgress }` (all optional) before this script. `onAbort` hears the error a program stopped with
// and `onExit` its exit code, each with why it stopped (`why`, below) where that is a fault.
// PURR_PROGRAM holds the program as base64, in a page that has it inside
// (cmake/web_page.mjs, or purr build --single-file), or PURR_FILES says where
// the program and its pack are beside the page, and how big, for a page that
// downloads them (purr build --web). `onProgress` hears what the page is
// doing until the program's first frame (below). For a page with rooms (below), `relay`
// is another relay's address and `lag` the round trip its player is to have,
// and the page reads `Purr.room`, the code of the room the program is in.
// `wait` holds the program until the page calls `Purr.start()` (below), and
// `arguments`, `relay` and `projectKey` are read then: a page that waits may set them until it calls it.
//
// The lines between the `purr run` markers below are for hot reloading, in the
// page `purr run --web` serves; the pages made to ship leave them out.

(async function pageRuntime() {
    'use strict';
    // `#download` after the page's address: the page is loaded once, in a frame nobody sees, to
    // fill the browser's cache for the frame that shows the game later. Nothing runs.
    if (location.hash === '#download') return;
    const config = typeof Purr !== 'undefined' ? Purr : {};
    const print = config.print || (text => console.log(text));
    let printErr = config.printErr || (text => console.error(text));

    let memory = null;
    let exports = null;

    const u8 = () => new Uint8Array(memory.buffer);
    const view = () => new DataView(memory.buffer);
    const decoder = new TextDecoder();
    const encoder = new TextEncoder();

    // A NUL-terminated string in the program's memory. Copied out, as for
    // every browser function that won't take shared memory: the program's is
    // shared when it runs on threads.
    function string(ptr) {
        const bytes = u8();
        let end = ptr;
        while (bytes[end]) end++;
        return decoder.decode(bytes.slice(ptr, end));
    }

    // Thrown to leave WebAssembly: purr_web_run unwinds main's stack back to the
    // browser, and exit() ends the program.
    const unwind = { purr: 'unwind' };
    class Exit {
        constructor(code) { this.code = code; }
    }

    // Random bytes, as many as asked: the browser gives 64 KiB at a time.
    function randomBytes(count) {
        const bytes = new Uint8Array(count);
        for (let at = 0; at < count; at += 65536) crypto.getRandomValues(bytes.subarray(at, Math.min(count, at + 65536)));
        return bytes;
    }

    let stopped = false;
    let disposed = false;
    let failed = false;             // It stopped for a mistake (fail), which no exit code stands for
    let failure = null;             // Why it stopped, for a fault (why, below): the first one, as each thread has its own
    function finish(code) {
        stopped = true;
        endThreads();
        flush(1);
        flush(2);
        if (!failure && code) failure = why(null, code);
        broken(new Error('the program ended before its first frame'));
        if (!failed && config.onExit) config.onExit(code, code ? failure : null);
    }

    // -----------------------------------------------------------------------
    // WASI: output, the clock, arguments and exit. There's no file system.

    const EBADF = 8, ENOSYS = 52, ESPIPE = 70, ENOTCAPABLE = 76;
    const pending = { 1: '', 2: '' };
    const printed = []; // Its last lines, for what's said of it when it stops
    function line(fd, text) {
        if (printed.push(text) > 64) printed.splice(0, 32);
        (fd === 1 ? print : printErr)(text);
    }
    function flush(fd) {
        if (pending[fd]) line(fd, pending[fd]);
        pending[fd] = '';
    }
    function output(fd, text) {
        const lines = (pending[fd] + text).split('\n');
        pending[fd] = lines.pop();
        for (const text of lines) line(fd, text);
    }

    // The program's arguments are the page's. `host` and `join=K7QF2M` in the
    // page's address are --host and --join K7QF2M (`join=K7QF2M/0`
    // a match of the room's server, as a sharded world's is): a page that runs
    // a game, or a link to one, says which match it's in. The page's own
    // arguments go first, and win.
    //
    // The arguments, `Purr.relay` (the rooms' relay, below) and `Purr.projectKey` are the page's
    // when the program is released (`Purr.start()`, below), not when this script runs: a page that
    // waits sets them until then, as Unity's WebGL player does from its runner (Purr.jslib).
    const address = new URLSearchParams(location.search);
    let words = null, args = null;
    let relayUrl = '', onPurrLay = false, projectKey = ''; // The rooms' relay, whether it's PurrLay's, and its project (below)
    function settle() {
        if (args) return;
        words = [...(config.arguments || [])];
        // `latency=80`, `jitter=10` and `loss=5` are --latency, --jitter and --loss: the way to a match the page
        // joins, made worse by as much, which the program checks
        for (const name of ['latency', 'jitter', 'loss']) {
            if (address.has(name) && !words.includes(`--${name}`)) words.push(`--${name}`, address.get(name));
        }
        // A build that takes a running one's place (`resumes`) is given the match that one is in
        if (!config.resumes && !words.some(word => word === '--host' || word === '--join' || word === '--connect')) {
            // A code is letters and digits, and a match after a slash: the program says what's wrong with one that isn't a room's
            const code = (address.get('join') || '').replace(/[^0-9a-z/]/gi, '');
            if (code) words.push('--join', code);
            else if (address.has('host')) words.push('--host');
        }
        args = ['program', ...words].map(a => encoder.encode(a + '\0'));
        relayUrl = String(config.relay || 'https://purrtransport.purrservers.com'); // PurrLay's balancer
        onPurrLay = /^https?:\/\//i.test(relayUrl);
        projectKey = config.projectKey ? String(config.projectKey) : '';
    }

    // `Purr.wait`, or `wait` in the page's address: the program loads, and
    // starts when the page calls `Purr.start()`. With `wait` or without,
    // `Purr.start()` gives a promise of the program's first frame; a program
    // that stopped before one breaks it.
    let release = null, shown = null, broken = null;
    const released = new Promise(done => { release = () => { settle(); done(); }; });
    const firstFrame = new Promise((done, refuse) => { shown = done; broken = refuse; });
    firstFrame.catch(() => {}); // Nobody has to ask
    if (!config.wait && !address.has('wait')) release();

    // What the page is doing until the program's first frame, for whoever's waiting: `Purr.onProgress` hears
    // { stage, loaded, total } with each change, and the shell's #purr-loading, where there is one, shows
    // it. Stages: 'download' (bytes of the program and its pack, of total), 'compile' (the program made
    // ready to run), 'waiting' (ready, for Purr.start()), 'start' (the program running until its first
    // frame), 'done' (it ran one: the shell's loader goes) and 'error' (with `error`, what went wrong).
    const loader = document.getElementById('purr-loading');
    const loaderBar = loader && loader.querySelector('#purr-loading-bar');
    const loaderText = loader && loader.querySelector('#purr-loading-text');
    let stage = '';
    let progressLoaded = -1, progressTotal = -1;
    function progress(next, loaded = 0, total = 0, error = undefined) {
        if (stage === 'done' || stage === 'error') return;
        if (stage === next && loaded === progressLoaded && total === progressTotal) return;
        stage = next;
        progressLoaded = loaded;
        progressTotal = total;
        if (config.onProgress) {
            try { config.onProgress({ stage, loaded, total, error }); }
            catch (thrown) { printErr('purr: onProgress: ' + (thrown && thrown.stack || thrown)); }
        }
        if (!loader) return;
        const megabytes = n => (n / 1048576).toFixed(n < 10485760 ? 1 : 0);
        if (loaderText) {
            loaderText.textContent = stage === 'download' ? `Loading ${megabytes(loaded)} / ${megabytes(total)} MB`
                : stage === 'compile' ? 'Preparing game' : stage === 'waiting' ? 'Ready'
                : stage === 'error' ? 'The game couldn\'t start: ' + (error && error.message || error) : 'Starting';
        }
        if (loaderBar) {
            const known = stage === 'download';
            loaderBar.classList.toggle('known', known);
            if (loaderBar.firstElementChild) loaderBar.firstElementChild.style.width = known ? `${total ? 100 * loaded / total : 0}%` : '';
        }
        if (stage === 'error') loader.classList.add('failed');
        if (stage === 'done') {
            loader.classList.add('done');
            setTimeout(() => loader.remove(), 400);
        }
    }
    // A program that ended before its first frame, without a mistake, leaves nothing to wait for
    firstFrame.then(() => progress('done'), () => { if (!failed) progress('done'); });
    config.start = () => {
        release();
        return firstFrame;
    };

    const wasi = {
        args_sizes_get(countPtr, sizePtr) {
            view().setUint32(countPtr, args.length, true);
            view().setUint32(sizePtr, args.reduce((n, a) => n + a.length, 0), true);
            return 0;
        },
        args_get(argvPtr, bufPtr) {
            for (const arg of args) {
                view().setUint32(argvPtr, bufPtr, true);
                u8().set(arg, bufPtr);
                argvPtr += 4;
                bufPtr += arg.length;
            }
            return 0;
        },
        environ_sizes_get(countPtr, sizePtr) {
            view().setUint32(countPtr, 0, true);
            view().setUint32(sizePtr, 0, true);
            return 0;
        },
        environ_get() { return 0; },
        clock_time_get(id, precision, timePtr) {
            const ns = id === 0 ? BigInt(Date.now()) * 1000000n : BigInt(Math.round(performance.now() * 1e6));
            view().setBigUint64(timePtr, ns, true);
            return 0;
        },
        clock_res_get(id, resPtr) {
            view().setBigUint64(resPtr, 1000n, true);
            return 0;
        },
        random_get(ptr, len) {
            u8().set(randomBytes(len), ptr);
            return 0;
        },
        sched_yield: () => 0, // malloc's lock, which threads spin on
        fd_write(fd, iovs, count, writtenPtr) {
            let written = 0;
            for (let i = 0; i < count; i++) {
                const ptr = view().getUint32(iovs + i * 8, true);
                const len = view().getUint32(iovs + i * 8 + 4, true);
                if (fd === 1 || fd === 2) output(fd, decoder.decode(u8().slice(ptr, ptr + len)));
                written += len;
            }
            view().setUint32(writtenPtr, written, true);
            return fd === 1 || fd === 2 ? 0 : EBADF;
        },
        fd_read(fd, iovs, count, readPtr) {
            view().setUint32(readPtr, 0, true);
            return 0;
        },
        // stdout and stderr are terminals, so wasi-libc flushes them line by line.
        fd_fdstat_get(fd, statPtr) {
            if (fd > 2) return EBADF;
            u8().fill(0, statPtr, statPtr + 24);
            u8()[statPtr] = 2; // Character device
            return 0;
        },
        fd_fdstat_set_flags() { return 0; },
        fd_close() { return 0; },
        fd_seek() { return ESPIPE; },
        fd_prestat_get() { return EBADF; }, // No directories
        fd_prestat_dir_name() { return EBADF; },
        path_open() { return ENOTCAPABLE; },
        path_filestat_get() { return ENOTCAPABLE; },
        proc_exit(code) {
            finish(code);
            throw new Exit(code);
        },
    };

    // <purr host>
    // `Purr.host`: the running program, for the page's own that runs its frames (Unity's Purr.jslib, Godot's
    // purr_web_simulation.gd, @purrnet/cheetah). It is purr/embed.h over what the program exports (purr_page_*,
    // compiler/cli/build.c), written once: the page copies between this and memory of its own, and nothing else.
    // Bytes go in as a Uint8Array, copied, and come out as one over the program's memory, good until the next call.
    // null is what a program that isn't there yet, has stopped or hasn't the call gives.
    function programHost({ exports, natives, frame, failure, stop, kept = new Map() }) {
        // Bytes of purr/embed.h's structs
        // <embed_api sizes>
        const SIZE = { input: 748, status: 480, session_event: 336, travel: 336, checkpoint: 788, profile_totals: 48, network: 276 };
        // </embed_api>
        const MOST = 64 << 20; // purr_page_buffer's limit
        const HIGH = 4294967296; // A work's number is 64 bits, and crosses in halves

        let unfit = false; // The last call's values were more than MOST
        const program = () => {
            unfit = false;
            const x = exports();
            return x && x.purr_page_ready && x.purr_page_ready() ? x : null;
        };
        // Made anew for each call: the program's memory may grow in any, and a view made before is over none of it then
        const part = (x, at, size) => new Uint8Array(x.memory.buffer, at, size);
        // ...but for two of all of it, its bytes and its words, kept while the memory is as it was
        let heap = new Uint8Array(0), words = null;
        function all(x) {
            if (heap.buffer !== x.memory.buffer) {
                heap = new Uint8Array(x.memory.buffer);
                words = new Uint32Array(x.memory.buffer);
            }
            return heap;
        }
        const given = (x, at, size) => at && size ? part(x, at >>> 0, size >>> 0) : null;
        // Text the program has, as its UTF-8: null for none
        const text = (x, at) => at ? part(x, at >>> 0, all(x).indexOf(0, at >>> 0) - (at >>> 0)) : null;
        // Copies `data` in, with a 0 after it, where the program reads it until the next call: 0 for more than fits
        function put(x, data) {
            const size = data.length, at = size < MOST ? x.purr_page_buffer(size + 1) >>> 0 : 0;
            if (at) {
                const to = all(x);
                to.set(data, at);
                to[at + size] = 0;
            }
            unfit = !at;
            return at;
        }
        // Why the last call did nothing (purr_embed_refused), in UTF-8, or why there was no program to take it
        function refused(program) {
            const much = unfit, x = program();
            if (much) return encoder.encode(`Its values are more than the ${MOST >> 20} MB a page's game takes at once. Send less.`);
            if (x) return text(x, x.purr_page_refused());
            const fault = failure();
            return encoder.encode(fault ? `The page's game has stopped: ${fault.message}`
                : 'The page is still loading the game, so this does nothing. Try again once it has shown a frame.');
        }
        // A call by its name in purr/embed.h. Of its values one may be text, or bytes, which are where they are and how
        // many. 0 for one that gives nothing back, and for values that don't fit
        function call(x, name, values) {
            const f = x['purr_page_' + name];
            if (!f) return null;
            for (let i = 0; i < values.length; i++) {
                const value = values[i], isText = typeof value === 'string';
                if (!isText && !(value instanceof Uint8Array)) continue;
                const at = isText || value.length ? put(x, isText ? encoder.encode(value) : value) : 0;
                if (!at && (isText || value.length)) return 0;
                values.splice(i, 1, ...(isText ? [at] : [at, value.length]));
                break;
            }
            return f(...values) ?? 0;
        }
        const ask = (name, ...values) => {
            const x = program();
            return x && call(x, name, values);
        };

        // The game's workers: a match's, or those of a queue with no match (purr_embed_workers_create), `alone`
        const work = (program, alone) => ({
            most: MOST,
            schema() {
                const x = program();
                const at = x && x.purr_page_schema(alone);
                return at ? given(x, at, x.purr_page_schema_size()) : null;
            },
            // The work's number, 0 for work the game didn't take
            start(worker, priority, value) {
                const x = program();
                if (!x || !x.purr_page_work) return 0;
                const at = value && value.length ? put(x, value) : 0;
                if (!at && value && value.length) return 0;
                const low = x.purr_page_work(worker, priority, at, value ? value.length : 0, alone) >>> 0;
                return low + (x.purr_page_work_high() >>> 0) * HIGH;
            },
            // ...of what was pending in the program this one took the place of: its worker's name, and the shape the
            // schema there gave it, 16 hex digits (purr_embed_work_again)
            again(worker, shape, priority, value) {
                const x = program();
                if (!x || !x.purr_page_work_again) return 0;
                const name = encoder.encode(worker), size = value ? value.length : 0, both = new Uint8Array(size + name.length);
                if (size) both.set(value);
                both.set(name, size);
                const at = put(x, both);
                if (!at) return 0;
                const hex = shape.padStart(16, '0');
                const low = x.purr_page_work_again(at + size, parseInt(hex.slice(8), 16), parseInt(hex.slice(0, 8), 16), priority, at, size) >>> 0;
                return low + (x.purr_page_work_high() >>> 0) * HIGH;
            },
            refused: () => refused(program),
            next() {
                const x = program();
                if (!x || !x.purr_page_work_next) return 0;
                const low = x.purr_page_work_next(alone) >>> 0;
                return low + (x.purr_page_work_high() >>> 0) * HIGH;
            },
            // purr_embed_work_state, and the packet of a result, there until the work is ended
            result(number) {
                const x = program();
                if (!x || !x.purr_page_work_result) return { state: 0, bytes: null };
                const state = x.purr_page_work_result(number >>> 0, number / HIGH >>> 0, alone);
                return { state, bytes: given(x, x.purr_page_work_result_bytes(), x.purr_page_work_result_size()) };
            },
            end(number) {
                const x = program();
                if (x && x.purr_page_work_end) x.purr_page_work_end(number >>> 0, number / HIGH >>> 0, alone);
            },
            priority(number, priority) {
                const x = program();
                if (x && x.purr_page_work_priority) x.purr_page_work_priority(number >>> 0, number / HIGH >>> 0, priority, alone);
            },
        });

        // A trap in any of these stops the program, as one in a frame does, and gives what a program that isn't there does
        const none = { frame: false, native: -3, result: { state: 0, bytes: null } };
        const safe = calls => {
            for (const name of Object.keys(calls)) {
                const f = calls[name];
                if (typeof f !== 'function') continue;
                calls[name] = (...values) => {
                    try { return f(...values); }
                    catch (error) {
                        if (error instanceof Error && !(error instanceof WebAssembly.RuntimeError)) throw error; // The page's own
                        stop(error);
                        return none[name] ?? null;
                    }
                };
            }
            return calls;
        };

        return safe({
            most: MOST,
            ready: () => program() !== null,
            // Why the program stopped, where that is a fault: { message, reason, output }, and { at, trace } where its
            // build says the line
            failure,
            has(name) {
                const x = program();
                return !!(x && x['purr_page_' + name]);
            },
            ask,
            // Why the last call that gave 0 did nothing, in words with what to do, as UTF-8 (purr_embed_refused)
            refused: () => refused(program),
            // What the match does now, in words (purr_embed_words)
            words(kind) {
                const x = program();
                return x && text(x, x.purr_page_words(kind));
            },
            // The next thing that became of the session, a purr_embed_session_event: null for no more
            sessionNext() {
                const x = program();
                return x && given(x, x.purr_page_session_next(), SIZE.session_event);
            },

            // Packets between players' machines (purr_embed_send_packet). A type's number, by its name and its fields
            packetType(name, shape) {
                const x = program();
                if (!x) return 0;
                const named = encoder.encode(`${name}\0`), at = put(x, encoder.encode(`${name}\0${shape}`));
                return at ? x.purr_page_packet_type(at, at + named.length) >>> 0 : 0;
            },
            // The types this machine hears from now on, as bytes of a uint32_t each
            hearPackets(types) {
                const x = program();
                const at = x && put(x, types);
                return at ? x.purr_page_hear_packets(at, types.length >>> 2) : 0;
            },
            // To the players of `players`, bytes of a uint32_t each, none of them being nobody, or to everyone else with null
            sendPacket(type, players, value) {
                const x = program();
                if (!x) return 0;
                const named = players ? players.length : 0, both = new Uint8Array(named + value.length);
                if (named) both.set(players);
                both.set(value, named);
                const at = put(x, both);
                return at ? x.purr_page_send_packet(type, players ? at : 0, named >>> 2, at + named, value.length) : 0;
            },
            // The next that came: its sender and its type, a uint32_t each, then its bytes. null for no more
            packetNext() {
                const x = program();
                const at = x && x.purr_page_packet_next();
                return at ? given(x, at, x.purr_page_packet_size()) : null;
            },
            // A setting: one said before the program is there is given with its first frame, the last said of each
            keep(name, ...values) {
                const x = program();
                if (!x) kept.set(name, values);
                else {
                    kept.delete(name);
                    call(x, name, values);
                }
            },

            // Runs a frame, of `input`'s purr_embed_input: false once the program stopped for a fault
            frame(seconds, width, height, input) {
                const x = program();
                if (x) {
                    if (kept.size) {
                        for (const [name, values] of kept) call(x, name, values);
                        kept.clear();
                    }
                    if (input) {
                        const at = x.purr_page_input();
                        all(x).set(input, at);
                    }
                    x.purr_page_frame_info(seconds, width, height);
                    frame();
                }
                return !failure();
            },
            // The next frame's purr_embed_input, for a page that writes it in place
            input() {
                const x = program();
                return x && part(x, x.purr_page_input(), SIZE.input);
            },
            status() {
                const x = program();
                return x && part(x, x.purr_page_status(), SIZE.status);
            },
            travel() {
                const x = program();
                return x && x.purr_page_travel ? part(x, x.purr_page_travel(), SIZE.travel) : null;
            },
            network() {
                const x = program();
                return x && x.purr_page_network ? part(x, x.purr_page_network(), SIZE.network) : null;
            },
            view() {
                const x = program();
                const at = x && x.purr_page_view();
                return at ? given(x, at, x.purr_page_view_size()) : null;
            },
            // What changed of what a Godot page shows (purr_step_take, purr/embed_shown.h), as `ask('shown_follow', reads,
            // flags)` said it is told
            shownStep() {
                const x = program();
                const at = x && x.purr_page_shown_step && x.purr_page_shown_step();
                return at ? given(x, at, x.purr_page_shown_step_size()) : null;
            },
            viewVerified() {
                const x = program();
                const at = x && x.purr_page_view_verified && x.purr_page_view_verified();
                return at ? given(x, at, x.purr_page_view_verified_size()) : null;
            },
            // What the packet carries (purr_embed_view_want): a bit for each of the first `types` types of the schema,
            // then for each the local entities shown that have one, and those that are the root of one of the first
            // `prefabCount` prefabs. No `bits`: everything of the match. No `locals` or `prefabs`: none by them.
            viewWant(types, bits, locals, prefabCount, prefabs) {
                const x = program();
                if (!x || !x.purr_page_view_want) return false;
                const words = (types + 63 >>> 6) * 8, prefabWords = prefabs ? (prefabCount + 63 >>> 6) * 8 : 0;
                const at = bits && types ? x.purr_page_buffer(words * 2 + prefabWords) >>> 0 : 0;
                if (at) {
                    const to = part(x, at, words * 2 + prefabWords).fill(0);
                    to.set(bits.subarray(0, words));
                    if (locals) to.set(locals.subarray(0, words), words);
                    if (prefabWords) to.set(prefabs.subarray(0, prefabWords), words * 2);
                }
                x.purr_page_view_want(at, at ? types : 0, at && prefabWords ? prefabCount : 0);
                return true;
            },
            // The [Embed] views, of `entities` (16 bytes each) or of all: whether any ran
            lateViews(entities, rebuild) {
                const x = program();
                if (!x || !x.purr_page_late_views) return 0;
                const at = entities ? put(x, entities) : 0;
                return entities && !at ? 0 : x.purr_page_late_views(at, entities ? entities.length >>> 4 : 0, rebuild);
            },

            // Each entity's two numbers of 64 bits in halves, the low one first
            command(type, birthLow, birthHigh, lineageLow, lineageHigh, value) {
                const x = program();
                const at = x && value.length ? put(x, value) : 0;
                if (!x || value.length && !at) return 0;
                return x.purr_page_command(type, birthLow, birthHigh, lineageLow, lineageHigh, at, value.length);
            },
            localValue(type, birthLow, birthHigh, lineageLow, lineageHigh, value) {
                const x = program();
                const at = x && x.purr_page_local_value && value.length ? put(x, value) : 0;
                return at ? x.purr_page_local_value(type, birthLow, birthHigh, lineageLow, lineageHigh, at, value.length) : 0;
            },
            localField(type, offset, birthLow, birthHigh, lineageLow, lineageHigh, value) {
                const x = program();
                const at = x && x.purr_page_local_field && value.length ? put(x, value) : 0;
                return at ? x.purr_page_local_field(type, offset, birthLow, birthHigh, lineageLow, lineageHigh, at, value.length) : 0;
            },
            // Empty for a field that is, null for one the entity hasn't
            readLocalField(type, offset, birthLow, birthHigh, lineageLow, lineageHigh) {
                const x = program();
                const at = x && x.purr_page_read_local_field
                    && x.purr_page_read_local_field(type, offset, birthLow, birthHigh, lineageLow, lineageHigh);
                return at ? part(x, at >>> 0, x.purr_page_read_local_field_size() >>> 0) : null;
            },

            // What the development console answers `line`, as UTF-8: null in a build without one
            console(line, mode) {
                const x = program();
                const at = x && x.purr_page_console ? x.purr_page_console(put(x, encoder.encode(line)), mode) >>> 0 : 0;
                return text(x, at);
            },
            // Where the time of the last `seconds` went, or of all since `ask('profile_clear')` for 0, while
            // `ask('profile', 1)` has it measured: null before there is any, and in a build that isn't a development one
            profileWindow(seconds) {
                const x = program();
                const at = x && x.purr_page_profile_window && x.purr_page_profile_window(seconds);
                return at ? given(x, at, x.purr_page_profile_window_size()) : null;
            },
            recording() {
                const x = program();
                const at = x && x.purr_page_recording && x.purr_page_recording();
                return at ? given(x, at, x.purr_page_recording_size()) : null;
            },
            inspect() {
                const x = program();
                const at = x && x.purr_page_inspect && x.purr_page_inspect();
                return at ? given(x, at, x.purr_page_inspect_size()) : null;
            },
            checkpointSave() {
                const x = program();
                const at = x && x.purr_page_checkpoint_save && x.purr_page_checkpoint_save();
                return at ? given(x, at, x.purr_page_checkpoint_size()) : null;
            },
            // What the last one saved, or loaded with `ask('checkpoint_load', bytes)`, came to: its purr_embed_checkpoint
            checkpoint() {
                const x = program();
                return x && x.purr_page_checkpoint ? part(x, x.purr_page_checkpoint(), SIZE.checkpoint) : null;
            },
            networkIn(serial, records) {
                const x = program();
                const at = x && records.length ? put(x, records) : 0;
                return at ? x.purr_page_network_in(serial, at, records.length) : 0;
            },
            networkOut() {
                const x = program();
                const at = x && x.purr_page_network_out();
                return at ? given(x, at, x.purr_page_network_out_size()) : null;
            },
            // Who is in the Consensus room of `ask('consensus_room', ...)`: a bit each in 16 bytes, then how the relay is
            // reached, 0 for nothing new (purr_embed_consensus_roster)
            roster() {
                const x = program();
                return x && x.purr_page_consensus_roster ? part(x, x.purr_page_consensus_roster(), 17) : null;
            },
            // The next player to check, by a number for `ask('check_answer', ...)`: 0 for none. And the proof it sent
            checkNext() {
                const x = program();
                return x && x.purr_page_check_next ? x.purr_page_check_next() >>> 0 : 0;
            },
            checkProof() {
                const x = program();
                return x && x.purr_page_check_proof ? given(x, x.purr_page_check_proof(), x.purr_page_check_size()) : null;
            },

            // The input a page set last, for the program that comes after: `ask('input_again', ...)` gives it that
            inputKept() {
                const x = program();
                const at = x && x.purr_page_input_kept && x.purr_page_input_kept();
                return at ? given(x, at, x.purr_page_input_kept_size()) : null;
            },

            // A dev server's page alone has these in its program: a match that goes on in the page's next build, the
            // next line its editors share edits by (UTF-8), and a build its project doesn't know yet
            carry() {
                const x = program();
                const at = x && x.purr_page_carry && x.purr_page_carry();
                return at ? given(x, at, x.purr_page_carry_size()) : null;
            },
            editsNext() {
                const x = program();
                return x && x.purr_page_edits_next ? text(x, x.purr_page_edits_next()) : null;
            },
            unregistered() {
                const x = program();
                const at = x && x.purr_page_consensus_unregistered && x.purr_page_consensus_unregistered();
                return at ? { build: part(x, at, 32), players: new DataView(x.memory.buffer).getUint32(at + 32, true) } : null;
            },

            work: safe(work(program, 0)),
            workers: safe({
                create() {
                    const x = natives();
                    return x && x.purr_page_workers_create ? x.purr_page_workers_create() : 0;
                },
                frame() {
                    const x = natives();
                    if (x) x.purr_page_workers_frame();
                },
                destroy() {
                    const x = natives();
                    if (x) x.purr_page_workers_destroy();
                },
                ...work(natives, 1),
            }),

            // Calls a compiled method (purr/native.h) of the program, which has a memory apart from the page's. `slots`
            // are its result's and then each value's { data, count, stride, shape }: `data` a Uint8Array over the page's
            // own memory, null for none. What shares bytes there shares them in the call, so a write through one value is
            // there through another, and the result and every buffer are written back where they came from. 1 when it ran,
            // 0 for a method the program hasn't, -1 for values that aren't its, -2 for more bytes than a call takes, -3 for a
            // program that has stopped (`failure` says why).
            native(id, slots) {
                const x = natives();
                if (!x && failure()) return -3;
                if (!x || !x.purr_native_call) return 0;
                const spans = []; // What of the page's memory goes: no two of them touch
                for (const { data } of slots) {
                    if (!data || !data.length) continue;
                    let from = data.byteOffset, to = from + data.length, bytes = data;
                    for (let j = spans.length - 1; j >= 0; j--) {
                        const s = spans[j];
                        if (s.of !== data.buffer || from > s.to || to < s.from) continue;
                        from = Math.min(from, s.from);
                        to = Math.max(to, s.to);
                        bytes = new Uint8Array(s.of, from, to - from);
                        spans.splice(j, 1);
                    }
                    spans.push({ of: data.buffer, from, to, bytes, at: 0 });
                }
                const head = slots.length * 24;
                let size = head;
                for (const s of spans) { // As far from a multiple of 8 as it is there, so each value stays aligned
                    s.at = (size + 7 & ~7) + (s.from & 7);
                    size = s.at + s.to - s.from;
                }
                const base = size <= MOST ? x.purr_page_buffer(size) >>> 0 : 0;
                if (!base) return -2;
                const to = all(x);
                for (const s of spans) to.set(s.bytes, base + s.at);
                const where = data => { // 0 for none
                    if (data && data.length) for (const s of spans) {
                        const at = data.byteOffset - s.from;
                        if (s.of === data.buffer && at >= 0 && at < s.to - s.from) return base + s.at + at;
                    }
                    return 0;
                };
                let word = base >>> 2;
                for (const { data, count, stride, shape } of slots) {
                    words[word++] = where(data);
                    words[word++] = 0;
                    words[word++] = count;
                    words[word++] = stride;
                    words[word++] = shape;
                    words[word++] = 0;
                }
                const done = x.purr_native_call(id, base, slots.length);
                if (done !== 1) return done;
                const after = all(x); // The program's memory may have grown in the call
                for (let i = 0; i < slots.length; i++) {
                    const { data, count } = slots[i], at = i && count < 0 ? 0 : where(data);
                    if (!at) continue;
                    if (data.length > 16) data.set(part(x, at, data.length));
                    else for (let n = 0; n < data.length; n++) data[n] = after[at + n]; // A number: quicker than a view of it
                }
                return 1;
            },
        });
    }
    // </purr host>

    // -----------------------------------------------------------------------
    // The platform (purr_web.h)

    // Frames come on animation frames or, with `timerFrames`, as fast as
    // timers allow (headless pages have no animation frames). A hidden page
    // gets neither at its pace: browsers stop its animation frames and slow its
    // timers to about one a second, which would stop this machine's part in a
    // match, a server its players time out of or a player its server drops. A
    // worker's timers keep their pace, so while the page is hidden, frames come
    // from a worker's, when the program says it next needs one (its match's
    // next tick).
    let timerFrames = false;
    let looping = false;   // The program runs frames
    let scheduled = false; // A frame is scheduled, on the page's own clock
    let heartbeat = null;  // The worker, while the page is hidden
    let beating = false;   // ...which has a frame coming
    let nextFrame = 1000 / 60; // Milliseconds until the program needs a frame, as its last one said
    // `pageFrames`: while the page is shown, a program of the page's own runs
    // each frame (an engine's, from its own frame) and does the rest of what it
    // does with the program through `Purr.host` (programHost, below). Hidden,
    // frames come from the worker, as for any page, so a match never waits on
    // the other program.
    const pageFrames = !!config.pageFrames;
    config.frame = () => { if (looping && !heartbeat && !scheduled) frame(); };
    function notifyBackgroundFrame() {
        if (looping && pageFrames && typeof config.onBackgroundFrame === 'function') {
            config.onBackgroundFrame();
        }
    }
    config.exports = () => exports;
    config.memory = () => memory;
    // The program as soon as it's compiled: its compiled methods and its workers run without its main
    let ahead = null;
    // Settings the page said before the program was there, one opened again after this too
    const kept = config.kept = config.kept || new Map();
    config.host = programHost({
        exports: () => stopped ? null : exports, natives: () => stopped ? null : ahead || exports,
        frame: config.frame, failure: () => failure, kept,
        stop: error => { if (!(error instanceof Exit)) fail(error); }, // One that ended itself has said so (proc_exit)
    });
    function scheduleFrame() {
        if (scheduled || heartbeat) return;
        if (pageFrames && !document.hidden) return; // The page's own program runs it
        scheduled = true;
        if (timerFrames || document.hidden) setTimeout(scheduledFrame, 0);
        else requestAnimationFrame(scheduledFrame);
    }
    function scheduledFrame() {
        scheduled = false;
        if (looping) {
            frame();
            notifyBackgroundFrame();
        }
    }
    function beat() {
        if (beating) return; // One frame coming at a time, whatever else runs one
        beating = true;
        heartbeat.postMessage(nextFrame);
    }
    function stopHeartbeat() {
        if (heartbeat) {
            heartbeat.onmessage = null;
            heartbeat.terminate();
        }
        heartbeat = null;
        beating = false;
    }
    function followVisibility() {
        if (document.hidden && !heartbeat && looping) {
            try {
                const wait = 'onmessage = event => setTimeout(() => postMessage(0), event.data);';
                const url = URL.createObjectURL(new Blob([wait], { type: 'text/javascript' }));
                try { heartbeat = new Worker(url); }
                finally { URL.revokeObjectURL(url); }
                heartbeat.onmessage = () => {
                    beating = false;
                    if (!looping) stopHeartbeat(); // The program is over
                    else if (document.hidden) {
                        frame();
                        notifyBackgroundFrame();
                    }
                };
                beat();
            } catch (error) { // Frames come as slowly as the browser lets them
                heartbeat = null;
                printErr('purr: can\'t start a worker, so the game slows down while the page is hidden: ' + error);
            }
        } else if (!document.hidden && heartbeat) {
            stopHeartbeat();
            if (looping) scheduleFrame();
        }
    }
    if (!config.nativeOnly) document.addEventListener('visibilitychange', followVisibility);
    function addSocket(ws) {
        ws.binaryType = 'arraybuffer';
        const s = { ws, inbox: [], at: 0 };
        ws.onmessage = ws.ondatagram = event => { if (event.data instanceof ArrayBuffer) s.inbox.push(new Uint8Array(event.data)); };
        sockets.set(++nextSocket, s);
        return nextSocket;
    }
    // PurrLay's relay over WebRTC, as much of a WebSocket as is used here. Its gateway wants the four channels PurrNet's
    // transport has, named by their kinds of delivery. Two are used: the reliable, ordered one has a Consensus room's
    // messages and what another room says to its relay, and the last, which is like UDP, the datagrams of either.
    //
    // The gateway keeps 16 datagrams of a page's for its relay, and throws the oldest away for more. A host's frame, one
    // for every player, or a world's parts, are often more: so DATAGRAMS_AT_ONCE go at once, and the rest DATAGRAMS_APART
    // later each, or a quarter of them where that's more. A hidden page's timers come once a second: all go at once there.
    const DATAGRAMS_AT_ONCE = 12, DATAGRAMS_APART = 4; // Milliseconds, a browser's shortest timer
    function relayChannel(url) {
        if (globalThis.isSecureContext === false) throw new Error('A page over http has no WebRTC to a relay');
        const pc = new RTCPeerConnection({ iceServers: [], bundlePolicy: 'max-bundle' });
        const control = new AbortController();
        const channels = [[0, { ordered: false }], [1, { ordered: false, maxRetransmits: 0 }], [2, { ordered: true }],
            [4, { ordered: false, maxRetransmits: 0 }]].map(([kind, how]) => pc.createDataChannel('purr-' + kind, how));
        const main = channels[2], datagrams = channels[3];
        const waiting = []; // Datagrams, for their turn
        let held = 0, went = 0, since = 0, timer = 0, quiet = 0; // Their bytes; how many went since when
        const gone = () => {
            if (link.readyState === 3) return;
            link.readyState = 3;
            clearTimeout(timer);
            clearTimeout(quiet);
            control.abort();
            pc.close();
            queueMicrotask(() => link.onclose?.()); // As a WebSocket's, never from within a call
        };
        const release = all => {
            clearTimeout(timer);
            timer = 0;
            since = performance.now();
            went = all || document.hidden ? waiting.length : Math.max(DATAGRAMS_AT_ONCE, waiting.length >> 2);
            for (const bytes of waiting.splice(0, went)) {
                held -= bytes.length;
                if (datagrams.readyState === 'open') datagrams.send(bytes);
            }
            if (waiting.length) timer = setTimeout(release, DATAGRAMS_APART);
        };
        const link = {
            readyState: 0,
            onopen: null,
            onmessage: null,
            ondatagram: null,
            onclose: null,
            get bufferedAmount() { return datagrams.bufferedAmount + held; },
            get waiting() { return main.bufferedAmount; },
            sendDatagram(bytes) {
                if (link.readyState !== 1 || datagrams.readyState !== 'open') return;
                const now = performance.now();
                if (!timer && now - since >= DATAGRAMS_APART) {
                    since = now;
                    went = 0;
                }
                if (!timer && went < DATAGRAMS_AT_ONCE) {
                    went++;
                    return datagrams.send(bytes);
                }
                waiting.push(bytes);
                held += bytes.length;
                if (document.hidden) release(true);
                else if (!timer) timer = setTimeout(release, DATAGRAMS_APART);
            },
            send(bytes) {
                if (main.bufferedAmount + bytes.length > 1 << 20) gone(); // The relay stopped listening
                else main.send(bytes);
            },
            // Behind what was sent, which closing the connection itself would drop
            close() {
                if (link.readyState !== 1) return gone();
                release(true);
                link.readyState = 2;
                main.close();
                setTimeout(gone, 2000);
            },
        };
        for (const channel of channels) {
            channel.binaryType = 'arraybuffer';
            channel.onopen = () => {
                if (link.readyState || !channels.every(c => c.readyState === 'open')) return;
                link.readyState = 1;
                link.onopen?.();
            };
            channel.onclose = channel.onerror = gone;
        }
        main.onmessage = event => link.onmessage?.(event);
        channels[0].onmessage = datagrams.onmessage = event => link.ondatagram?.(event);
        // A browser waits up to half a minute for a relay it hears nothing from. Its network may have changed: a new
        // connection is there long before
        pc.onconnectionstatechange = () => {
            clearTimeout(quiet);
            if (pc.connectionState === 'failed') gone();
            else if (pc.connectionState === 'disconnected') quiet = setTimeout(gone, 6000);
        };
        (async () => {
            await pc.setLocalDescription(await pc.createOffer());
            if (pc.iceGatheringState !== 'complete') await new Promise(resolve => {
                pc.onicegatheringstatechange = () => { if (pc.iceGatheringState === 'complete') resolve(); };
            });
            const answer = await fetch(url, { method: 'POST', headers: { 'Content-Type': 'application/json' }, signal: control.signal,
                body: JSON.stringify({ type: 'offer', sdp: pc.localDescription.sdp }), redirect: 'error', credentials: 'omit',
                cache: 'no-store', referrerPolicy: 'no-referrer' });
            if (!answer.ok) throw new Error('HTTP ' + answer.status);
            const { sdp } = await answer.json();
            await pc.setRemoteDescription({ type: 'answer', sdp });
        })().catch(gone);
        return link;
    }
    // A page that closes or loads again can't come back to its seat in a Consensus room, whose token goes with it: it says
    // the match's goodbye (0x19), or the room keeps its player for the two minutes a lost connection has to return
    function leaveRooms() {
        for (const s of sockets.values()) {
            if (s.ws.readyState === 1) s.ws.send(new Uint8Array([0x19]));
            if (s.ws.readyState < 2) s.ws.close(1000);
        }
    }
    const leavePage = () => {
        leaveRooms();
        rooms.leave();
    };
    globalThis.addEventListener?.('pagehide', leavePage);
    function frame() {
        if (stopped) {
            looping = false;
            return;
        }
        try {
            // Timers take whole milliseconds, dropping the rest: one rounded
            // down would come before the tick, for nothing
            const seconds = exports.purr_web_frame();
            nextFrame = seconds > 0 ? Math.ceil(seconds * 1000) : 0;
            if (shown) { // The program's first frame ran
                shown();
                shown = null;
            }
        } catch (error) {
            looping = false;
            if (!(error instanceof Exit)) fail(error);
            return;
        }
        if (heartbeat) beat();
        else scheduleFrame();
    }

    const platform = {
        run(timers) {
            timerFrames = !!timers;
            if (!looping) {
                looping = true;
                scheduleFrame();
                followVisibility(); // It may start in a tab in the background
            }
            throw unwind;
        },
        hidden: () => document.hidden ? 1 : 0,
        stop() { stopped = true; },
        eval: scriptPtr => (0, eval)(string(scriptPtr)) ? 1 : 0,
    };

    // -----------------------------------------------------------------------
    // Rooms: matches players find by a code, through the relay (relay/). The
    // relay only introduces players, passing along what WebRTC needs to
    // connect them; their packets then go straight between them, on data
    // channels that neither order nor resend, like UDP. A program is in one
    // room at a time: the one it hosts, or the one it joined. Players in it are
    // numbered: the host is 0 to those who join, and they're 1 and up to it.
    // A room it hosts has a key, which lets the players of its match meet there
    // again when it goes (host migration): the relay makes the first one there
    // its host, and introduces the others to it.

    // The relay is `relayUrl`, the page's `Purr.relay` when the program was released (above).
    // `Purr.lag`, or `lag=` in the page's address: the ping this page's player is to have, in
    // milliseconds, to see a match as on a slow connection. A ping is the whole network round trip
    // (purr_client_status.ping_ms); the page adds only what's missing over what the trip takes
    // already (`added`), half to what it sends and half to what it receives. A page that hosts adds
    // nothing. The page can change it while the game runs, and reads `Purr.minLag`, the least a lag
    // can make the ping (undefined until 8 pings were measured with nothing added, and on a page
    // that hosts), and `Purr.room`, the code of the room the program hosts or joined ("" for none).
    if (config.lag === undefined) config.lag = Number(new URLSearchParams(location.search).get('lag')) || 0;
    Object.defineProperty(config, 'minLag', { configurable: true, enumerable: true,
        get: () => { const r = rooms.held(); return r && !r.hosting && r.leastOf >= 8 ? Math.round(r.least) : undefined; } });
    Object.defineProperty(config, 'room', { configurable: true, enumerable: true,
        get: () => { const r = rooms.held(); return r && !r.failed && r.reachable ? r.code : ''; } });
    const CODE_LETTERS = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ'; // No look-alikes: 0 and O, 1 and I
    let room = null;
    let opened = 0; // Rooms opened so far, which numbers them
    let rtcStarted = false;
    let lagOf = config; // The page's whose `Purr.lag` counts: another's, once that one has the room (below)

    const newCode = () => Array.from(crypto.getRandomValues(new Uint8Array(6)), b => CODE_LETTERS[b & 31]).join('');
    const newKey = () => Array.from(crypto.getRandomValues(new Uint8Array(16)), b => b.toString(16).padStart(2, '0')).join('');

    // `key`: going to the room again with it, to host it or join its host,
    // whichever the relay says (`moved`: 1 hosting, 2 joining, -1 failed).
    function openRoom(hosting, code, key) {
        closeRoom();
        room = {
            number: ++opened, hosting, code, failed: false, reachable: true, connected: false, opened: performance.now(),
            // Announced means requested; advertised means the relay confirmed it, so an invite can be copied.
            ws: null, announced: false, advertised: false, ice: [], peers: new Map(), byRelay: new Map(), next: 1, inbox: [],
            key: key || (hosting ? newKey() : ''), moving: !!key, moved: 0,
            // When the datagram the program last took arrived (performance.now)
            arrived: 0,
            // `Purr.lag`: what the page adds to a round trip and since when,
            // what a trip takes beside that, once one was measured, what
            // trips took while nothing was added and how many of them that's
            // from (`Purr.minLag`), and whether the program heard from the
            // room since it last said
            added: 0, addedSince: 0, rest: 0, measured: false, least: 0, leastOf: 0, heard: false,
        };
        if (/^[2-9A-HJ-NP-Z]{6}$/.test(code)) {
            connectRelay(room);
            // The first browser peer can block for half a second. Pay that at
            // host startup while the socket connects, before a player arrives.
            if (hosting && room.ws && !rtcStarted) {
                rtcStarted = true;
                try {
                    new RTCPeerConnection({ iceServers: [] }).close();
                } catch {
                    // Best effort. A real peer still tries with the relay's ICE settings.
                }
            }
        } else {
            room.failed = true;
            if (room.moving) room.moved = -1;
            printErr(`purr: '${code}' isn't a room code. A code is 6 letters and digits, like K7QF2M`);
        }
        return room.number;
    }

    function closeRoom() {
        if (!room) return;
        const r = room;
        room = null;
        if (r.timer) clearInterval(r.timer);
        const ws = r.ws;
        if (r.leave) r.leave(ws); // PurrLay's
        else if (ws && !onPurrLay && !r.hosting && ws.readyState === WebSocket.CONNECTING) {
            // A guest can leave or replace a join before the handshake finishes. The room is already
            // detached. Let the handshake finish without announcing the guest, then close normally.
            ws.onmessage = null;
            ws.onopen = () => ws.close();
        } else if (ws) ws.close();
        for (const peer of r.peers.values()) peer.pc.close();
    }

    // The milliseconds this page adds to a round trip in room `r` now, for its
    // player to have the one `Purr.lag` says: none while the trip takes that
    // long by itself.
    function added(r) {
        const lag = r.hosting ? 0 : Math.min(Number(lagOf.lag) || 0, 2000);
        const add = Math.max(Math.round(lag - r.rest), 0);
        if (add !== r.added) {
            r.added = add;
            r.addedSince = performance.now();
        }
        return add;
    }

    // The match in room `r`, which this program hosts, ended: the relay keeps
    // the room as ended a while, so its players don't take it over. It may not
    // know the room yet (its hello hasn't come, or it's being reached again),
    // so the room asks for it first: the relay reads a connection's messages
    // in order. A connection still opening, or a new one, says it once open,
    // and the room closing leaves it be.
    function sayEnded(r) {
        const say = (ws, announced) => {
            if (!announced) ws.send(JSON.stringify({ host: r.code, key: r.key }));
            ws.send(JSON.stringify({ end: r.code }));
        };
        if (r.ws && r.ws.readyState === WebSocket.OPEN) {
            say(r.ws, r.announced);
            return;
        }
        let ws = r.ws && r.ws.readyState === WebSocket.CONNECTING ? r.ws : null;
        r.ws = null;
        if (!ws) {
            try {
                ws = new WebSocket(relayUrl);
            } catch {
                return;
            }
        }
        ws.onmessage = ws.onclose = null;
        ws.onopen = () => {
            say(ws, false);
            ws.close();
        };
    }

    // Another room has the code the game chose: the host's match goes on with no room, and hears it (purr_platform_room_why)
    function codeTaken(r) {
        r.taken = true;
        r.reachable = r.live = r.advertised = false;
        const ws = r.ws;
        r.ws = null; // Not one to open again
        if (ws) ws.close();
        printErr(`purr: another room already has the code ${r.code}`);
    }

    // A host that loses the relay opens its room again once it's back, under
    // the same code if it's still free. Players already in keep playing: only
    // joining needs the relay.
    function connectRelay(r) {
        let ws;
        try {
            ws = new WebSocket(relayUrl);
        } catch (error) {
            printErr(`purr: can't reach the relay at ${relayUrl}: ${error.message}`);
            r.failed = !r.hosting;
            r.reachable = false;
            return;
        }
        r.ws = ws;
        r.announced = false; // Whether this connection asked the relay for the room yet
        const send = message => { if (ws.readyState === WebSocket.OPEN) ws.send(JSON.stringify(message)); };
        ws.onmessage = event => {
            if (room !== r) return;
            let m;
            try {
                m = JSON.parse(event.data);
            } catch {
                return;
            }
            if (m.relay) {
                r.ice = m.ice || [];
                send(r.moving ? { migrate: r.code, key: r.key } : r.hosting ? { host: r.code, key: r.key } : { join: r.code });
                r.announced = true;
            } else if (m.hosting) {
                r.reachable = true;
                r.advertised = true;
                if (r.moving) { // The room's host was gone: this program is now
                    r.moving = false;
                    r.hosting = true;
                    r.moved = 1;
                }
            } else if (m.ended && r.moving) { // Its host ended the match there
                r.moving = false;
                r.failed = true;
                r.moved = -2;
            } else if (m.taken && r.moving) { // Another key: not the match it was in
                r.moving = false;
                r.failed = true;
                r.moved = -1;
                printErr(`purr: room ${r.code} has another match now`);
            } else if (m.taken && r.chosen) {
                codeTaken(r);
            } else if (m.taken) {
                r.code = newCode();
                send({ host: r.code, key: r.key });
            } else if (m.lost && r.hosting) {
                // Its players took the room over, thinking it gone: it hosts it no more
                r.failed = true;
                r.reachable = false;
                printErr(`purr: room ${m.lost} has another host now`);
            } else if (m.missing && !r.hosting && performance.now() - r.opened < 5000) {
                // A room its host just opened, which the relay may not know
                // yet (it can take a few seconds to wake up): ask again soon
                setTimeout(() => { if (room === r) send({ join: r.code }); }, 500);
            } else if (m.missing || m.full || m.closed) {
                if (!r.connected) {
                    r.failed = true;
                    printErr(m.missing ? `purr: no room has the code ${m.missing}`
                        : m.full ? `purr: too many players are joining room ${m.full} at once`
                        : `purr: room ${m.closed} closed`);
                }
            } else if (m.joined) {
                if (r.moving) { // The room's host is there: this program joins it
                    r.moving = false;
                    r.moved = 2;
                }
                offer(r, send);
            } else if (m.peer) {
                try {
                    const peer = newPeer(r, r.next++, signal => send({ to: m.peer, signal }));
                    r.byRelay.set(m.peer, peer);
                } catch (error) {
                    printErr(`purr: couldn't accept a player in room ${r.code}. Check browser WebRTC support and relay ICE settings: ${error.message}`);
                }
            } else if (m.from) {
                const peer = r.byRelay.get(m.from);
                if (peer) onSignal(r, peer, m.signal, false);
            } else if (m.signal) {
                const peer = r.peers.get(0);
                if (peer) onSignal(r, peer, m.signal, true);
            } else if (m.left) {
                const peer = r.byRelay.get(m.left);
                r.byRelay.delete(m.left);
                // It gave up before connecting, rather than hanging up once it had
                if (peer && !peer.open && peer.pc.connectionState !== 'connected') dropPeer(r, peer);
            }
        };
        ws.onclose = () => {
            if (room !== r || r.ws !== ws) return;
            r.ws = null;
            r.advertised = false;
            if (!r.hosting) {
                if (!r.connected && !r.failed && !r.peers.size && performance.now() - r.opened < 10000) {
                    // Not introduced yet: the relay may be waking up (it
                    // refuses connections for a moment then), so try again
                    setTimeout(() => { if (room === r && !r.ws) connectRelay(r); }, 1000);
                } else if (!r.connected && !r.failed) {
                    r.failed = true;
                    if (r.moving) r.moved = -1;
                    printErr(`purr: lost the relay at ${relayUrl} while joining room ${r.code}`);
                }
                return;
            }
            if (r.reachable) printErr(`purr: lost the relay at ${relayUrl}; room ${r.code} opens again once it's back`);
            r.reachable = false;
            // Players still connecting can't finish without it, and the relay
            // numbers those who join from scratch when it's back.
            for (const peer of r.byRelay.values()) if (!peer.open) dropPeer(r, peer);
            r.byRelay.clear();
            setTimeout(() => { if (room === r) connectRelay(r); }, 3000);
        };
    }

    // A player on the other end of a data channel: the host, to one who joins,
    // and each one who joins, to the host.
    function newPeer(r, number, sendSignal) {
        // Purr.iceTransportPolicy 'relay' makes every connection go through
        // TURN, to test it: normally they're direct whenever they can be.
        const pc = new RTCPeerConnection({ iceServers: r.ice, iceTransportPolicy: config.iceTransportPolicy || 'all' });
        rtcStarted = true;
        const peer = { number, pc, channel: null, open: false, sendSignal, chain: Promise.resolve() };
        pc.onicecandidate = event => { if (event.candidate) sendSignal({ candidate: event.candidate.toJSON() }); };
        pc.onconnectionstatechange = () => {
            if (pc.connectionState === 'failed' || pc.connectionState === 'closed') dropPeer(r, peer);
        };
        pc.ondatachannel = event => useChannel(r, peer, event.channel);
        r.peers.set(number, peer);
        return peer;
    }

    function useChannel(r, peer, channel) {
        channel.binaryType = 'arraybuffer';
        const opened = () => {
            if (peer.open) return;
            peer.open = true;
            if (!r.hosting) r.connected = true;
        };
        channel.onopen = opened;
        channel.onmessage = event => {
            // Joined: the relay's part is done once the host sends over the
            // channel, which it only does with its end open. Not before: the
            // relay tells the host this one left, and a host that hasn't
            // caught up with its own end yet takes it for a player who gave up
            if (!r.hosting && r.ws) r.ws.close();
            if (room !== r || !(event.data instanceof ArrayBuffer)) return;
            // It arrives now, or once the page lets it go: a while before
            // the frame that reads it, which is no part of a ping
            const arrive = () => {
                if (room === r && r.inbox.length < 4096) r.inbox.push([peer.number, new Uint8Array(event.data), performance.now()]);
            };
            // The way back's half of what `Purr.lag` adds
            const late = Math.floor(added(r) / 2);
            if (late > 0) setTimeout(arrive, late);
            else arrive();
        };
        channel.onclose = () => dropPeer(r, peer);
        peer.channel = channel;
        // A channel the other end made can be open already by the time the
        // page hears of it (ondatachannel), with no open event to come: it
        // would never be sent to, and its player never let in
        if (channel.readyState === 'open') opened();
    }

    function dropPeer(r, peer) {
        if (r.peers.get(peer.number) !== peer) return;
        r.peers.delete(peer.number);
        peer.pc.close();
        if (!r.hosting && !r.connected && !r.failed) {
            r.failed = true;
            printErr(`purr: couldn't connect to the host of room ${r.code}`);
        }
    }

    // Joining: this end offers, and the host answers.
    async function offer(r, send) {
        const peer = newPeer(r, 0, signal => send({ signal }));
        useChannel(r, peer, peer.pc.createDataChannel('purr', { ordered: false, maxRetransmits: 0 }));
        try {
            await peer.pc.setLocalDescription();
            send({ signal: { description: peer.pc.localDescription.toJSON() } });
        } catch (error) {
            printErr('purr: ' + error.message);
            dropPeer(r, peer);
        }
    }

    // Signals are handled one at a time, in order, since each waits on WebRTC:
    // a candidate only goes in after the description before it.
    function onSignal(r, peer, signal, joining) {
        if (!signal || typeof signal !== 'object') return;
        peer.chain = peer.chain.then(async () => {
            if (room !== r || r.peers.get(peer.number) !== peer) return;
            if (signal.description) {
                await peer.pc.setRemoteDescription(signal.description);
                if (!joining && signal.description.type === 'offer') {
                    await peer.pc.setLocalDescription();
                    peer.sendSignal({ description: peer.pc.localDescription.toJSON() });
                }
            } else if (signal.candidate) {
                await peer.pc.addIceCandidate(signal.candidate);
            }
        }).catch(error => printErr('purr: ' + error.message));
    }

    Object.assign(platform, {
        room_host(codePtr) {
            const code = string(codePtr);
            const number = openRoom(true, code || newCode());
            room.chosen = !!code;
            return number;
        },
        room_taken: () => !!room && !!room.taken,
        room_join: codePtr => openRoom(false, string(codePtr).replace(/\s+/g, '').toUpperCase()),
        room_migrate: (codePtr, keyPtr) => openRoom(false, string(codePtr), string(keyPtr)),
        room_migrated: number => !room || room.number !== number ? -1 : room.failed && !room.moved ? -1 : room.moved,
        // The key of the room it hosts into `out` (33 bytes), "" for none
        room_key(outPtr) {
            const key = room && room.hosting && !room.failed ? room.key : '';
            u8().set(encoder.encode(key), outPtr);
            u8()[outPtr + key.length] = 0;
        },
        room_close(number) { if (room && room.number === number) closeRoom(); },
        room_end(number) { if (room && room.number === number && room.hosting && !room.taken) sayEnded(room); },
        // The code into `out` (7 bytes), "" while there's none: never a room
        // that failed, nor one the relay can't be told about.
        room_code(outPtr) {
            const code = room && !room.failed && room.reachable ? room.code : '';
            u8().set(encoder.encode(code), outPtr);
            u8()[outPtr + code.length] = 0;
        },
        // The link that joins room `room`, which `?join=` above turns into --join wherever the page is
        // served: its address without the query or fragment. Bytes written including the NUL, or
        // 0 for no replacement. A host's invite stays empty until the relay confirms its room.
        room_invite(roomPtr, outPtr, size) {
            const code = string(roomPtr);
            if (room && room.hosting && room.code === code && !room.advertised) {
                if (size < 1) return 0;
                u8()[outPtr] = 0;
                return 1;
            }
            if (!/^(https?|file):$/.test(location.protocol)) return 0;
            const link = encoder.encode(location.href.split(/[?#]/)[0] + '?join=' + encodeURIComponent(code));
            if (link.length + 1 > size) return 0;
            u8().set(link, outPtr);
            u8()[outPtr + link.length] = 0;
            return link.length + 1;
        },
        room_failed:() => room && room.failed ? 1 : 0,
        room_send(number, to, ptr, size) {
            const peer = room && room.number === number ? room.peers.get(to) : null;
            const channel = peer && peer.open ? peer.channel : null;
            // Like UDP, what can't go now is lost, and so is what would queue up
            if (channel && channel.readyState === 'open' && channel.bufferedAmount < 262144) {
                const bytes = u8().slice(ptr, ptr + size);
                // The way there's half of what `Purr.lag` adds
                const late = Math.ceil(added(room) / 2);
                if (late > 0) {
                    setTimeout(() => {
                        if (channel.readyState === 'open' && channel.bufferedAmount < 262144) channel.send(bytes);
                    }, late);
                } else channel.send(bytes);
            }
        },
        room_reliable: () => 0, // Players' own WebRTC, which loses some
        room_receive(number, fromPtr, ptr, capacity) {
            if (!room || room.number !== number) return 0;
            for (;;) {
                const next = room.inbox.shift();
                if (!next) return 0;
                const [from, bytes, arrived] = next;
                if (bytes.length > capacity || bytes.length === 0) continue; // Longer ones are dropped
                view().setUint32(fromPtr, from, true);
                u8().set(bytes, ptr);
                room.arrived = arrived;
                room.heard = true;
                return bytes.length;
            }
        },
        room_arrived: () => room ? room.arrived : 0,
        // The ping the program measures to its room's host in milliseconds (under 0 for none), said
        // every frame: what `Purr.lag` is to make it. Pings sent within 50 ms of the last change of
        // what the page adds, or repeated with nothing heard since, don't count (the program counts
        // by frames, each up to a frame's work behind the page's clock). `Purr.minLag` is the mean
        // of the last 32 or so pings with nothing added.
        room_ping(ping, answer) {
            const r = room;
            if (!r) return;
            const add = added(r);
            const heard = r.heard;
            r.heard = false;
            if (!heard || ping < 0 || performance.now() - answer - 50 <= r.addedSince) return;
            const rest = Math.max(ping - add, 0);
            r.rest = r.measured ? r.rest + (rest - r.rest) / 8 : rest;
            r.measured = true;
            if (add === 0) {
                r.leastOf = Math.min(r.leastOf + 1, 32);
                r.least += (ping - r.least) / r.leastOf;
            }
        },
        // `Purr.netcode`, for tests and measurements of the netcode: a
        // function the page gives, which is then called every frame with the
        // session's numbers as the program's host says them (purr/host.h,
        // purr_run_netcode), an array in its order. A page that gives none
        // has none of it.
        netcode_wanted: () => typeof config.netcode === 'function',
        netcode(ptr, count) {
            if (typeof config.netcode !== 'function') return;
            const values = new Array(count);
            for (let i = 0; i < count; i++) values[i] = view().getFloat64(ptr + i * 8, true);
            config.netcode(values);
        },
    });

    // Rooms on PurrLay, PurrNet's relay, when `Purr.relay`
    // is a PurrLay balancer's address (http:// or https://) rather than a relay
    // of Purr's own (ws://, wss://). The balancer finds the room (plain GETs,
    // every parameter a header: /servers, a relay's ping, /join, /allocate_ws),
    // and its relay carries every datagram and counts it for the project
    // `Purr.projectKey` names (none: PurrLay's anonymous development relay).
    // The relay takes binary messages only. The host hears [0][id...] joined,
    // [1][id] left and [2][id][datagram], ids int32 little-endian, and sends
    // [1][id][datagram]; a player sends and hears bare datagrams.
    //
    // The way there is WebRTC to the relay (relayChannel), which tells the
    // players nothing of each other's addresses. Where the relay has none, or
    // the network lets none through in 4 s, it's a WebSocket: all of it is
    // reliable and in order there, so one lost packet holds up all behind it.
    // Over WebRTC what a page sends says its kind of delivery first, 4 for like
    // UDP ([1][id][4][datagram], a player's [4][datagram]), and a datagram can
    // be here before word of its player, or after it left: it's dropped.
    //
    // These calls stand in for the room's calls above that differ; a room here
    // is the same `room`, so the rest (its code, invite, inbox, ping) is shared.
    let leaveRelay;
    function purrLayRooms() {
        let blocked = false; // This network lets no WebRTC through: known until the program opens or joins another room
        const base = () => relayUrl.replace(/\/+$/, '');
        const say = (r, why) => {
            if (r.failed) return;
            r.failed = true;
            printErr('purr: ' + why);
        };
        const ask = async (path, extra = {}, signal = undefined) => {
            const headers = { 'Cache-Control': 'no-cache', ...extra };
            if (projectKey) headers.project_key = projectKey;
            try {
                const response = await fetch(base() + path, { headers, cache: 'no-store', signal });
                const text = await response.text();
                let body = {};
                try { body = JSON.parse(text) || {}; } catch { /* Not JSON */ }
                return { status: response.status, body, text };
            } catch {
                return { status: 0, body: {}, text: '' };
            }
        };
        // The room is gone: its host ended the match, sent its players away, and PurrLay took the room away
        const roomGone = answer => answer.status === 404 || (answer.status !== 200 && answer.text.includes('Room not found'));
        const ended = r => {
            r.moved = -2;
            r.failed = true;
        };
        const refused = (r, doing, answer) => say(r, answer.status
            ? `PurrLay refused ${doing} (${answer.status})${answer.body.error ? ': ' + answer.body.error : ''}`
            : `PurrLay's balancer at ${base()} didn't answer while ${doing}. Check the connection and try again`);
        const wait = ms => new Promise(resolve => setTimeout(resolve, ms));

        // A room this player closed, and is in yet: { code, link, timer }. A host that hands its match over leaves its
        // players in the room, and PurrLay takes away one it left with none: a player sent on to another host may be out
        // before the relay knows its host is, whose goodbye is on its way yet. So a player stays a moment, and one that
        // goes on (migrate) until PurrLay answered what it asked.
        let staying = null;
        const leaveNow = () => {
            if (!staying) return;
            clearTimeout(staying.timer);
            staying.link.close();
            staying = null;
        };
        const stay = ms => {
            clearTimeout(staying.timer);
            staying.timer = setTimeout(leaveNow, ms);
        };
        function leave(link) {
            if (!link) return;
            if (this.hosting || !this.live) return link.close();
            leaveNow();
            staying = { code: this.code, link, timer: 0 };
            stay(250);
        }
        // The browser closes a page's WebSocket with it, and leaves WebRTC for the relay to miss
        let ending = null; // The way to the relay of a room whose match ended (room_end)
        leaveRelay = () => {
            leaveNow();
            if (ending) ending.close();
            if (onPurrLay && room && room.ws) room.ws.close();
        };

        function open(hosting, code) {
            closeRoom();
            room = {
                number: ++opened, hosting, code, failed: false, reachable: false, advertised: false, live: false,
                opened: performance.now(), peers: new Map(), inbox: [], arrived: 0, sent: 0, timer: 0,
                ws: null, direct: false, leave, // The way to the relay, and whether it's WebRTC
                moving: false, moved: 0, key: '', // A match changing hands; the key a host's room is taken over with
                secret: '', since: 0, reopening: false, // What the relay knows a host by, since when it has, and that it's after its room again
                ids: new Map(), numbers: new Map(), next: 1, // The relay's id of each player, and the number the program knows
                added: 0, addedSince: 0, rest: 0, measured: false, least: 0, leastOf: 0, heard: false,
            };
            return room;
        }

        // Of the relays /servers answered, the one of the region whose relay answers this page first: through the balancer it
        // would be the one nearest that. The first listed if none does in 5 s, null with none listed
        async function nearest(servers) {
            const list = (servers.body.servers || []).filter(s => !s.draining && s.region && s.host);
            if (!list.length) return null;
            const pings = list.map(s => fetch(`${String(s.apiEndpoint).replace(/\/+$/, '')}/ping`, { cache: 'no-store' })
                .then(response => { if (!response.ok) throw new Error(); return s; }));
            return Promise.race([Promise.any(pings).catch(() => list[0]), wait(5000).then(() => list[0])]);
        }

        async function host(r) {
            const servers = await ask('/servers');
            if (room !== r) return;
            if (servers.status !== 200) return refused(r, 'listing its relays', servers);
            const picked = await nearest(servers);
            if (room !== r) return;
            if (!picked) return say(r, 'PurrLay has no free relay right now. Try again in a minute');
            // Allocated at once, a new code if the relay has the room already: no `GET /join` probe first, whose 404
            // for a free code a browser prints in red on the page's console on every open
            for (let tries = 1; ; tries++) {
                const allocated = await ask('/allocate_ws', { name: r.code, region: picked.region });
                if (room !== r) return;
                if (allocated.status === 200) return connect(r, picked.host, allocated.body);
                const taken = allocated.status === 409 || /already (exists|registered)/i.test(allocated.text);
                if (!taken) return refused(r, 'opening a room', allocated);
                if (r.chosen) return codeTaken(r);
                if (tries >= 5) return say(r, 'PurrLay found no free room code. Try again');
                r.code = newCode();
            }
        }

        // A host whose connection to the relay closed, as a phone's does going from Wi-Fi to mobile data, keeps its match,
        // with no one hearing it, and asks for its room again until it has it. A claim with its own secret, granted, leaves
        // the players still in the room in it. A room that's gone, as one is that its host leaves alone, is opened again
        // under its code, so an invite goes on working. Refused, a player has taken the match over. At once the first time,
        // then every 3 s, each answer waited for 10 s: a network that just changed may never bring one.
        async function reopen(r) {
            const soon = !r.reopening && performance.now() - r.since > 3000;
            if (!r.reopening) printErr(`purr: lost the connection to PurrLay's relay; room ${r.code} opens again once it's back`);
            r.reopening = true;
            r.live = r.reachable = r.advertised = false;
            r.key = ''; // Another comes with the room
            const gone = () => room !== r || r.failed;
            const again = async (path, headers) => {
                const given = new AbortController();
                const timer = setTimeout(() => given.abort(), 10000);
                const answer = await ask(path, headers, given.signal);
                clearTimeout(timer);
                return answer;
            };
            // Whether a refusal stands however often it's asked again: PurrLay said no, rather than that it can't now
            const forGood = ({ status }) => status >= 400 && status < 500 && ![408, 409, 429].includes(status);
            for (let first = soon; ; first = false) {
                if (!first) await wait(3000);
                if (gone()) return;
                const claim = await again('/migration/claim', { name: r.code, migration_secret: r.secret });
                if (gone()) return;
                if (claim.status === 200) return connect(r, claim.body.host, claim.body);
                if (claim.status === 403 && r.ids.size === 0 && !r.chosen) {
                    // No one was in it to take it over: it was granted to this page, and the answer never got here
                    printErr(`purr: room ${r.code} can't be opened again, so the match gets another code`);
                    r.code = newCode();
                } else if (claim.status === 403) {
                    return say(r, "another player took the match over while this page had lost PurrLay's relay");
                } else if (!roomGone(claim)) {
                    if (forGood(claim)) return refused(r, 'opening the room again', claim);
                    continue;
                }
                const servers = await again('/servers');
                if (gone()) return;
                if (forGood(servers)) return refused(r, 'listing its relays', servers);
                const picked = servers.status === 200 && await nearest(servers);
                if (gone()) return;
                if (!picked) continue;
                const allocated = await again('/allocate_ws', { name: r.code, region: picked.region });
                if (gone()) return;
                if (allocated.status === 200) {
                    r.ids.clear(); // A new room, with none of the last one's players
                    r.numbers.clear();
                    return connect(r, picked.host, allocated.body);
                }
                if (forGood(allocated)) return refused(r, 'opening the room again', allocated); // (One that's there still is claimed)
            }
        }

        async function join(r) {
            for (;;) {
                const joined = await ask('/join', { name: r.code });
                if (room !== r) return;
                if (joined.status === 200) return connect(r, joined.body.host, joined.body);
                if (joined.status !== 404) return refused(r, 'joining the room', joined);
                // Its host may still be opening it
                if (performance.now() - r.opened > 10000) return say(r, `no room has the code ${r.code}`);
                await wait(500);
                if (room !== r) return;
            }
        }

        // A match changing hands: take the room
        // over with its key, the secret its players had, which PurrLay grants
        // to the first to ask once its host is gone; the others are refused
        // and join whoever took it, with the secret PurrLay now gives players.
        async function migrate(r, key) {
            // Refused by the relay it was sent to, let go, or left waiting: the host it was to join went, and no one hosts
            // the room, or another player took the match over since the room said how to join, and it has other secrets
            // now. Up to 20 s in all (room_migrate)
            r.again = async () => {
                await wait(250);
                if (room === r && !r.failed) await migrate(r, key);
            };
            const claim = await ask('/migration/claim', { name: r.code, migration_secret: key });
            if (staying && staying.code === r.code) leaveNow();
            if (room !== r) return;
            if (claim.status === 200) {
                r.hosting = true;
                return connect(r, claim.body.host, claim.body);
            }
            if (roomGone(claim)) return ended(r);
            if (claim.status !== 403 && claim.status !== 409) return refused(r, 'taking the match over', claim);
            const current = await ask('/migration/current', { name: r.code });
            if (room !== r) return;
            if (roomGone(current)) return ended(r);
            if (current.status !== 200) return refused(r, "finding the match's new host", current);
            connect(r, current.body.host, current.body);
        }

        // A host's room key, once the relay has its room: the secret its players sign in with
        async function readKey(r) {
            const current = await ask('/migration/current', { name: r.code });
            const secret = current.body.secret;
            if (room === r && current.status === 200 && typeof secret === 'string' && /^[0-9A-Za-z]{1,32}$/.test(secret)) r.key = secret;
        }

        function connect(r, host, answer) {
            if (!host || !answer.secret || !answer.port) return say(r, "PurrLay's balancer didn't say where its relay is");
            if (r.hosting) r.secret = answer.secret;
            const hello = encoder.encode(JSON.stringify({
                roomName: answer.roomName || r.code, clientSecret: answer.secret, nat: false, webRtcP2P: false,
                keepAlive: r.hosting ? true : undefined })); // Its promise to say something every 10 seconds, kept below
            // Its offers go to the balancer the room is of, and nowhere else
            const offers = String(answer.webRtcUrl || '');
            if (!blocked && offers.startsWith(base()) && /^\/relay\/[0-9a-f]{32}\/webrtc\/offer$/.test(offers.slice(base().length))) {
                let link = null;
                try { link = relayChannel(offers); } catch { /* No WebRTC here */ }
                if (link) return go(r, link, hello, () => overWebSocket(r, host, answer, hello));
            }
            overWebSocket(r, host, answer, hello);
        }

        function overWebSocket(r, host, answer, hello) {
            const url = `${answer.ssl ? 'wss' : 'ws'}://${host}:${answer.port}/`;
            let ws;
            try {
                ws = new WebSocket(url);
            } catch (error) {
                return say(r, `can't reach PurrLay's relay at ${url}: ${error.message}`);
            }
            ws.binaryType = 'arraybuffer';
            go(r, ws, hello, null);
        }

        // Says who this page is on the way to the relay `link`. `otherwise`, for WebRTC: goes another way, where this one
        // isn't there, or isn't in 4 s.
        function go(r, link, hello, otherwise) {
            r.ws = link;
            r.direct = !!otherwise;
            // The relay reached, the room's code is known; its invite waits for the relay's welcome
            link.onopen = () => {
                if (room === r) r.reachable = true;
                r.asked = true;
                link.send(hello);
                if (r.moving && !r.hosting) setTimeout(() => {
                    if (r.ws !== link || r.live) return;
                    link.close();
                    lost();
                }, 2000);
            };
            r.asked = r.refused = false;
            link.onmessage = event => {
                if (room === r && r.ws === link && event.data instanceof ArrayBuffer) heard(r, new Uint8Array(event.data));
            };
            // The host's, ahead of the relay's welcome, is dropped
            if (r.direct) link.ondatagram = event => { if (r.live) link.onmessage(event); };
            const lost = () => {
                if (room !== r || r.ws !== link) return;
                clearInterval(r.timer);
                r.ws = null;
                if (!r.live && r.moving && !r.hosting && r.asked) r.again().catch(error => say(r, error.message));
                else if (!r.live && otherwise && !r.refused) otherwise();
                else if (!r.hosting && r.live) r.failed = true;
                else if (r.hosting && !r.failed && (r.live || r.reopening)) reopen(r).catch(error => say(r, error.message));
                else say(r, r.hosting ? "PurrLay's relay closed the connection before the room was open"
                    : "couldn't reach the room's host through PurrLay");
            };
            link.onclose = lost;
            if (otherwise) {
                // A page that stood still meanwhile, loading its game, heard nothing: that doesn't count
                let tried = 0, looked = performance.now();
                const look = setInterval(() => {
                    if (r.ws !== link || link.readyState !== 0) return clearInterval(look);
                    tried += Math.min(performance.now() - looked, 1000);
                    looked = performance.now();
                    if (tried < 4000) return;
                    clearInterval(look);
                    blocked = true;
                    link.close();
                    lost();
                }, 250);
            }
            if (r.reopening) setTimeout(() => { // A network that just changed may never say it's not there
                if (r.ws !== link || r.live) return;
                link.close();
                lost();
            }, 10000);
        }

        function heard(r, m) {
            if (!r.live) {
                if (m.length === 1 && m[0] === 3) { // Authenticated
                    r.live = r.advertised = true;
                    r.since = performance.now();
                    if (r.reopening) printErr(`purr: room ${r.code} is open again`);
                    r.reopening = false;
                    if (r.moving) r.moved = r.hosting ? 1 : 2;
                    if (r.hosting) readKey(r).catch(() => {});
                    // A quiet host tells the relay it's there. One that says nothing for 15 seconds may lose its room
                    if (r.hosting) r.timer = setInterval(() => {
                        if (r.ws && r.ws.readyState === WebSocket.OPEN && performance.now() - r.sent > 4000) {
                            r.ws.send(new Uint8Array([0]));
                            r.sent = performance.now();
                        }
                    }, 5000);
                } else if (m.length === 1 && m[0] === 4 && (r.refused = r.reopening || (r.moving && !r.hosting))) {
                    r.ws.close(); // Asked for again, as it closes
                } else if (m.length === 1 && m[0] === 4) {
                    say(r, r.hosting ? "PurrLay's relay refused this machine as the room's host"
                        : "PurrLay's relay refused this machine as a player of the room");
                }
                return;
            }
            // The way back's half of what `Purr.lag` adds
            const deliver = (from, bytes) => {
                const put = () => {
                    if (room === r && r.inbox.length < 4096) r.inbox.push([from, bytes, performance.now()]);
                };
                const late = Math.floor(added(r) / 2);
                if (late > 0) setTimeout(put, late);
                else put();
            };
            if (!r.hosting) return deliver(0, m.slice());
            if (m.length < 5) return;
            const v = new DataView(m.buffer, m.byteOffset, m.byteLength);
            if (m[0] === 0) { // Players joined
                for (let at = 1; at + 4 <= m.length; at += 4) {
                    const id = v.getInt32(at, true);
                    if (r.ids.has(id)) continue;
                    const number = r.next++;
                    r.ids.set(id, number);
                    r.numbers.set(number, id);
                }
            } else if (m[0] === 1) { // One left
                const id = v.getInt32(1, true);
                r.numbers.delete(r.ids.get(id));
                r.ids.delete(id);
            } else if (m[0] === 2) { // One's datagram
                const number = r.ids.get(v.getInt32(1, true));
                if (number !== undefined) deliver(number, m.slice(5));
            }
        }

        return {
            room_host(codePtr) {
                const code = string(codePtr);
                blocked = false;
                const r = open(true, code || newCode());
                r.chosen = !!code;
                host(r).catch(error => say(r, error.message));
                return r.number;
            },
            room_join(codePtr) {
                const code = string(codePtr).replace(/\s+/g, '').toUpperCase();
                blocked = false;
                const r = open(false, code);
                if (!/^[2-9A-HJ-NP-Z]{6}$/.test(code)) say(r, `'${code}' isn't a room code. A code is 6 letters and digits, like K7QF2M`);
                else join(r).catch(error => say(r, error.message));
                return r.number;
            },
            room_migrate(codePtr, keyPtr) {
                const r = open(false, string(codePtr));
                const key = string(keyPtr);
                r.moving = true;
                if (!/^[0-9A-Za-z]{1,32}$/.test(key)) say(r, "can't take over this match's room, because its key is invalid");
                else migrate(r, key).catch(error => say(r, error.message));
                if (staying && staying.code === r.code) stay(10000); // Until PurrLay answers
                setTimeout(() => {
                    if (room === r && !r.moved) say(r, "the match's new host didn't reach PurrLay's relay in time");
                }, 20000);
                return r.number;
            },
            // The key of the room it hosts into `out` (33 bytes), "" until PurrLay says it
            room_key(outPtr) {
                const key = room && room.hosting && room.live && !room.failed ? room.key : '';
                u8().set(encoder.encode(key), outPtr);
                u8()[outPtr + key.length] = 0;
            },
            // A host ending its match sends its players away first: PurrLay keeps a
            // room whose host left with players in it, for one of them to take
            // over. A kick only closes a player's connection, and the player is
            // out once that's done, which the relay says ([1][id]): the
            // connection, apart from the room now, closes once each one left,
            // or after 2 s.
            room_end(number) {
                const r = room;
                if (!r || r.number !== number || !r.hosting || !r.ws) return;
                const ws = ending = r.ws;
                r.ws = null; // Closing the room leaves it be, and its closing opens no room again
                clearInterval(r.timer);
                if (!r.live || ws.readyState !== WebSocket.OPEN || r.ids.size === 0) return ws.close();
                const staying = new Set(r.ids.keys());
                for (const id of staying) {
                    const away = new Uint8Array(5);
                    away[0] = 2; // Send one away
                    new DataView(away.buffer).setInt32(1, id, true);
                    ws.send(away);
                }
                const timer = setTimeout(() => ws.close(), 2000);
                ws.onclose = () => clearTimeout(timer);
                ws.onmessage = event => {
                    const m = event.data instanceof ArrayBuffer ? new Uint8Array(event.data) : null;
                    if (!m || m.length < 5 || m[0] !== 1) return;
                    staying.delete(new DataView(m.buffer).getInt32(1, true));
                    if (staying.size === 0) ws.close();
                };
            },
            room_send(number, to, ptr, size) {
                const r = room;
                const ws = r && r.number === number && r.live ? r.ws : null;
                // Like UDP, what would queue up is lost
                if (!ws || ws.readyState !== WebSocket.OPEN || ws.bufferedAmount >= 262144) return;
                const direct = r.direct;
                const front = (r.hosting ? 5 : 0) + (direct ? 1 : 0); // What the relay reads before the datagram
                const bytes = new Uint8Array(front + size);
                if (r.hosting) {
                    const id = r.numbers.get(to);
                    if (id === undefined) return;
                    bytes[0] = 1; // Send to one
                    new DataView(bytes.buffer).setInt32(1, id, true);
                } else if (size <= 1) return; // The relay drops a player's message of one byte
                if (direct) bytes[front - 1] = 4; // Like UDP
                bytes.set(u8().subarray(ptr, ptr + size), front);
                const go = () => { if (ws.readyState === WebSocket.OPEN) direct ? ws.sendDatagram(bytes) : ws.send(bytes); };
                r.sent = performance.now();
                const late = Math.ceil(added(r) / 2); // The way there's half of what `Purr.lag` adds
                if (late > 0) setTimeout(go, late);
                else go();
            },
            // A WebSocket loses nothing: the program sends all once there
            room_reliable: number => room && room.number === number && room.live && room.ws && !room.direct ? 1 : 0,
        };
    }
    // The program takes its imports as it's made, which is before the page released it (a page that
    // waits may name its relay until then): each call that differs asks which relay it's on.
    const purrLay = purrLayRooms();
    for (const name of Object.keys(purrLay)) {
        const own = platform[name], lay = purrLay[name];
        platform[name] = (a, b, c, d) => onPurrLay ? lay(a, b, c, d) : own(a, b, c, d);
    }

    // A page that puts a newer build in its program's place (a dev server's) gives the next one the room the program is
    // in, with everyone connected: `next.takeRoom(last)`, once the next is ready and before the last is disposed of. The
    // connections stay this page's, whose room calls now read and write the next one's memory. The first room the next
    // program opens or joins is then the one it was given, when it is the same.
    const own = {};
    for (const name of Object.keys(platform)) if (name.startsWith('room_')) own[name] = platform[name];
    let rooms = {
        calls: own,
        held: () => room,
        close: closeRoom,
        leave: () => leaveRelay(), // As the page closes
        serve(next) { // Nothing else of this page runs any more
            memory = next.memory;
            printErr = next.printErr;
            lagOf = next.config;
        },
    };
    let given = false, gaveRoom = false;
    for (const name of Object.keys(own)) platform[name] = (a, b, c, d) => rooms.calls[name](a, b, c, d);
    const takeGiven = same => {
        const r = given ? rooms.held() : null;
        given = false;
        return r && !r.failed && same(r) ? r.number : 0;
    };
    platform.room_host = codePtr => {
        const code = string(codePtr);
        return takeGiven(r => r.hosting && (!code || r.code === code)) || rooms.calls.room_host(codePtr);
    };
    platform.room_join = codePtr => {
        const code = string(codePtr).replace(/\s+/g, '').toUpperCase();
        return takeGiven(r => !r.hosting && r.code === code) || rooms.calls.room_join(codePtr);
    };
    config.giveRoom = () => {
        gaveRoom = true;
        return rooms;
    };
    config.leaveRoom = () => rooms.close();
    config.takeRoom = last => {
        if (!last.room || !last.giveRoom) return false;
        rooms.close(); // One the program opened by itself as it started
        rooms = last.giveRoom();
        given = true;
        rooms.serve({ memory, printErr, config });
        return true;
    };

    // A function the program imports but this file lacks fails when called,
    // with its name, rather than stopping the page from loading.
    const lenient = (module, functions, missing) => new Proxy(functions, {
        get: (target, name) => name in target ? target[name] : (...unused) => missing(module, String(name)),
    });

    // -----------------------------------------------------------------------

    function fail(error) {
        stopped = true;
        failed = true;
        endThreads();
        flush(1);
        flush(2);
        if (!failure) failure = why(error);
        printErr('purr: ' + (error && error.stack || error));
        progress('error', 0, 0, error);
        broken(error);
        if (config.onAbort) config.onAbort(error, failure);
    }

    // The game's calls in a failure's stack, innermost first: read from the build's line table, where it has one
    let gameTrace = () => [];
    // <purr lines>
    // A page made with --distribution leaves these lines out, as its program has no line table.
    gameTrace = stack => {
        // Chrome's "at f (wasm://wasm/...:wasm-function[12]:0x4a2f)", Firefox's "f@...:wasm-function[12]:0x4a2f": the
        // module's offsets, and the table's are the code section's
        const addresses = [];
        for (const [, hex] of stack.matchAll(/wasm-function\[\d+\]:0x([0-9a-f]+)/gi)) {
            if (parseInt(hex, 16) >= codeAt) addresses.push(parseInt(hex, 16) - codeAt);
        }
        const trace = [];
        for (const place of addresses.length ? placesOf(addresses).flat() : []) {
            const last = trace[trace.length - 1];
            if (!place || !/\.purr$/i.test(place.file)) continue;
            if (!last || last.file !== place.file || last.line !== place.line || last.column !== place.column) trace.push(place);
        }
        return trace;
    };

    // The DWARF line table's rows for addresses in the program's code, each with the calls it's in that the compiler
    // inlined, innermost first: [{ file, line, column }, ...] each, or null
    function placesOf(addresses) {
        const section = name => WebAssembly.Module.customSections(module, name)[0];
        const table = section('.debug_line');
        const found = addresses.map(() => null);
        const filesAt = new Map(); // The files each part of the table names, by where it starts
        if (!table) return found;
        const debugStr = section('.debug_str'), lineStr = section('.debug_line_str');
        const bytes = new Uint8Array(table), data = new DataView(table);
        let at = 0;
        const u8 = () => bytes[at++];
        const u16 = () => { at += 2; return data.getUint16(at - 2, true); };
        const u32 = () => { at += 4; return data.getUint32(at - 4, true); };
        const u64 = () => { at += 8; return data.getUint32(at - 8, true) + data.getUint32(at - 4, true) * 2 ** 32; };
        const leb = signed => {
            let value = 0, scale = 1, byte;
            do {
                byte = u8();
                value += (byte & 0x7f) * scale;
                scale *= 128;
            } while (byte & 0x80);
            return signed && byte & 0x40 ? value - scale : value;
        };
        const textAt = (from, offset) => {
            if (!from) return '';
            const all = new Uint8Array(from), end = all.indexOf(0, offset);
            return decoder.decode(all.subarray(offset, end < 0 ? all.length : end));
        };
        const text = () => {
            const from = at;
            while (at < bytes.length && bytes[at]) at++;
            return decoder.decode(bytes.subarray(from, at++));
        };
        const joined = (dir, name) => !dir || /^([a-z]:)?[\\/]/i.test(name) ? name : `${dir.replace(/[\\/]$/, '')}/${name}`;

        while (at < bytes.length) {
            const start = at;
            let length = u32(), wide = false;
            if (length === 0xffffffff) { length = u64(); wide = true; }
            const offset = () => wide ? u64() : u32();
            const end = at + length;
            const version = u16();
            let addressSize = 4;
            if (version >= 5) { addressSize = u8(); u8(); }
            const headerLength = offset();
            const code = at + headerLength;
            const step = u8();
            if (version >= 4) u8(); // Operations an instruction: 1, wasm not being VLIW
            u8(); // Whether a row is a statement, at first
            const lineBase = u8() << 24 >> 24, lineRange = u8(), opcodeBase = u8();
            const lengths = [0];
            for (let i = 1; i < opcodeBase; i++) lengths.push(u8());
            const files = [];
            if (version >= 5) {
                const forms = { // Of an entry's part
                    0x08: text, 0x0e: () => textAt(debugStr, offset()), 0x1f: () => textAt(lineStr, offset()),
                    0x0b: u8, 0x05: u16, 0x06: u32, 0x07: u64, 0x0f: () => leb(),
                    0x1e: () => { at += 16; return 0; }, 0x09: () => { at += leb(); return 0; },
                };
                const entries = () => {
                    const parts = [], list = [];
                    for (let n = u8(); n > 0; n--) parts.push([leb(), leb()]);
                    for (let n = leb(); n > 0; n--) {
                        const entry = { path: '', dir: 0 };
                        for (const [kind, form] of parts) {
                            if (!forms[form]) return null;
                            const value = forms[form]();
                            if (kind === 1) entry.path = value;
                            else if (kind === 2) entry.dir = value;
                        }
                        list.push(entry);
                    }
                    return list;
                };
                const dirs = entries(), named = dirs && entries();
                if (!named) return found; // Another compiler's table
                for (const f of named) files.push(joined(dirs[f.dir] ? dirs[f.dir].path : '', f.path));
            } else {
                const dirs = [''];
                for (let dir = text(); dir; dir = text()) dirs.push(dir);
                files.push('');
                for (let name = text(); name; name = text()) {
                    files.push(joined(dirs[leb()] || '', name));
                    leb();
                    leb();
                }
            }
            filesAt.set(start, files);
            at = code;
            let address = 0, file = 1, line = 1, column = 0, last = null;
            const row = () => {
                for (let i = 0; last && i < addresses.length; i++) {
                    if (last.address > addresses[i] || addresses[i] >= address) continue;
                    found[i] = last.line ? { file: files[last.file] || '', line: last.line, column: last.column } : null;
                }
                last = { address, file, line, column };
            };
            while (at < end) {
                const op = u8();
                if (op >= opcodeBase) {
                    address += Math.floor((op - opcodeBase) / lineRange) * step;
                    line += lineBase + (op - opcodeBase) % lineRange;
                    row();
                } else if (op === 0) {
                    const size = leb(), next = at + size, kind = u8();
                    if (kind === 1) { // The end of a sequence
                        row();
                        last = null;
                        address = 0; file = 1; line = 1; column = 0;
                    } else if (kind === 2) address = addressSize === 8 ? u64() : u32();
                    else if (kind === 3) files.push(text()); // Named in the program (DWARF 4 and before)
                    at = next;
                } else if (op === 1) row();
                else if (op === 2) address += leb() * step;
                else if (op === 3) line += leb(true);
                else if (op === 4) file = leb();
                else if (op === 5) column = leb();
                else if (op === 8) address += Math.floor((255 - opcodeBase) / lineRange) * step;
                else if (op === 9) address += u16();
                else for (let n = lengths[op] || 0; n > 0; n--) leb();
            }
            at = end;
        }
        let calls = [];
        try { calls = inlinedAt(addresses, filesAt); } catch { /* Data it can't read: the lines are without those calls */ }
        return found.map((place, i) => place && [place, ...calls[i] || []]);
    }

    // The calls an optimized build has the called code in place of, which no stack has: for each address, the places of
    // those it's in, innermost first (.debug_info, DWARF 4, as purr's compiler writes it)
    function inlinedAt(addresses, filesAt) {
        const section = name => WebAssembly.Module.customSections(module, name)[0];
        const calls = addresses.map(() => []);
        const info = section('.debug_info'), abbreviations = section('.debug_abbrev'), ranges = section('.debug_ranges');
        if (!info || !abbreviations) return calls;
        const reader = (from, at) => {
            const data = new DataView(from);
            const its = {
                at,
                u8: () => data.getUint8(its.at++),
                u16: () => data.getUint16((its.at += 2) - 2, true),
                u32: () => data.getUint32((its.at += 4) - 4, true),
                leb: () => {
                    let value = 0, scale = 1, byte;
                    do {
                        byte = its.u8();
                        value += (byte & 0x7f) * scale;
                        scale *= 128;
                    } while (byte & 0x80);
                    return value;
                },
            };
            return its;
        };
        // What each code of an entry stands for: its tag, whether others are in it, and its parts with the form of each
        const known = new Map();
        const kindsAt = offset => {
            if (known.has(offset)) return known.get(offset);
            const kinds = [], from = reader(abbreviations, offset);
            for (let code = from.leb(); code; code = from.leb()) {
                const kind = kinds[code] = { tag: from.leb(), holds: from.u8() === 1, parts: [] };
                for (let part = from.leb(), form = from.leb(); part || form; part = from.leb(), form = from.leb()) kind.parts.push([part, form]);
            }
            known.set(offset, kinds);
            return kinds;
        };
        for (let next = 0; next < info.byteLength;) {
            const from = reader(info, next), length = from.u32();
            next = from.at + length;
            if (length === 0xffffffff || from.u16() !== 4) return calls; // Another compiler's
            const end = next, kinds = kindsAt(from.u32());
            from.u8(); // An address's size
            const skip = size => { from.at += size; return 0; };
            const text = () => { while (from.u8()); return 0; };
            const forms = {
                0x01: from.u32, 0x03: () => skip(from.u16()), 0x04: () => skip(from.u32()), 0x05: from.u16, 0x06: from.u32, 0x07: () => skip(8),
                0x08: text, 0x09: () => skip(from.leb()), 0x0a: () => skip(from.u8()), 0x0b: from.u8, 0x0c: from.u8, 0x0d: from.leb, 0x0e: from.u32,
                0x0f: from.leb, 0x10: from.u32, 0x11: from.u8, 0x12: from.u16, 0x13: from.u32, 0x14: () => skip(8), 0x15: from.leb, 0x17: from.u32,
                0x18: () => skip(from.leb()), 0x19: () => 1, 0x20: () => skip(8),
            };
            let base = 0, files = null;
            // Which of the addresses are in an entry's code: from its `low` on for `high` bytes, or in its `ranges`
            const within = its => {
                const spans = [];
                if (its.ranges !== undefined && ranges) {
                    const list = reader(ranges, its.ranges);
                    for (let on = base, low = list.u32(), high = list.u32(); low || high; low = list.u32(), high = list.u32()) {
                        if (low === 0xffffffff) on = high;
                        else spans.push([on + low, on + high]);
                    }
                } else if (its.high !== undefined) spans.push([its.low, its.low + its.high]);
                return addresses.map((_, i) => i).filter(i => spans.some(([low, high]) => low <= addresses[i] && addresses[i] < high));
            };
            for (let depth = 0; from.at < end;) {
                const kind = kinds[from.leb()];
                if (!kind) { // The end of what's in an entry
                    if (--depth <= 0) break;
                    continue;
                }
                const its = {};
                for (const [part, form] of kind.parts) {
                    if (!forms[form]) return calls;
                    const value = forms[form]();
                    const name = { 0x10: 'lines', 0x11: 'low', 0x12: 'high', 0x55: 'ranges', 0x57: 'column', 0x58: 'file', 0x59: 'line' }[part];
                    if (name) its[name] = value;
                }
                if (kind.tag === 0x11) { // A file compiled
                    base = its.low || 0;
                    files = filesAt.get(its.lines);
                    if (!files || !within(its).length) break;
                } else if (kind.tag === 0x1d) { // A call inlined: those it's in itself came before it
                    for (const i of within(its)) calls[i].unshift({ file: files[its.file] || '', line: its.line || 0, column: its.column || 0 });
                }
                if (kind.holds) depth++;
            }
        }
        return calls;
    }
    // </purr lines>

    // Why the program stopped, for whoever shows it: `message` whole, with what to do; `reason`, what the runtime said
    // of it; `output`, what the program printed before; and where the build says it, `at` and `trace`, the game's line
    // and the calls it came through. `ended`: the exit code of a program that wasn't stopped by an `error`.
    function why(error, ended) {
        const stack = String(error && error.stack || error);
        // The runtime's own words are its last line, "purr: ...", with the lines indented under it. Where the browser is
        // what stopped it, that line is of something else before: a warning, and no reason
        const browsers = !ended && error && (error.name === 'RangeError' || error.name === 'InternalError' || error.name === 'RuntimeError' && !/unreachable/i.test(error.message));
        let from = printed.length, reason;
        while (from > 0 && /^\s/.test(printed[from - 1])) from--;
        if (!browsers && from > 0 && printed[from - 1].startsWith('purr: ')) {
            from--;
            reason = [printed[from].slice(6), ...printed.slice(from + 1)].join('\n');
        } else {
            from = printed.length;
            reason = ended ? `it ended with exit code ${ended}`
                : !error || !error.message ? String(error)
                : error.message === 'unreachable' ? 'it stopped without a reason (wasm trap `unreachable`)'
                : error.name === 'RuntimeError' ? `the browser stopped it: ${error.message}`
                : error.message;
        }
        const output = printed.slice(Math.max(0, from - 8), from);

        let trace = [];
        try { if (!ended && module) trace = gameTrace(stack); } catch { /* A table it can't read: the message is without the line */ }
        // A build with no line table still says where a Debug.Assert was
        const asserted = /^assertion failed at (.+):(\d+): /.exec(reason);
        if (!trace.length && asserted) trace = [{ file: asserted[1], line: Number(asserted[2]), column: 0 }];
        const at = trace[0];

        const place = p => `${p.file}:${p.line}${p.column ? `:${p.column}` : ''}`;
        const indented = reason.replace(/\n/g, '\n  ');
        const again = config.again || 'Reload the page to start again.';
        let message = ended ? `the game's program ended: ${indented}`
            : !module ? `the game couldn't start: ${indented}` // It wasn't downloaded, or isn't a program
            : `the game's program failed${at && !reason.includes(`${at.file}:${at.line}`) ? ` at ${place(at)}` : ''}: ${indented}`;
        if (trace.length > 1) message += `\nCalled from ${trace.slice(1, 4).map(place).join(', from ')}.`;
        if (output.length) message += `\nWhat it printed last:\n${output.map(text => `  ${text}`).join('\n')}`;
        message += '\n' + (at ? `Fix ${at.file.replace(/^.*[\\/]/, '')}:${at.line}, then build again and reload the page.`
            : ended || !module ? again
            : !WebAssembly.Module.customSections(module, '.debug_line').length ? 'Build without --distribution to see which line it stopped at.'
            : `It stopped outside the game's own code. ${again}`);
        return { message, reason, output, ...(at ? { at, trace } : {}) };
    }

    // -----------------------------------------------------------------------
    // Threads (wasi-threads). Programs import their memory, which they're built
    // to share between threads. Where the page is cross-origin isolated, it is
    // shared, and each thread the program starts (pthread_create, through
    // thread-spawn) is a worker running the same program on it. Elsewhere,
    // browsers won't share memory: the program gets memory of its own, and runs
    // on one thread (purr_web_threads says 1), with the same results.

    const canShare = typeof SharedArrayBuffer !== 'undefined' && globalThis.crossOriginIsolated === true;
    let module = null;   // The running program, compiled: its threads instantiate it too
    let codeAt = 0;      // Where its code section's contents start in its bytes
    let shared = false;  // Its memory is shared
    let threads = [];    // Its workers
    let nextThread = 1;
    let saidOneThread = false;

    // A page that can't share memory plays all the same, only slower: said once, in the browser's console, with
    // what is in the way on this page and what to change.
    function sayOneThread() {
        if (saidOneThread) return;
        saidOneThread = true;
        const headers = 'the headers Cross-Origin-Opener-Policy: same-origin and Cross-Origin-Embedder-Policy: require-corp';
        const hosted = 'If a site hosts the game for you, look for a SharedArrayBuffer option in its settings.';
        const why = globalThis.crossOriginIsolated === true ? 'This browser doesn\'t have it. Use a current one.'
            : location.protocol === 'file:' ? `This page was opened from disk. Serve its folder with ${headers}.`
            : globalThis.isSecureContext === false ? `This page is on http://. Serve it over https:// or from localhost, with ${headers}.`
            : globalThis.parent && globalThis.parent !== globalThis ? `This page is in a frame. It and the page around it both need ${headers}, `
                + `and the iframe needs allow="cross-origin-isolated". ${hosted}`
            : `Serve this page with ${headers}. ${hosted}`;
        console.warn('purr: this page has no shared memory (SharedArrayBuffer), so the game runs on one thread: it\'s slower, and '
            + `compiled workers can't start outside a match. ${why}`);
    }

    function endThreads() {
        for (const worker of threads) worker.terminate();
        threads = [];
    }

    // What purr.js reads of a program's bytes before it's compiled, since browsers don't say: the memory it
    // imports (env.memory: its limits, and where their flags are in its bytes), and where its code section's
    // contents start (for a fault's addresses, why).
    function programSections(bytes) {
        let at = 8; // After the magic number and version
        let memory = null, code = 0;
        const leb = () => {
            let value = 0, scale = 1, byte;
            do {
                byte = bytes[at++];
                value += (byte & 0x7f) * scale;
                scale *= 128;
            } while (byte & 0x80);
            return value;
        };
        const name = () => {
            const length = leb();
            at += length;
            return decoder.decode(bytes.subarray(at - length, at));
        };
        while (at < bytes.length) {
            const id = bytes[at++];
            const end = leb() + at;
            if (id === 10) { // The code: the custom sections after it are its DWARF
                code = at;
                break;
            }
            for (let count = id === 2 ? leb() : 0; count > 0 && !memory; count--) { // The imports
                const from = name(), field = name(), kind = bytes[at++];
                if (kind === 0) leb(); // A function: its type
                else if (kind === 3) at += 2; // A global: its type, and whether it changes
                else if (kind === 4) { at++; leb(); } // A tag
                else { // A table's or a memory's limits, after a table's element type
                    if (kind === 1) at++;
                    const flagsAt = at, flags = bytes[at++];
                    const initial = leb(), maximum = flags & 1 ? leb() : undefined;
                    if (kind === 2 && from === 'env' && field === 'memory') {
                        memory = { flagsAt, shared: (flags & 2) !== 0, initial, maximum };
                    }
                }
            }
            at = end;
        }
        return { memory, code };
    }

    // What each thread's worker runs: the program on the page's memory, from
    // wasi_thread_start, with WASI's output, clock and random numbers. What
    // only the page has (rooms, files, fetches) fails on a thread.
    function threadMain() {
        onmessage = ({ data: { module, memory, tid, startArg, origin } }) => {
            const decoder = new TextDecoder();
            const view = () => new DataView(memory.buffer);
            const u8 = () => new Uint8Array(memory.buffer);
            let exited = false; // exit() ends a thread by throwing
            const wasi = {
                fd_write(fd, iovs, count, writtenPtr) {
                    let text = '', written = 0;
                    for (let i = 0; i < count; i++) {
                        const ptr = view().getUint32(iovs + i * 8, true), len = view().getUint32(iovs + i * 8 + 4, true);
                        text += decoder.decode(u8().slice(ptr, ptr + len));
                        written += len;
                    }
                    if (fd === 1 || fd === 2) postMessage({ fd, text });
                    view().setUint32(writtenPtr, written, true);
                    return fd === 1 || fd === 2 ? 0 : 8;
                },
                clock_time_get(id, precision, timePtr) {
                    const ms = id === 0 ? Date.now() : performance.timeOrigin + performance.now() - origin; // The page's clock
                    view().setBigUint64(timePtr, BigInt(Math.round(ms * 1e6)), true);
                    return 0;
                },
                random_get(ptr, len) {
                    const bytes = new Uint8Array(len);
                    for (let at = 0; at < len; at += 65536) crypto.getRandomValues(bytes.subarray(at, Math.min(len, at + 65536)));
                    u8().set(bytes, ptr);
                    return 0;
                },
                sched_yield: () => 0,
                proc_exit(code) {
                    postMessage({ exit: code });
                    exited = true;
                    throw new Error('exit');
                },
            };
            const imports = {};
            for (const { module: from, name, kind } of WebAssembly.Module.imports(module)) {
                imports[from] = imports[from] || {};
                if (kind === 'memory') imports[from][name] = memory;
                else if (from === 'wasi_snapshot_preview1') imports[from][name] = wasi[name] || (() => 52); // ENOSYS
                else imports[from][name] = () => { throw new Error(`${name} only works on the page's own thread`); };
            }
            // A thread that fails says how, with its stack, which the page's own error event would leave out
            try {
                new WebAssembly.Instance(module, imports).exports.wasi_thread_start(tid, startArg);
            } catch (error) {
                if (exited) throw error;
                postMessage({ failed: { name: error && error.name, message: error && error.message || String(error),
                                        stack: error && error.stack } });
            }
        };
    }
    let threadURL = null;

    // thread-spawn: a thread of the running program, as a worker. Its ID, or
    // a negative number when there's none to be had.
    function spawnThread(startArg) {
        if (!shared) return -1;
        try {
            threadURL = threadURL || URL.createObjectURL(new Blob([`(${threadMain})()`], { type: 'text/javascript' }));
            const worker = new Worker(threadURL);
            const tid = nextThread++ & 0x1fffffff;
            worker.onmessage = ({ data }) => {
                if ('exit' in data) {
                    finish(data.exit);
                } else if ('failed' in data) {
                    const error = new Error(data.failed.message);
                    error.name = data.failed.name || 'Error';
                    if (data.failed.stack) error.stack = data.failed.stack;
                    fail(error);
                } else {
                    output(data.fd, data.text);
                }
            };
            worker.onerror = event => fail(event.message || 'a thread failed');
            worker.postMessage({ module, memory, tid, startArg, origin: performance.timeOrigin });
            threads.push(worker);
            return tid;
        } catch (error) {
            printErr('purr: no thread: ' + error);
            return -1;
        }
    }
    // As many as the browser says the machine has processors: both threads of a
    // core that runs two, as it says nothing else. The pool's workers sleep
    // when they have nothing to do (platform/src/jobs.c), so that's no more
    // than the machine can run.
    platform.threads = () => shared ? Math.max(1, Math.min(navigator.hardwareConcurrency || 1, 32)) : 1;

    // Local files live in the page, including while a new build takes over.
    // Load them before main: IndexedDB is asynchronous, whereas a game's
    // whole-file reads and directory queries operate on this memory tree.
    const ioError = { notFound: 1, exists: 2, denied: 3, path: 4, notDirectory: 5,
        notEmpty: 6, space: 7, unavailable: 8, data: 9, failed: 10, timedOut: 11 };
    const fileTrees = new Map();
    const flushTickets = new Map();
    let filesDB = null, filesError = 0, files = null, nextFlush = 0;
    // Web.Fetch: the page's fetch, a ticket each (purr_web.h). The body is
    // capped at the engine's limit (PURR_FETCH_LIMIT), read no further.
    const fetchTickets = new Map();
    const fetchLimit = 64 * 1024 * 1024;
    let nextFetch = 0;
    const sockets = new Map(); // Consensus rooms' connections, a number each
    let nextSocket = 0;
    function headerLines(ptr) {
        const headers = [];
        for (const line of string(ptr).split('\r\n')) {
            const colon = line.indexOf(':');
            if (colon > 0) headers.push([line.slice(0, colon), line.slice(colon + 1).trim()]);
        }
        return headers;
    }
    function textInto(text, out, size) {
        const bytes = encoder.encode(text + '\0');
        u8().set(bytes.length <= size ? bytes : new Uint8Array(1), out);
    }
    // Starts a fetch of `url` and gives its ticket. With no `init` it's
    // Web.Fetch's GET, which only a 2xx answer ends well; with one, a request
    // whose answer is its result whatever its status. `timeout` is the seconds
    // a request may take, to its answer's last byte: a timer aborts it then,
    // and it ends as timed out. 0 is no limit.
    function startFetch(url, init, timeout) {
        do { nextFetch = (nextFetch + 1) >>> 0; } while (!nextFetch || nextFetch >= 0xFFFFFFFE || fetchTickets.has(nextFetch));
        const ticket = nextFetch, control = new AbortController();
        const entry = { done: false, error: 0, status: 0, bytes: null, control, late: false, timer: 0, url, began: performance.now(), took: 0 };
        fetchTickets.set(ticket, entry);
        if (timeout > 0) {
            entry.timer = setTimeout(() => {
                entry.timer = 0;
                if (entry.done) return;
                entry.late = true;
                control.abort();
            }, timeout * 1000);
        }
        (async () => {
            try {
                const response = await fetch(url, { ...(init || {}), signal: control.signal });
                entry.status = response.status;
                entry.took = performance.now() - entry.began;
                if (!init && response.status === 404) { entry.error = ioError.notFound; return; }
                if (!init && !response.ok) { entry.error = ioError.failed; return; }
                if (Number(response.headers.get('content-length')) > fetchLimit) {
                    control.abort();
                    entry.error = ioError.failed;
                    return;
                }
                const parts = [];
                let total = 0;
                if (response.body) {
                    const reader = response.body.getReader();
                    for (;;) {
                        const { done, value } = await reader.read();
                        if (done) break;
                        total += value.length;
                        if (total > fetchLimit) {
                            control.abort();
                            entry.error = ioError.failed;
                            return;
                        }
                        parts.push(value);
                    }
                }
                const bytes = new Uint8Array(total);
                let at = 0;
                for (const part of parts) { bytes.set(part, at); at += part.length; }
                entry.bytes = bytes;
            } catch (error) {
                entry.error = ioError.failed; // No connection, CORS, or aborted
            } finally {
                if (entry.late) { // Its time limit aborted it, wherever it had got to
                    entry.error = ioError.timedOut;
                    entry.bytes = null;
                }
                if (entry.timer) clearTimeout(entry.timer);
                entry.timer = 0;
                entry.done = true;
            }
        })();
        return ticket;
    }
    function storageError(error) {
        return error && error.name === 'QuotaExceededError' ? ioError.space
            : error && error.name === 'SecurityError' ? ioError.denied : ioError.unavailable;
    }
    function fileTree(id) {
        if (!fileTrees.has(id)) {
            const persistent = '/persistent/' + id, temporary = '/temp/' + id;
            fileTrees.set(id, { id, persistent, temporary,
                entries: new Map([[persistent, { directory: true }], [temporary, { directory: true }]]),
                dirty: new Map(), queued: false, chain: Promise.resolve(0) });
        }
        return fileTrees.get(id);
    }
    async function loadFiles() {
        try {
            await new Promise((resolve, reject) => {
                const request = indexedDB.open('purr-files', 1);
                request.onupgradeneeded = () => request.result.createObjectStore('files', { keyPath: ['appId', 'path'] });
                request.onerror = () => reject(request.error);
                request.onblocked = () => reject(new Error('another tab is blocking the file database'));
                request.onsuccess = () => {
                    if (disposed) { request.result.close(); resolve(); return; }
                    filesDB = request.result;
                    filesDB.onversionchange = () => { filesDB.close(); filesDB = null; filesError = ioError.unavailable; };
                    try {
                        const transaction = filesDB.transaction('files', 'readonly');
                        const cursor = transaction.objectStore('files').openCursor();
                        cursor.onsuccess = () => {
                            const at = cursor.result;
                            if (!at) return;
                            const row = at.value;
                            if (typeof row.appId === 'string' && typeof row.path === 'string') {
                                const tree = fileTree(row.appId);
                                if (row.path.startsWith(tree.persistent + '/'))
                                    tree.entries.set(row.path, row.directory ? { directory: true }
                                        : { directory: false, bytes: new Uint8Array(row.data) });
                            }
                            at.continue();
                        };
                        transaction.oncomplete = resolve;
                        transaction.onabort = () => reject(transaction.error);
                    } catch (error) { reject(error); }
                };
            });
        } catch (error) { filesError = storageError(error); }
    }
    let filesReady = null;
    // Saves what's changed, after the saves asked for before it. What is dirty is taken when the
    // save's turn comes, not when it's asked, so a save queued behind another finds nothing left
    // to write.
    function saveFiles(tree) {
        tree.chain = tree.chain.then(() => {
            if (!filesDB || filesError) return filesError || ioError.unavailable;
            const changes = [...tree.dirty];
            if (!changes.length) return 0;
            return new Promise(resolve => {
                let transaction;
                try {
                    // The strict hint asks the browser to flush a save before
                    // completing its transaction, where it supports the hint.
                    try { transaction = filesDB.transaction('files', 'readwrite', { durability: 'strict' }); }
                    catch (error) {
                        if (!(error instanceof TypeError)) throw error;
                        transaction = filesDB.transaction('files', 'readwrite');
                    }
                    transaction.oncomplete = () => {
                        for (const [path, change] of changes)
                            if (tree.dirty.get(path) === change) tree.dirty.delete(path);
                        resolve(0);
                    };
                    transaction.onabort = () => resolve(storageError(transaction.error));
                    const store = transaction.objectStore('files');
                    for (const [path, change] of changes) {
                        if (!change.node) store.delete([tree.id, path]);
                        else store.put({ appId: tree.id, path, directory: change.node.directory,
                            data: change.node.directory ? null : change.node.bytes.buffer });
                    }
                } catch (error) {
                    if (transaction) transaction.abort();
                    resolve(storageError(error));
                }
            });
        });
        return tree.chain;
    }
    function changedFile(tree, path, node) {
        if (node) tree.entries.set(path, node); else tree.entries.delete(path);
        if (path !== tree.persistent && !path.startsWith(tree.persistent + '/')) return;
        tree.dirty.set(path, { node });
        if (!tree.queued) {
            tree.queued = true;
            queueMicrotask(() => { tree.queued = false; saveFiles(tree); });
        }
    }
    function filePath(ptr) {
        if (!files) return { error: ioError.unavailable };
        let path = string(ptr).replaceAll('\\', '/');
        if (!path || /^[A-Za-z]:/.test(path)) return { error: ioError.path };
        if (!path.startsWith('/')) path = files.persistent + '/' + path;
        const parts = [];
        for (const part of path.split('/')) {
            if (!part || part === '.') continue;
            if (part === '..') {
                if (!parts.length) return { error: ioError.denied };
                parts.pop();
            } else parts.push(part);
        }
        path = '/' + parts.join('/');
        const persistent = path === files.persistent || path.startsWith(files.persistent + '/');
        if (!persistent && path !== files.temporary && !path.startsWith(files.temporary + '/'))
            return { error: ioError.denied };
        if (persistent && (filesError || !filesDB)) return { error: filesError || ioError.unavailable };
        return { path, error: 0 };
    }
    function fileParent(path) { return path.substring(0, path.lastIndexOf('/')); }
    function checkParent(path) {
        const parent = files.entries.get(fileParent(path));
        return !parent ? ioError.notFound : !parent.directory ? ioError.notDirectory : 0;
    }
    function fileList(ptr, directories, recursive) {
        const found = filePath(ptr);
        if (found.error) return found;
        const node = files.entries.get(found.path);
        if (!node) return { error: ioError.notFound };
        if (!node.directory) return { error: ioError.notDirectory };
        const prefix = found.path + '/';
        const paths = [...files.entries].filter(([path, entry]) => path.startsWith(prefix)
            && !!entry.directory === !!directories && (recursive || !path.slice(prefix.length).includes('/')))
            .map(([path]) => path).sort();
        return { error: 0, bytes: encoder.encode(paths.map(path => path + '\0').join('')) };
    }
    Object.assign(platform, {
        io_init(id) { files = fileTree(string(id)); },
        io_path(kind, out, capacity) {
            if (!files || (kind !== 1 && kind !== 2)) return -1;
            const bytes = encoder.encode(kind === 1 ? files.persistent : files.temporary);
            if (out && capacity > bytes.length) { u8().set(bytes, out); u8()[out + bytes.length] = 0; }
            return bytes.length;
        },
        io_exists(ptr, directory) {
            const found = filePath(ptr);
            const node = !found.error && files.entries.get(found.path);
            return !!node && !!node.directory === !!directory;
        },
        io_create(ptr, directory) {
            const found = filePath(ptr);
            if (found.error) return found.error;
            const old = files.entries.get(found.path);
            if (directory) {
                if (old) return old.directory ? 0 : ioError.notDirectory;
                const parts = found.path.split('/');
                for (let n = 3; n <= parts.length; ++n) {
                    const path = parts.slice(0, n).join('/');
                    const node = files.entries.get(path);
                    if (node && !node.directory) return ioError.notDirectory;
                }
                for (let n = 3; n <= parts.length; ++n) {
                    const path = parts.slice(0, n).join('/');
                    if (!files.entries.has(path)) changedFile(files, path, { directory: true });
                }
                return 0;
            }
            if (old && old.directory) return ioError.failed;
            const error = checkParent(found.path);
            if (!error) changedFile(files, found.path, { directory: false, bytes: new Uint8Array() });
            return error;
        },
        io_read_size(ptr, size) {
            const found = filePath(ptr);
            if (found.error) return found.error;
            const node = files.entries.get(found.path);
            if (!node) return ioError.notFound;
            if (node.directory) return ioError.failed;
            view().setUint32(size, node.bytes.length, true);
            return 0;
        },
        io_read(ptr, out, capacity) {
            const found = filePath(ptr);
            if (found.error) return found.error;
            const node = files.entries.get(found.path);
            if (!node) return ioError.notFound;
            if (node.directory || capacity < node.bytes.length) return ioError.failed;
            u8().set(node.bytes, out);
            return 0;
        },
        io_write(ptr, data, size, append) {
            const found = filePath(ptr);
            if (found.error) return found.error;
            const old = files.entries.get(found.path);
            if (old && old.directory) return ioError.failed;
            const error = checkParent(found.path);
            if (error) return error;
            const bytes = u8().slice(data, data + size);
            let content = bytes;
            if (append && old) {
                content = new Uint8Array(old.bytes.length + bytes.length);
                content.set(old.bytes); content.set(bytes, old.bytes.length);
            }
            changedFile(files, found.path, { directory: false, bytes: content });
            return 0;
        },
        io_copy(source, destination, overwrite) {
            const from = filePath(source), to = filePath(destination);
            if (from.error || to.error) return from.error || to.error;
            const node = files.entries.get(from.path), old = files.entries.get(to.path);
            if (!node) return ioError.notFound;
            if (node.directory || (old && old.directory)) return ioError.failed;
            if (from.path === to.path) return ioError.path;
            if (old && !overwrite) return ioError.exists;
            const error = checkParent(to.path);
            if (!error) changedFile(files, to.path, { directory: false, bytes: node.bytes.slice() });
            return error;
        },
        io_move(source, destination, overwrite, directory) {
            const from = filePath(source), to = filePath(destination);
            if (from.error || to.error) return from.error || to.error;
            const node = files.entries.get(from.path), old = files.entries.get(to.path);
            if (!node) return ioError.notFound;
            if (!!node.directory !== !!directory) return directory ? ioError.notDirectory : ioError.failed;
            if (from.path === files.persistent || from.path === files.temporary) return ioError.denied;
            if (from.path === to.path || to.path.startsWith(from.path + '/')) return ioError.path;
            if (old && (directory || !overwrite)) return ioError.exists;
            if (old && old.directory) return ioError.failed;
            const error = checkParent(to.path);
            if (error) return error;
            const moved = [...files.entries].filter(([path]) => path === from.path || path.startsWith(from.path + '/'));
            for (const [path, entry] of moved) {
                changedFile(files, to.path + path.slice(from.path.length), entry);
                changedFile(files, path, null);
            }
            return 0;
        },
        io_delete(ptr, directory, recursive) {
            const found = filePath(ptr);
            if (found.error) return found.error;
            const node = files.entries.get(found.path);
            if (!node) return directory ? ioError.notFound : 0;
            if (!!node.directory !== !!directory) return directory ? ioError.notDirectory : ioError.failed;
            if (found.path === files.persistent || found.path === files.temporary) return ioError.denied;
            const children = [...files.entries.keys()].filter(path => path.startsWith(found.path + '/'));
            if (children.length && !recursive) return ioError.notEmpty;
            for (const path of children) changedFile(files, path, null);
            changedFile(files, found.path, null);
            return 0;
        },
        io_list_size(ptr, directories, recursive, size) {
            const list = fileList(ptr, directories, recursive);
            if (!list.error) view().setUint32(size, list.bytes.length, true);
            return list.error;
        },
        io_list(ptr, directories, recursive, out, capacity) {
            const list = fileList(ptr, directories, recursive);
            if (list.error) return list.error;
            if (capacity < list.bytes.length) return ioError.failed;
            u8().set(list.bytes, out);
            return 0;
        },
        io_flush_begin() {
            do { nextFlush = (nextFlush + 1) >>> 0; } while (!nextFlush || flushTickets.has(nextFlush));
            const result = { done: false, error: 0 }, ticket = nextFlush;
            flushTickets.set(ticket, result);
            (files ? saveFiles(files) : Promise.resolve(ioError.unavailable)).then(error => {
                result.error = error; result.done = true;
            });
            return ticket;
        },
        io_flush_poll(ticket, error) {
            const result = flushTickets.get(ticket);
            if (!result) { view().setInt32(error, ioError.failed, true); return true; }
            if (!result.done) return false;
            flushTickets.delete(ticket);
            view().setInt32(error, result.error, true);
            return true;
        },
        io_flush_forget(ticket) { flushTickets.delete(ticket); },
        io_fetch_begin(ptr) { return startFetch(string(ptr), null, 0); },
        // Web.Request's Send: the same fetch, with a method, headers (a line each,
        // "Name: value\r\n") and a body, and an answer of any status is its
        // result, which io_request_status gives once it's done. `timeout` is
        // its time limit in seconds, 0 for none
        io_request_begin(method, url, headers, body, size, timeout) {
            const init = { method: string(method), headers: headerLines(headers) };
            if (size) init.body = u8().slice(body, body + size);
            return startFetch(string(url), init, timeout);
        },
        // Consensus rooms (platform/src/consensus.c): the program asks for its place and speaks to the relay itself
        socket_get(url, headers, timeout) {
            return startFetch(string(url), { headers: headerLines(headers), redirect: 'error', credentials: 'omit',
                cache: 'no-store', referrerPolicy: 'no-referrer' }, timeout);
        },
        socket_open(url) {
            try { return addSocket(new WebSocket(string(url))); } catch { return 0; }
        },
        socket_direct(offer) {
            try { return addSocket(relayChannel(string(offer))); } catch { return 0; }
        },
        socket_state(number) {
            const s = sockets.get(number);
            return !s || s.ws.readyState > 1 ? 2 : s.ws.readyState;
        },
        socket_send(number, data, size) {
            const s = sockets.get(number);
            if (s && s.ws.readyState === 1) s.ws.send(u8().slice(data, data + size));
        },
        socket_loose(number) { return Boolean(sockets.get(number)?.ws.sendDatagram); },
        socket_send_loose(number, data, size) {
            const s = sockets.get(number);
            if (!s?.ws.sendDatagram || s.ws.readyState !== 1) return false;
            s.ws.sendDatagram(u8().slice(data, data + size));
            return true;
        },
        socket_waiting(number) { return sockets.get(number)?.ws.waiting ?? 0; },
        socket_receive(number, out, capacity) {
            const s = sockets.get(number);
            while (s && s.at < s.inbox.length) {
                const bytes = s.inbox[s.at++];
                if (s.at === s.inbox.length) { s.inbox = []; s.at = 0; }
                if (!bytes.length || bytes.length > capacity) continue;
                u8().set(bytes, out);
                return bytes.length;
            }
            return 0;
        },
        socket_finish(number, now) {
            const s = sockets.get(number);
            if (!s) return true;
            if (s.ws.readyState < 2) s.ws.close(1000);
            s.inbox = [];
            s.at = 0;
            if (s.ws.readyState !== 3 && !now) return false;
            sockets.delete(number);
            return true;
        },
        socket_relay(out, size) { textInto(relayUrl, out, size); },
        socket_project(out, size) { textInto(projectKey, out, size); },
        // A game published to a link on purrgames.dev has test rooms with no project while the game is temporary: the
        // balancer knows which are, by the page's origin. `Purr.unlinked` is a test's
        socket_unlinked() { return Boolean(config.unlinked) || /\.purrgames\.dev$/i.test(location.hostname); },
        io_request_status(ticket) {
            const entry = fetchTickets.get(ticket);
            return entry && entry.done ? entry.status : 0;
        },
        // The browser's own record, which a page too busy to hear the answer doesn't lengthen; it keeps the first 250 of a page
        io_request_took(ticket) {
            const entry = fetchTickets.get(ticket);
            if (!entry) return 0;
            const record = performance.getEntriesByName(new URL(entry.url, document.baseURI).href, 'resource')
                .find(r => r.startTime >= entry.began - 1);
            return (record && record.duration > 0 ? Math.min(record.duration, entry.took) : entry.took) / 1000;
        },
        io_fetch_poll(ticket, size) {
            const entry = fetchTickets.get(ticket);
            if (!entry) return ioError.failed;
            if (!entry.done) return -1;
            view().setUint32(size, entry.bytes ? entry.bytes.length : 0, true);
            return entry.error;
        },
        io_fetch_read(ticket, out, capacity) {
            const entry = fetchTickets.get(ticket);
            if (!entry || !entry.done || !entry.bytes || capacity < entry.bytes.length) return ioError.failed;
            u8().set(entry.bytes, out);
            return 0;
        },
        io_fetch_forget(ticket) {
            const entry = fetchTickets.get(ticket);
            if (entry && !entry.done) entry.control.abort();
            if (entry && entry.timer) clearTimeout(entry.timer);
            if (entry) entry.timer = 0;
            fetchTickets.delete(ticket);
        },
    });

    // A host can replace its program without navigating away. Detach every
    // browser root before dropping the instance, even during startup.
    if (pageFrames) config.dispose = () => {
        if (disposed) return;
        disposed = stopped = true;
        looping = false;
        document.removeEventListener('visibilitychange', followVisibility);
        globalThis.removeEventListener?.('pagehide', leavePage);
        stopHeartbeat();
        endThreads();
        if (threadURL) URL.revokeObjectURL(threadURL);
        if (!gaveRoom) rooms.close();
        leaveRooms();
        sockets.clear();
        for (const entry of fetchTickets.values()) {
            if (entry.timer) clearTimeout(entry.timer);
            if (!entry.done) entry.control.abort();
        }
        fetchTickets.clear();
        // A write on the last frame may still be waiting for its microtask.
        if (filesDB) Promise.all([...fileTrees.values()].map(saveFiles)).finally(() => {
            if (filesDB) filesDB.close();
            filesDB = null;
        });
        fileTrees.clear();
        files = packBytes = exports = module = ahead = null;
        kept.clear();
        if (!gaveRoom) memory = null; // Or the next program's, whose room calls come here
        broken(new Error('the page closed the simulation before its first frame'));
        // A bundled host can open the same script again with new arguments.
        if (typeof PURR_PROGRAM === 'string') config.reopen = pageRuntime;
    };

    const imports = {
        wasi_snapshot_preview1: lenient('WASI', wasi, () => ENOSYS),
        wasi: { 'thread-spawn': spawnThread },
        purr: platform,
        env: lenient('env', {}, (module, name) => { throw new Error(`purr.js has no ${name}`); }),
    };

    // A program and its memory: shared where the page can share it, or else its own, with the
    // program's import of it changed to match. Compiles on the spot where the browser allows it
    // (Chrome: up to 8 MB on the main thread): headless tests run on virtual time, which keeps
    // running during a background compile, so it could run out before main.
    async function instantiate(bytes) {
        const { memory: wanted, code } = programSections(bytes);
        let made = null, isShared = false;
        if (wanted) {
            const limits = { initial: wanted.initial, maximum: wanted.maximum };
            if (wanted.shared && canShare) {
                try {
                    made = new WebAssembly.Memory({ ...limits, shared: true });
                    isShared = true;
                } catch (error) { // No room for it, as on some phones: one thread
                    printErr('purr: running on one thread: ' + error);
                }
            } else if (wanted.shared) sayOneThread();
            if (!isShared && wanted.shared) {
                bytes = bytes.slice();
                bytes[wanted.flagsAt] &= ~2;
            }
            made = made || new WebAssembly.Memory(limits);
        }
        const env = lenient('env', { memory: made }, (from, name) => { throw new Error(`purr.js has no ${name}`); });
        const all = { ...imports, env };
        let compiled;
        try {
            compiled = new WebAssembly.Module(bytes);
        } catch (error) {
            if (!(error instanceof RangeError)) throw error;
            compiled = await WebAssembly.compile(bytes);
        }
        let instance;
        try {
            instance = new WebAssembly.Instance(compiled, all);
        } catch (error) {
            if (!(error instanceof RangeError)) throw error;
            instance = await WebAssembly.instantiate(compiled, all);
        }
        // Games without file access start without opening browser storage.
        // Standalone C hosts have no generated predicate: their imports say
        // whether they use the filesystem provider.
        const needsFiles = instance.exports.purr_uses_io ? instance.exports.purr_uses_io()
            : WebAssembly.Module.imports(compiled).some(i => i.module === 'purr' && i.name === 'io_init');
        if (needsFiles && !config.nativeOnly) {
            filesReady = filesReady || loadFiles();
            await filesReady;
        }
        return { instance, module: compiled, code, shared: isShared };
    }

    // Runs a program's main, which returns only through exit(), or by starting
    // the frame loop. The page's arguments and relay are settled by then: a page that reloads
    // (below) runs each build as it comes, without waiting for `Purr.start()`.
    // Unity and Godot can use the very same module before they release main. Its
    // worker threads and the private queue must survive that transition.
    function prepare(program) {
        if (module === program.module) return;
        endThreads();
        module = program.module;
        codeAt = program.code;
        shared = program.shared;
        ahead = exports = program.instance.exports;
        memory = exports.memory;
    }

    function begin(program) {
        settle();
        prepare(program);
        try {
            exports._start();
        } catch (error) {
            if (error !== unwind && !(error instanceof Exit)) fail(error);
        }
    }

    // The program's bytes, from the base64 the page holds them as.
    function programBytes(text) {
        let bytes;
        if (Uint8Array.fromBase64) bytes = Uint8Array.fromBase64(text);
        else {
            const binary = atob(text);
            bytes = new Uint8Array(binary.length);
            for (let i = 0; i < binary.length; i++) bytes[i] = binary.charCodeAt(i);
        }
        // Only the generated release runtime includes this synchronous
        // decoder. Debug and hot-reload pages keep their original raw bytes.
        if (bytes[0] === 31 && bytes[1] === 139) {
            if (typeof PurrInflate === 'undefined') throw new Error('purr: gzip decoder is missing');
            return PurrInflate.gunzip(bytes);
        }
        return bytes;
    }

    // The game's pack of assets (purr/pack.h): the page's own, which a page
    // that ships holds as base64 beside the program or downloads beside it, or
    // under purr run the one purr serves, which the program asks for as it
    // starts and when it changes.
    let packBytes = null;
    platform.pack_size = () => packBytes ? packBytes.length : 0;
    platform.pack_copy = ptr => { if (packBytes) u8().set(packBytes, ptr); };

    // A dev build's tweaks (purr/tweaks.h) as purr run works them out from the game's .tweaks files, which it
    // serves, and a value the dev menu changed, which purr writes into its file. A page without purr has neither.
    let tweakBytes = null;
    platform.tweaks_copy = (ptr, capacity) => {
        if (!tweakBytes) return 0;
        if (tweakBytes.length <= capacity) u8().set(tweakBytes, ptr);
        return tweakBytes.length;
    };
    platform.tweak_write = () => {};

    // A dev build's checkpoints and recordings (purr/checkpoint.h, `kind` 0 and 1), which purr run --web keeps in the
    // game's folder: one the program saved, on its way there (`saved`: 0 not yet, 1 kept, 2 not), one it asked for,
    // once it's come (null while it hasn't, or `false` for one that isn't there), and each kind's names, newest first,
    // a line each. A page without purr keeps none.
    const checkpoints = { saved: 0, asked: '', bytes: null, names: [new Uint8Array(0), new Uint8Array(0)],
                          listing: [false, false], listedAt: [-Infinity, -Infinity] };
    const checkpointKinds = ['checkpoint', 'recording'];
    platform.checkpoint_save = () => { checkpoints.saved = 2; };
    platform.checkpoint_saved = () => { const saved = checkpoints.saved; if (saved !== 0) checkpoints.saved = 0; return saved; };
    platform.checkpoint_fetch = (kind, name) => { checkpoints.asked = `${kind}:${string(name)}`; checkpoints.bytes = false; };
    platform.checkpoint_copy = (kind, name, ptr, capacity) => {
        if (`${kind}:${string(name)}` !== checkpoints.asked || checkpoints.bytes === null) return 0;
        if (checkpoints.bytes === false) {
            if (ptr) checkpoints.asked = '';
            return 0xFFFFFFFF;
        }
        const size = checkpoints.bytes.length;
        if (ptr && size <= capacity) {
            u8().set(checkpoints.bytes, ptr);
            checkpoints.bytes = null;
            checkpoints.asked = '';
        }
        return size;
    };
    platform.checkpoint_list = (kind, ptr, capacity) => {
        const names = checkpoints.names[kind ? 1 : 0];
        if (names.length <= capacity) u8().set(names, ptr);
        return names.length;
    };

    // The files PURR_FILES names ({ url, size } each, the url with the file's hash in its query, so a
    // browser's cache keeps a build's files until another build's page names others), all at once, counting
    // what's come of them all together.
    async function download(files) {
        const total = files.reduce((n, file) => n + file.size, 0);
        let loaded = 0;
        progress('download', 0, total);
        return Promise.all(files.map(async file => {
            let response;
            try {
                response = await fetch(file.url);
            } catch (error) {
                throw new Error(location.protocol === 'file:'
                    ? `a page opened from disk can't download ${file.url}. Serve its folder (npx serve or `
                      + 'python -m http.server), or build one page with purr build --web --single-file'
                    : `couldn't download ${file.url}: ${error && error.message || error}`, { cause: error });
            }
            if (!response.ok) throw new Error(`couldn't download ${file.url}: ${response.status} ${response.statusText}`);
            const parts = [];
            let size = 0;
            for (const reader = response.body.getReader(); ;) {
                const { done, value } = await reader.read();
                if (done) break;
                parts.push(value);
                size += value.length;
                loaded += value.length;
                progress('download', Math.min(loaded, total), total);
            }
            const bytes = new Uint8Array(size);
            for (let at = 0, i = 0; i < parts.length; at += parts[i].length, i++) bytes.set(parts[i], at);
            return bytes;
        }));
    }

    // The program loads; instantiate loads its saved files too when the program
    // uses them.
    const load = async () => {
        // Decode and download errors use the same fail/onAbort path as invalid WASM.
        let program;
        if (typeof PURR_FILES === 'object') {
            const [wasm, pack] = await download([PURR_FILES.program, ...(PURR_FILES.pack ? [PURR_FILES.pack] : [])]);
            program = wasm;
            packBytes = pack || null;
            progress('compile');
        } else {
            progress('compile');
            packBytes = typeof PURR_PACK === 'string' ? programBytes(PURR_PACK) : null;
            program = programBytes(PURR_PROGRAM);
        }
        return instantiate(program);
    };
    const loaded = (typeof PURR_PROGRAM === 'string' || typeof PURR_FILES === 'object') && !config.reload
        ? load().then(program => ({ program }), error => ({ error })) : null;
    // A separate instance for synchronous page functions. No main, files, frames or match.
    if (config.nativeOnly) {
        config.nativeReady = loaded.then(({ program, error }) => {
            if (error) throw error;
            prepare(program);
            return config.host;
        });
        return;
    }
    if (!loaded) progress('start');

    // <purr run>
    // Hot reloading: purr run --web serves the page, and says which build is
    // the newest. Each new one starts in the running one's place, carrying
    // over what the running one leaves it (platform/src/reload.c).
    let resumeWith = null;
    platform.resume_size = () => resumeWith ? resumeWith.length : 0;
    platform.resume_copy = ptr => u8().set(resumeWith, ptr);

    // Starts `bytes` in the running program's place: fresh, or going on from
    // where it is.
    async function replace(bytes, fresh, nextPack) {
        const program = await instantiate(bytes);
        resumeWith = null;
        // A sharded match changes build at a moment nothing the old build wrote
        // is on its way between its shards: the running one goes on until one
        // comes, three seconds at most
        if (!fresh && exports && exports.purr_reload_ready && !stopped) {
            const until = performance.now() + 3000;
            while (!stopped && !exports.purr_reload_ready() && performance.now() < until)
                await new Promise(resolve => setTimeout(resolve, 4));
        }
        if (!fresh && exports && exports.purr_reload_save && !stopped) {
            try {
                const at = exports.purr_reload_save();
                if (at) resumeWith = u8().slice(at, at + view().getUint32(at, true));
            } catch (error) {
                printErr('purr: can\'t keep the running build\'s state: ' + error);
            }
        }
        rooms.close(); // The new build plays on alone, like any web game for now
        if (nextPack !== undefined) packBytes = nextPack;
        stopped = failed = false;
        failure = null;
        printed.length = 0;
        begin(program);
        resumeWith = null;
    }

    // The docs playground supplies locally compiled builds rather than a
    // watching server. The same replacement/state migration runs here. Each
    // call owns its bytes, and failed instantiation leaves the current build.
    if (config.reload === 'manual') {
        let queue = Promise.resolve(), latest = null, latestPack = null;
        const enqueue = action => {
            const result = queue.then(action);
            queue = result.catch(() => {});
            return result;
        };
        config.replace = (bytes, pack = new Uint8Array(), fresh = false) => {
            const next = new Uint8Array(bytes).slice();
            const assets = new Uint8Array(pack).slice();
            return enqueue(async () => {
                await replace(next, fresh || !latest, assets);
                latest = next;
                latestPack = assets;
            });
        };
        config.restart = () => enqueue(async () => {
            if (latest) await replace(latest, true, latestPack);
        });
        config.ready?.();
        return;
    }

    // Asks purr for the newest build, and whether to start over, 4 times a
    // second. When purr has stopped, the page stays as it is.
    if (config.reload) {
        let build = 0, restarts = 0, bytes = null, pack = 0, tweaks = 0;
        let busy = false, freshRequested = false;
        // The menu's changes, one after another so the file ends with the last
        let writes = Promise.resolve();
        platform.tweak_write = (file, name, value) => {
            const tweak = string(name); // Read now: the program's strings are gone by the time the fetch goes
            const query = new URLSearchParams({ file: string(file), name: tweak, value: string(value) });
            writes = writes.then(() => fetch(`tweak?${query}`, { cache: 'no-store', headers: { 'X-Purr': '1' } }))
                .then(response => { if (!response.ok) printErr(`purr: couldn't write ${tweak} to its file`); },
                      () => {});
        };
        // Checkpoints and recordings, in the game's folder: saved and read through purr, each kind listed a second at
        // the most apart
        const checkpointQuery = (kind, name) => new URLSearchParams({ name, kind: checkpointKinds[kind ? 1 : 0] });
        platform.checkpoint_save = (kind, name, ptr, size) => {
            const query = checkpointQuery(kind, string(name));
            const body = u8().slice(ptr, ptr + size); // Copied now: the program frees them
            checkpoints.saved = 0;
            fetch(`checkpoint?${query}`, { method: 'POST', body, cache: 'no-store', headers: { 'X-Purr': '1' } })
                .then(response => { checkpoints.saved = response.ok ? 1 : 2; checkpoints.listedAt[kind ? 1 : 0] = -Infinity; },
                      () => { checkpoints.saved = 2; });
        };
        const fetchCheckpoint = async (kind, which) => {
            const asked = `${kind}:${which}`;
            checkpoints.asked = asked;
            checkpoints.bytes = null;
            try {
                const response = await fetch(`checkpoint?${checkpointQuery(kind, which)}`,
                                             { cache: 'no-store', headers: { 'X-Purr': '1' } });
                if (checkpoints.asked === asked) checkpoints.bytes = response.ok ? new Uint8Array(await response.arrayBuffer()) : false;
            } catch {
                if (checkpoints.asked === asked) checkpoints.bytes = false;
            }
        };
        platform.checkpoint_fetch = (kind, name) => { fetchCheckpoint(kind ? 1 : 0, string(name)); };
        const listed = platform.checkpoint_list;
        platform.checkpoint_list = (kind, ptr, capacity) => {
            const k = kind ? 1 : 0;
            if (!checkpoints.listing[k] && performance.now() - checkpoints.listedAt[k] > 1000) {
                checkpoints.listing[k] = true;
                fetch(`checkpoints?kind=${checkpointKinds[k]}`, { cache: 'no-store', headers: { 'X-Purr': '1' } })
                    .then(response => response.ok ? response.arrayBuffer() : null)
                    .then(names => { if (names) checkpoints.names[k] = new Uint8Array(names); }, () => {})
                    .finally(() => { checkpoints.listing[k] = false; checkpoints.listedAt[k] = performance.now(); });
            }
            return listed(k, ptr, capacity);
        };
        settle();
        // --from: the checkpoint is here before the first build starts, which goes on from it
        const from = words.indexOf('--from');
        let fromFetched = from < 0 || from + 1 >= words.length;
        const startFresh = async () => {
            freshRequested = false;
            await replace(bytes, true);
            print('purr: started over');
        };
        const poll = async () => {
            if (busy) return;
            busy = true;
            try {
                const [newest, restart, packs, tweaked] = (await (await fetch('build', { cache: 'no-store' })).text())
                    .trim().split(' ').map(Number);
                // The tweaks' new values, which the running program takes when it next looks (purr/host.h)
                if (tweaked && tweaked !== tweaks) {
                    const response = await fetch('tweaks', { cache: 'no-store' });
                    if (response.ok) {
                        tweakBytes = new Uint8Array(await response.arrayBuffer());
                        tweaks = tweaked;
                    }
                }
                // A new pack first (a named file changed, or a build has one), so a new build starts with it
                if (packs && packs !== pack) {
                    const response = await fetch(`pack-${packs}`, { cache: 'no-store' });
                    if (response.ok) {
                        packBytes = new Uint8Array(await response.arrayBuffer());
                        pack = packs;
                        if (bytes && exports && exports.purr_pack_changed && !stopped) exports.purr_pack_changed();
                    }
                }
                if (!fromFetched) {
                    fromFetched = true;
                    await fetchCheckpoint(0, words[from + 1]);
                }
                if (newest && newest !== build) {
                    const response = await fetch(`game-${newest}.wasm`, { cache: 'no-store' });
                    if (response.ok) {
                        const next = new Uint8Array(await response.arrayBuffer());
                        const fresh = !bytes || freshRequested || restart !== restarts;
                        freshRequested = false;
                        build = newest;
                        restarts = restart;
                        bytes = next;
                        await replace(bytes, fresh);
                    }
                } else if (bytes && (freshRequested || restart !== restarts)) {
                    restarts = restart;
                    await startFresh();
                }
            } catch (error) {
                if (!(error instanceof TypeError)) printErr('purr: ' + (error && error.stack || error)); // TypeError: purr isn't there
                // The last good program can still start fresh after purr
                // stops serving. Ctrl+R keeps working with its cached bytes.
                if (bytes && freshRequested) {
                    try { await startFresh(); }
                    catch (error) { printErr('purr: ' + (error && error.stack || error)); }
                }
            } finally {
                busy = false;
            }
        };
        addEventListener('keydown', event => {
            if (event.code !== 'KeyR' || !(event.ctrlKey || event.metaKey) || event.altKey || event.shiftKey) return;
            event.preventDefault();
            if (event.repeat) return;
            freshRequested = true;
            poll();
        });
        const tick = async () => {
            await poll();
            setTimeout(tick, 250);
        };
        tick();
        return;
    }
    // </purr run>

    // A page that's loaded again or left stops what it still downloads, which is no failure of the game's. It's said a
    // moment later: by then the page is gone, unless it stayed after all. A page may have been told it goes before its game
    // began to load, and a browser may stop the download before it says `pagehide`: any that broke off waits for that
    let leaving = false;
    const leaves = () => { leaving = true; };
    for (const left of ['beforeunload', 'pagehide']) globalThis.addEventListener?.(left, leaves);
    const { program, error } = await loaded || { error: new Error('the page has no program (PURR_PROGRAM or PURR_FILES)') };
    if (error instanceof TypeError || error?.cause instanceof TypeError) await new Promise(next => setTimeout(next, 500));
    for (const left of ['beforeunload', 'pagehide']) globalThis.removeEventListener?.(left, leaves);
    if (error && leaving) await new Promise(next => setTimeout(next, 2000));
    if (disposed) return;
    if (error) {
        fail(error);
        return;
    }
    // Bundled players can call native functions as soon as the module is loaded.
    // Keep exports() and page_ready reserved for the running program.
    if (program.instance.exports.purr_page_workers_create) prepare(program);
    ahead = program.instance.exports;
    progress('waiting');
    await released; // At once, unless the page said to wait for it
    if (disposed) return;
    progress('start');
    begin(program);
})();
