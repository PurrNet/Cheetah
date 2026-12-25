import assert from "node:assert/strict";
import { test } from "node:test";
import { leadProbe } from "./lead.mjs";
import { leadSession } from "./lead-link.mjs";

test("each compared player has its clock, and exports what the original does", () => {
    const symbols = ["purr_embed_abi", "purr_embed_consensus_room", "purr_embed_network_of"];
    const original = ["EXPORTS", ...symbols].join("\r\n    ") + "\r\n";
    for (const [mode, flags] of [["fixed", ["-DPURR_CONSENSUS_FIXED_TEST=1"]], ["adaptive", ["-DPURR_CONSENSUS_PLAIN_TEST=1"]], ["margin", []]])
        assert.deepEqual(leadSession(mode, original), { symbols, flags });
    assert.throws(() => leadSession("fixed", "EXPORTS\npurr_embed_abi\ninvalid"));
    assert.throws(() => leadSession("other", "EXPORTS\npurr_embed_abi"));
});

function decision(tick, missed) {
    const number = tick < 128 ? [tick] : [128 | (tick & 127), tick >> 7];
    return Buffer.from([0x82, ...number, 0, missed ? 2 : 0]);
}

function exercise(profile, feedback = "plain") {
    let clock = 0, timer;
    const probe = leadProbe(profile, () => clock, (callback, ms) => {
        assert.ok(!timer);
        timer = { callback, at: clock + ms };
        return timer;
    });
    function advance(at) {
        while (timer && timer.at <= at) {
            const event = timer;
            timer = undefined;
            clock = event.at;
            event.callback();
        }
        clock = at;
    }

    if (feedback !== "plain")
        probe.forward(false, Buffer.from('{"margin":1}'), () => {});
    const delivered = new Set(), sent = [], forwarded = [];
    for (let tick = 20; tick < 600; tick++) {
        advance(tick * 20);
        const target = tick + 2;
        if (target < 600 && (profile !== "stress" || target !== 520)) {
            sent.push(target);
            probe.forward(false, Buffer.of(0x10, target, target >> 8, 0, 0, 9), () => {
                delivered.add(target);
                forwarded.push(target);
            });
        }
        sent.push("report");
        probe.forward(false, Buffer.of(0x13), () => forwarded.push("report"));
        // Vary the returning decision time in the clean interval to
        // distinguish accepted latency from the simulated uplink delay.
        if (profile === "stress" && tick >= 180 && tick < 240 && tick % 10 === 0) advance(clock + 10);
        let replied = false;
        const missed = !delivered.has(tick);
        const packet = decision(tick, missed);
        const tagged = feedback === "margin" || feedback === "stale";
        const margin = missed && feedback !== "stale" ? 255 : 8;
        const response = tagged ? Buffer.from([0x8a, margin, ...packet.subarray(1)]) : packet;
        probe.forward(true, response, () => { replied = true; });
        assert.ok(replied);
    }
    assert.deepEqual(forwarded, sent);
    return probe.result();
}

test("ten isolated spikes miss ten decisions with a 40 ms deadline", () => {
    const { profile, total } = exercise("sparse");
    assert.equal(profile, "sparse");
    assert.deepEqual([total.active, total.missed, total.unseen], [420, 10, 0]);
    assert.deepEqual(total.acceptedMs, { p50: 40, p95: 40, mean: 40 });
    assert.equal(total.uplinkHoldMs.mean, 1.79); // Ten queues of 45, 25 and 5 ms.
});

test("the same input ticks see jitter, congestion and recovery while replies continue", () => {
    const { first, clean, jitter, slow, recovered, total } = exercise("stress");
    assert.equal(first, 20);
    assert.equal(clean.missed, 0);
    assert.equal(jitter.missed, 4);
    assert.equal(slow.missed, 120);
    assert.equal(slow.acceptedMs, null);
    assert.equal(recovered.missed, 2); // One queued behind tick 479 and one never sent.
    assert.equal(recovered.unseen, 1);
    assert.deepEqual([total.active, total.missed, total.accepted], [420, 126, 294]);
    assert.deepEqual(clean.acceptedMs, { p50: 40, p95: 50, mean: 41 });
    assert.deepEqual(total.acceptedMs, { p50: 40, p95: 40, mean: 40.2 });
    assert.equal(clean.uplinkHoldMs.mean, 0);
    assert.ok(slow.uplinkHoldMs.mean > 56 && slow.uplinkHoldMs.p95 <= 66);
});

test("read both live formats and require per-input measurements only when negotiated", () => {
    const current = exercise("stress", "margin"), earlier = exercise("stress", "fallback");
    assert.ok(current.offered && current.timed && earlier.offered && !earlier.timed);
    assert.deepEqual(current.total.acceptedMs, earlier.total.acceptedMs);
    assert.equal(current.total.missed, earlier.total.missed);
    assert.deepEqual(current.total.marginTicks, { p50: 0.5, p95: 0.5, mean: 0.5 });
    assert.equal(current.slow.marginTicks, null);
    assert.throws(() => exercise("stress", "stale"), /stale margin/);
    const link = leadProbe("sparse");
    assert.throws(() => link.forward(true, Buffer.of(0x8a, 255, 25, 0, 0), () => {}), /Unrequested/);
});

test("refuse an incomplete stream, duplicate inputs and unsupported packet formats", () => {
    assert.throws(() => leadProbe("unknown"));
    const link = leadProbe("sparse");
    const send = () => {};
    link.forward(false, Buffer.of(0x10, 25, 0, 0, 0, 5), send);
    assert.throws(() => link.forward(false, Buffer.of(0x10, 25, 0, 0, 0, 6), send));
    assert.throws(() => link.forward(false, Buffer.of(0x17, 2), send));
    link.forward(true, decision(25, false), send);
    assert.throws(() => link.forward(true, decision(27, false), send));
    assert.throws(() => link.result());
});
