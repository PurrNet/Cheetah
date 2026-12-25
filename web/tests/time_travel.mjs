// Unit tests for time travel and inspect (`sim.setTimeTravel`, `pause`, `resume`, `step`, `showTick`,
// `continueFromHere`, `recording`, `replay`, `endReplay`, `travel`, `inspect`) in `@purrnet/cheetah`.
//
//   node web/tests/time_travel.mjs   (after `npm run build` in web/)
import assert from 'node:assert/strict';
import { ensureMockWindow, MockEmbed, pageOver, TRANSFORM_TYPE } from './mock_embed.mjs';

const restoreWindow = ensureMockWindow();

const { Simulation } = await import(
    new URL('../packages/cheetah/dist/index.js', import.meta.url).href
);

const TRAVEL_OFFSET = 2048; // 336 bytes inside MockEmbed's unused low memory (between STATUS 1024..1408 and SCHEMA 4096)
const REC_OFFSET = 2600;
const INSPECT_OFFSET = 2800;
const encoder = new TextEncoder();

function writeCString(mem, offset, maxLen, text) {
    const view = new Uint8Array(mem.buffer, offset, maxLen);
    view.fill(0);
    const bytes = encoder.encode(text);
    view.set(bytes.subarray(0, maxLen - 1));
}

function makeTravelMock() {
    const game = { name: 'travel-test', typesHash: 'hash-travel', runtime: 'purr.js', program: { url: 'game.wasm', sha256: '00' } };
    const schema = { typesHash: game.typesHash, types: [TRANSFORM_TYPE], enums: [] };
    const embed = new MockEmbed({
        schema,
        writeScene: (w) => {
            w.writeEntities(1);
            w.writeComponent(0, 40, [0], (v, at) => { v.setFloat32(at, 1, true); });
        },
    });
    const st = {
        state: 0, // OFF
        keepSeconds: 0,
        first: 1,
        kept: 1,
        last: 10,
        shown: 10,
        tickRate: 60,
        checked: 0,
        differs: 0,
        unreadable: 0,
        playing: 0,
        otherBuild: 0,
        background: 0,
        followed: 0,
        hash: 0x0123456789abcdefn,
        expected: 0x0123456789abcdefn,
        got: 0x0123456789abcdefn,
        why: '',
        refused: '',
        fieldsReset: 0,
        entitiesDropped: 0,
        tasksDropped: 0,
        replayedBytes: null,
        continued: false,
    };
    const fakeRec = new Uint8Array([0x50, 0x55, 0x52, 0x52, 0x54, 0x49, 0x4d, 0x45, 2, 0, 0, 0]);
    const fakeInspect = new Uint8Array(64);
    fakeInspect.fill(0xab);

    const basePage = embed.page();
    const baseExports = basePage.exports();
    const extraExports = {
        ...baseExports,
        purr_page_travel_keep(seconds) {
            st.keepSeconds = seconds;
            st.state = seconds > 0 ? 2 : 0; // LIVE or OFF
        },
        purr_page_pause(paused) {
            if (st.state === 0) return 0;
            if (st.state === 4) {
                st.playing = paused ? 0 : 1;
                return 1;
            }
            st.state = paused ? 3 : 2;
            if (!paused) st.shown = st.last;
            return 1;
        },
        purr_page_step() {
            if (st.state !== 3 && st.state !== 4) return 0;
            st.shown += 1;
            if (st.state === 3 && st.shown > st.last) st.last = st.shown;
            return 1;
        },
        purr_page_show(tick) {
            if (st.state !== 3 && st.state !== 4) return 0;
            if (tick < st.first || tick > st.last) return 0;
            st.shown = tick;
            return 1;
        },
        purr_page_continue() {
            if (st.state !== 3) return 0;
            st.last = st.shown;
            st.continued = true;
            return 1;
        },
        purr_page_recording() {
            if (st.state === 0) return 0;
            new Uint8Array(embed.wasmMemory.buffer, REC_OFFSET, fakeRec.length).set(fakeRec);
            return REC_OFFSET;
        },
        purr_page_recording_size() {
            return st.state === 0 ? 0 : fakeRec.length;
        },
        purr_page_replay(ptr, size) {
            st.replayedBytes = new Uint8Array(embed.wasmMemory.buffer).slice(ptr, ptr + size);
            st.state = 4; // REPLAY
            st.playing = 0;
            st.shown = st.first;
            st.checked = st.last;
            return 1;
        },
        purr_page_replay_end() {
            if (st.state === 4) st.state = 3;
        },
        purr_page_inspect() {
            new Uint8Array(embed.wasmMemory.buffer, INSPECT_OFFSET, fakeInspect.length).set(fakeInspect);
            return INSPECT_OFFSET;
        },
        purr_page_inspect_size() {
            return fakeInspect.length;
        },
        purr_page_travel() {
            const view = new DataView(embed.wasmMemory.buffer, TRAVEL_OFFSET, 336);
            view.setUint32(0, st.state, true);
            view.setUint32(4, st.first, true);
            view.setUint32(8, st.kept, true);
            view.setUint32(12, st.last, true);
            view.setUint32(16, st.shown, true);
            view.setUint32(20, st.tickRate, true);
            view.setUint32(24, st.checked, true);
            view.setUint32(28, st.differs, true);
            view.setUint32(32, st.unreadable, true);
            view.setUint8(36, st.playing);
            view.setUint8(37, st.otherBuild);
            view.setUint8(38, st.background);
            view.setUint8(39, st.followed);
            view.setBigUint64(40, st.state === 2 ? 0n : st.hash, true);
            view.setBigUint64(48, st.expected, true);
            view.setBigUint64(56, st.got, true);
            writeCString(embed.wasmMemory, TRAVEL_OFFSET + 64, 128, st.why);
            writeCString(embed.wasmMemory, TRAVEL_OFFSET + 192, 128, st.refused);
            view.setUint32(320, st.fieldsReset, true);
            view.setUint32(324, st.entitiesDropped, true);
            view.setUint32(328, st.tasksDropped, true);
            view.setUint32(332, 0, true);
            return TRAVEL_OFFSET;
        },
    };
    const page = pageOver(extraExports, basePage.frame);
    return { game, schema, page, st, fakeRec, fakeInspect };
}

try {
    const { game, schema, page, st, fakeRec, fakeInspect } = makeTravelMock();
    const sim = Simulation.create(game, page, schema, { timeTravel: { keepSeconds: 10 } });
    try {
        assert.equal(st.keepSeconds, 10);
        assert.equal(sim.travel.state, 'live');
        assert.equal(sim.travel.paused, false);
        assert.equal(sim.travel.hash, '0000000000000000');
        assert.equal(sim.travel.tickRate, 60);

        assert.equal(sim.pause(), true);
        assert.equal(sim.travel.state, 'paused');
        assert.equal(sim.travel.paused, true);

        assert.equal(sim.step(), true);
        assert.equal(sim.travel.shown, 11);

        assert.equal(sim.showTick(3), true);
        assert.equal(sim.travel.shown, 3);
        assert.equal(sim.travel.hash, '0123456789abcdef');

        const snap = sim.inspect();
        assert.ok(snap);
        assert.deepEqual([...snap], [...fakeInspect]);

        const rec = sim.recording();
        assert.ok(rec);
        assert.deepEqual([...rec], [...fakeRec]);

        assert.equal(sim.replay(rec), true);
        assert.deepEqual([...st.replayedBytes], [...fakeRec]);
        assert.equal(sim.travel.replaying, true);
        assert.equal(sim.travel.paused, true);
        assert.equal(sim.travel.checked, 11);

        sim.endReplay();
        assert.equal(sim.travel.state, 'paused');

        assert.equal(sim.continueFromHere(), true);
        assert.equal(st.continued, true);

        assert.equal(sim.resume(), true);
        assert.equal(sim.travel.state, 'live');
        assert.equal(sim.travel.paused, false);

        sim.setTimeTravel(0);
        assert.equal(sim.travel.state, 'off');
        assert.equal(sim.recording(), null);
        console.log('ok - Web Simulation time travel & inspect API');
    } finally {
        sim.close();
    }
} finally {
    restoreWindow();
}
