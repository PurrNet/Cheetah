// For tests: `Purr.host` (platform/web/purr.js) over a program that is JavaScript's own, and what Unity's and Godot's
// glue make of it. A program is what one of purr's exports: `memory`, a WebAssembly.Memory, and purr_page_* functions.
// A test's page takes `pageHost` too (web/tests/instances_draw.html), from web/tests/routes.mjs, which has the files read here.
const files = typeof process === 'undefined' ? null : await import('node:fs');
const fetched = url => {
    const asked = new XMLHttpRequest();
    asked.open('GET', url, false);
    asked.send();
    if (asked.status !== 200) throw Error(`${url} isn't served (${asked.status}): web/tests/routes.mjs says what is`);
    return asked.responseText;
};
const read = path => {
    const url = new URL(`../${path}`, import.meta.url);
    return (files ? files.readFileSync(url, 'utf8') : fetched(url)).replaceAll('\r\n', '\n');
};

// What every page's program has: a buffer for the call that comes next, which grows, a frame's input, and its status
export function pageProgram(more = {}) {
    const memory = new WebAssembly.Memory({ initial: 2, maximum: 2048 });
    let at = 65536;
    return {
        memory, purr_web_frame: () => 0.01,
        purr_page_ready: () => 1, purr_page_input: () => 1024, purr_page_status: () => 2048, purr_page_frame_info() {},
        purr_page_buffer(size) {
            const short = at + size - memory.buffer.byteLength;
            if (short > 0) memory.grow(Math.ceil(short / 65536));
            return at;
        },
        ...more,
    };
}

let made = null; // What purr.js makes one with

// `Purr.host` alone, over `program`: an object, or a function that gives one, or null where none is there
export function pageHost(program, more = {}) {
    made ??= new Function('encoder', `${/\/\/ <purr host>\n([^]*?)\/\/ <\/purr host>/.exec(read('platform/web/purr.js'))[1]}
        return programHost;`)(new TextEncoder());
    const exports = typeof program === 'function' ? program : () => program;
    return made({
        exports, natives: exports, frame() { exports().purr_web_frame(); }, failure: () => null, stop(error) { throw error; }, ...more,
    });
}

// The whole page: purr.js with `program` for the one it compiles. `start` runs its main
export async function page(program, config = {}) {
    const document = { hidden: false, getElementById: () => null, addEventListener() {}, removeEventListener() {} };
    const window = { document, addEventListener() {}, removeEventListener() {} };
    const Purr = window.Purr = { pageFrames: true, wait: true, print() {}, printErr() {}, ...config };
    const wasm = {
        RuntimeError: WebAssembly.RuntimeError, Memory: WebAssembly.Memory,
        Module: class { static customSections() { return []; } static imports() { return []; } },
        // Its main asks for frames, which leaves it (platform.run)
        Instance: class {
            constructor(_, { purr, wasi_snapshot_preview1: wasi }) {
                this.exports = { _start: () => purr.run(0), ...program };
                program.print = text => { // As its C prints to stderr
                    const bytes = Buffer.from(text), at = program.purr_page_buffer(bytes.length + 12), view = new DataView(program.memory.buffer);
                    new Uint8Array(program.memory.buffer).set(bytes, at + 12);
                    view.setUint32(at, at + 12, true);
                    view.setUint32(at + 4, bytes.length, true);
                    wasi.fd_write(2, at, 1, at + 8);
                };
            }
        },
    };
    new Function('window', 'document', 'location', 'Purr', 'PURR_PROGRAM', 'WebAssembly', 'addEventListener', read('platform/web/purr.js'))(
        window, document, { hash: '', search: '' }, Purr, Buffer.from('\0asm\x01\0\0\0', 'latin1').toString('base64'), wasm, () => {});
    await new Promise(setImmediate);
    return { window, Purr };
}

// Unity's side of it, over a heap of its own: `library`'s functions as a player's C# calls them
export function unityPage(window, heapBytes = 1 << 20) {
    const heap = new ArrayBuffer(heapBytes), names = {
        HEAPU8: new Uint8Array(heap), HEAP32: new Int32Array(heap), HEAPU32: new Uint32Array(heap),
    };
    let next = 65536;
    names._malloc = size => { const at = next; next += (size + 15) & ~15; return at; };
    names._free = () => {};
    names.UTF8ToString = at => new TextDecoder().decode(names.HEAPU8.slice(at, names.HEAPU8.indexOf(0, at)));
    const library = {}, args = { window, autoAddDeps() {}, mergeInto: Object.assign, LibraryManager: { library }, ...names };
    new Function(...Object.keys(args), `var PurrWeb; ${read('unity/dev.purrnet.cheetah/Runtime/Plugins/WebGL/Purr.jslib')}
        PurrWeb = LibraryManager.library.$PurrWeb;`)(...Object.values(args));
    const write = (at, text) => { const bytes = new TextEncoder().encode(text + '\0'); names.HEAPU8.set(bytes, at); return at; };
    return { library, ...names, write };
}

// ...and Godot's: what JavaScriptBridge.eval gives for a line of purr_web_simulation.gd's
export function godotPage(window) {
    const script = /const _JS_BRIDGE := """([^]*?)"""/.exec(read('godot/addons/purr/runtime/purr_web_simulation.gd'))[1];
    const run = code => new Function('window', code)(window);
    run(script.replaceAll('\\\\', '\\'));
    return code => run(`return ${code}`);
}
