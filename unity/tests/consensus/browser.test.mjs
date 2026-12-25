import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";
import vm from "node:vm";
import { pageHost, pageProgram, unityPage } from "../../../cmake/page_host.mjs";

test("page startup waits for WASM, then explicitly reuses the loaded embed for StartClient", () => {
    const argv = ["game", "--network", "1200", "--consensus", "--opens", "--join", "private-room"];
    let loaded = false, starts = 0;
    const requests = [];
    const program = pageProgram({
        purr_page_ready: () => loaded,
        purr_page_request(kind, at, port) {
            const page = Buffer.from(program.memory.buffer);
            requests.push([kind, page.toString("utf8", at, page.indexOf(0, at)), port]);
            return 1;
        },
    });
    const Purr = { start() { starts++; }, host: pageHost(program) };
    const { library: api, HEAP32, write } = unityPage({ Purr });
    HEAP32[4] = argv.length;
    HEAP32[5] = 64;
    argv.forEach((word, i) => { HEAP32[16 + i] = write(128 + i * 32, word); });
    assert.equal(api.PurrWebCreate(0), 1);
    assert.deepEqual([...Purr.arguments], argv.slice(1));
    assert.equal(api.PurrWebLoaded(), 0);
    loaded = true;
    assert.equal(api.PurrWebLoaded(), 1);
    assert.deepEqual(requests, []);
    api.PurrWebDestroy();
    assert.equal(api.PurrWebCreate(0), 1);
    assert.equal(starts, 1);
    assert.deepEqual(requests, [[2, "private-room", 1]]); // A room this player opens, with its scenes
    write(HEAP32[16 + argv.indexOf("--opens")], "--other");
    api.PurrWebDestroy();
    assert.equal(api.PurrWebCreate(0), 1);
    assert.deepEqual(requests[1], [2, "private-room", 0]);
});

test("native buffers before starting the WebGL player share overlapping storage", () => {
    let natives = null; // The game's compiled methods, before its program runs
    const { library: api, HEAP32 } = unityPage({ Purr: { host: pageHost(null, { natives: () => natives }) } });
    HEAP32.set([128, 0, -1, 4, 3, 0, 132, 0, 2, 4, 3, 0, 136, 0, 1, 4, 3, 0], 2);
    HEAP32[34] = 4;
    assert.equal(api.PurrWebNative(123, 8, 3), 0);
    natives = pageProgram({
        purr_native_call(id, at, n) {
            assert.deepEqual([id, n], [123, 3]);
            const slots = new Int32Array(natives.memory.buffer), first = at >> 2;
            assert.equal(slots[first + 6] + 4, slots[first + 12]);
            slots[(slots[first + 6] >> 2) + 1] += 5;
            slots[slots[first] >> 2] = slots[slots[first + 12] >> 2];
            return 1;
        },
    });
    assert.equal(api.PurrWebNative(123, 8, 3), 1);
    assert.deepEqual([HEAP32[32], HEAP32[34]], [9, 9]);
});

test("a NetworkManager's Consensus room and who is in it pass between the player and the page", () => {
    const heap = new ArrayBuffer(512), HEAPU8 = new Uint8Array(heap), page = new Uint8Array(256);
    const lines = "friday\nhttps://balancer.test\npk_pub_\nfrance", asked = [];
    const program = {
        purr_page_ready: () => 1, purr_page_buffer: size => size < 100 ? 16 : 0,
        purr_page_consensus_room(serial, at, port, create) {
            asked.push([serial, Buffer.from(page.slice(at, page.indexOf(0, at))).toString(), port, create]);
            return 1;
        },
        purr_page_consensus_roster: () => 128,
    };
    const env = { LibraryManager: { library: {} }, autoAddDeps() {}, mergeInto: Object.assign, HEAPU8,
        window: { Purr: { exports: () => program, memory: () => page } } };
    vm.runInNewContext(readFileSync(new URL("../../dev.purrnet.cheetah/Runtime/Plugins/WebGL/Purr.jslib", import.meta.url), "utf8"), env);
    const api = env.LibraryManager.library;
    env.PurrWeb = api.$PurrWeb;
    HEAPU8.set(Buffer.from(lines + "\0"), 32);
    page.fill(0xff, 16, 100);
    assert.equal(api.PurrWebConsensusRoom(7, 32, 5000, 1), 1);
    assert.deepEqual(asked, [[7, lines, 5000, 1]]);
    page.set([3, 0, 0, 0, 0, 0, 0, 128, 4, 0, 0, 0, 0, 0, 0, 0, 3], 128); // Of players 1, 2 and 64, and 3 may come back, over WebRTC
    assert.equal(api.PurrWebConsensusRoster(256), 3);
    assert.deepEqual([...HEAPU8.subarray(256, 273)], [3, 0, 0, 0, 0, 0, 0, 128, 4, 0, 0, 0, 0, 0, 0, 0, 0]);
});
