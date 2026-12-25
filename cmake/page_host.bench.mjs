// What a frame costs in Unity's and Godot's glue over the game's program (platform/web/purr.js, `Purr.host`): the program
// is JavaScript that does nothing, so this is the glue alone. Microseconds, the median of runs.
//   node cmake/page_host.bench.mjs
import { fileURLToPath } from 'node:url';
import { godotPage, pageHost, pageProgram, unityPage } from './page_host.mjs';

export const PACKET = 200_000; // Bytes: about 2,000 entities with a Transform
const at = { view: 262144, status: 2048 };

// A program with a view packet, that takes commands, and has a method of three values
export function program() {
    const made = pageProgram({
        purr_page_view: () => at.view, purr_page_view_size: () => PACKET, purr_page_schema: () => 0, purr_page_command: () => 1,
        purr_native_call: () => 1,
    });
    made.memory.grow(8); // The packet's
    return made;
}

export function median(run, count = 400, rounds = 25) {
    const took = [];
    for (let i = 0; i < rounds + 5; i++) {
        const from = performance.now();
        for (let n = 0; n < count; n++) run();
        if (i >= 5) took.push((performance.now() - from) * 1000 / count);
    }
    return took.sort((a, b) => a - b)[rounds >> 1];
}

// Unity's frame: the input in, the status and the packet out, and a command
export function unityFrame({ library, HEAP32, HEAPU32 }) {
    HEAP32.set([1024, 0, -1, 4, 3, 0, 1040, 0, 256, 4, 5, 0, 1040, 0, 256, 4, 5, 0], 200); // A result, and one array twice
    return {
        frame() { library.PurrWebFrame(0.016, 4096, 724, 1920, 1080); },
        status() { library.PurrWebStatus(8192, 392); },
        view() { if (!library.PurrWebView(12288) || HEAPU32[12288 >> 2] !== PACKET) throw new Error('no packet'); },
        command() { library.PurrWebCommand(7, 1, 0, 2, 0, 4096, 32); },
        'native call': () => { if (library.PurrWebNative(1, 800, 3) !== 1) throw new Error('no call'); },
    };
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
    const window = { Purr: { start() {}, host: pageHost(program()) } };
    const input = Buffer.alloc(724).toString('base64'), value = Buffer.alloc(32).toString('base64'), gdscript = godotPage(window);
    // As purr_web_simulation.gd writes them
    const godot = {
        frame() { gdscript(`window.Purr.host.frame(0.016, 1920.0, 1080.0, window.__purrGodot.bytes('${input}'))`); },
        status() { gdscript('window.Purr.host.status()'); },
        view() { if (gdscript('window.Purr.host.view()').length !== PACKET) throw new Error('no packet'); },
        command() { gdscript(`window.Purr.host.command(7, 1, 0, 2, 0, window.__purrGodot.bytes('${value}'))`); },
    };
    for (const [name, calls] of [['Unity', unityFrame(unityPage(window, 1 << 21))], ['Godot', godot]]) {
        for (const [call, run] of Object.entries(calls)) console.log(`${name.padEnd(6)}${call.padEnd(12)}${median(run).toFixed(2).padStart(9)} us`);
    }
}
