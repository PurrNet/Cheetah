import assert from "node:assert/strict";
import { test } from "node:test";
import { observe } from "./stalls.mjs";
import { liveRow } from "./observe.mjs";

function decision(tick, mask = 0) {
    const number = tick < 128 ? [tick] : [128 | (tick & 127), tick >> 7];
    const events = tick === 25 ? [1, 0, 1] : [0];
    return Buffer.from([0x82, ...number, ...events, mask]);
}

test("the replay prefix excludes recipient timing and unrelated relay packets", () => {
    const row = decision(240, 2).subarray(1);
    assert.deepEqual(liveRow(Buffer.from([0x82, ...row])), row);
    for (const margin of [0, 32, 255])
        assert.deepEqual(liveRow(Buffer.from([0x8a, margin, ...row])), row);
    for (const packet of [Buffer.of(0x81, ...row), Buffer.of(0x80), Buffer.of(0x8a, 32),
        Buffer.of(0x82, ...Buffer.alloc(1190)), Buffer.of(0x8a, 1, ...Buffer.alloc(1190))])
        assert.equal(liveRow(packet), null);
});

for (const timed of [false, true]) test("directional holds and guest misses with " +
    (timed ? "timed" : "plain") + " decisions", () => {
    let clock = 0;
    const link = observe(() => clock);
    const guest = [], relay = [];
    const misses = new Set([25, 199, 205, 229, 230, 401, 405, 410, 429, 430]);
    const batch = Buffer.from([0x17, 3, 0, 0, 0, 0, ...Array(8).fill(0), 1, 0, 0, 0, 1, 1, 1, 0, 0, 1]);
    // Admission and private history must never start a live window.
    link.forward(true, Buffer.of(0x81), () => guest.push("history"));
    for (let tick = 25; tick < 600; tick++) {
        clock = tick * 1000 / 60;
        const row = decision(tick, misses.has(tick) ? 2 : 1);
        const packet = timed ? Buffer.from([0x8a, misses.has(tick) ? 255 : 32, ...row.subarray(1)]) : row;
        link.forward(true, packet, () => guest.push(tick));
        link.forward(false, tick === 202 ? batch : Buffer.of(0x10), () => relay.push(tick));
        if (tick === 208 || tick === 408) {
            assert.equal(guest.at(-1), tick === 208 ? 199 : 408);
            assert.equal(relay.at(-1), tick === 408 ? 399 : 208);
        }
    }
    const sequence = Array.from({ length: 575 }, (_, i) => i + 25);
    assert.deepEqual(guest, ["history", ...sequence]);
    assert.deepEqual(relay, sequence);
    const { first, down, up, other, firstOtherTicks } = link.result();
    assert.equal(first, 25);
    assert.deepEqual([down.elapsedMs, up.elapsedMs], [150, 150]);
    assert.deepEqual([down.inputs, up.inputs], [10, 9]);
    assert.deepEqual([down.missed, up.missed, other], [2, 4, 4]);
    assert.deepEqual(firstOtherTicks, [25, 199, 230, 430]);
});

test("rejects incomplete or discontinuous streams and malformed batches", () => {
    const link = observe();
    const send = () => {};
    assert.throws(() => observe().forward(true, decision(200), send));
    link.forward(true, decision(199), send);
    assert.throws(() => link.forward(true, decision(201), send));
    link.forward(true, decision(200), send);
    assert.throws(() => link.forward(false, Buffer.of(0x17, 2, 1), send));
    assert.throws(() => link.result());
});
