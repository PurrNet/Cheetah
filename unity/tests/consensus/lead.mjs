// Compare two standalone installations on the same guest input schedule.
// The proxy timestamps both directions on one clock, outside the player.
import assert from "node:assert/strict";
import { decision } from "./stalls.mjs";

// Choose delay by input tick so batching by the OS or a change in sender
// lead cannot move a spike to a different sample. Keep the stream FIFO.
function delay(profile, tick) {
    if (profile === "sparse") return tick >= 200 && tick % 40 === 0 ? 45 : 0;
    const jitter = tick * 7 % 11;
    if (tick >= 240 && tick < 360) return tick % 30 === 15 ? 50 : 18 + jitter;
    if (tick >= 360 && tick < 480) return 56 + jitter;
    return 0;
}

function distribution(values) {
    if (!values.length) return null;
    values.sort((a, b) => a - b);
    const percentile = p => +values[Math.ceil(p * values.length) - 1].toFixed(2);
    return { p50: percentile(0.5), p95: percentile(0.95),
        mean: +(values.reduce((sum, n) => sum + n, 0) / values.length).toFixed(2) };
}

export function leadProbe(profile, now = () => performance.now(), schedule = setTimeout) {
    assert.ok(profile === "stress" || profile === "sparse");
    const queue = [], samples = Array.from({ length: 600 }, () => ({}));
    let timer, first, next, last = -1, offered = false, timed;
    function flush() {
        timer = undefined;
        while (queue.length) {
            const { due, sample, send } = queue[0];
            const at = now();
            if (at < due) {
                timer = schedule(flush, Math.ceil(due - at));
                return;
            }
            queue.shift();
            if (sample) sample.held = at - sample.sent;
            send();
        }
    }

    function measure(start, end) {
        const rows = samples.slice(start, end);
        const accepted = rows.filter(r => !r.missed);
        const sent = rows.filter(r => r.sent !== undefined);
        assert.ok(sent.length && sent.every(r => r.held >= 0));
        assert.ok(accepted.every(r => r.closed >= r.sent + r.held), "Accepted input missing at proxy");
        if (timed) assert.ok(rows.every(r => r.missed === (r.margin === 255)), "Missing or stale margin");
        return { start, active: rows.length, missed: rows.length - accepted.length, unseen: rows.length - sent.length,
            accepted: accepted.length, acceptedMs: distribution(accepted.map(r => r.closed - r.sent)),
            uplinkHoldMs: distribution(sent.map(r => r.held)),
            marginTicks: timed ? distribution(accepted.map(r => r.margin / 16)) : undefined };
    }

    return {
        forward(fromRelay, data, send) {
            const at = now();
            if (fromRelay) {
                if (data[0] === 0x82 || data[0] === 0x8a) {
                    timed ??= data[0] === 0x8a;
                    assert.equal(timed, data[0] === 0x8a, "Live envelope changed on the same connection");
                    assert.ok(!timed || offered, "Unrequested arrival margins");
                    const { tick, missed } = decision(data);
                    first ??= tick;
                    assert.equal(tick, next ?? first, "Skipped or repeated guest decision");
                    next = tick + 1;
                    Object.assign(samples[tick], { closed: at, missed, margin: timed ? data[1] : undefined });
                }
                return send();
            }
            if (data[0] === 0x7b) offered = JSON.parse(data.toString()).margin === 1;
            // Direct loopback never negotiates the public WSS batch format.
            assert.notEqual(data[0], 0x17, "Expected individual loopback packets");
            let sample, due = at;
            if (data[0] === 0x10) {
                const tick = data.readUInt32LE(1);
                assert.ok(tick > last && tick < samples.length, "Invalid or repeated input");
                last = tick;
                sample = samples[tick];
                sample.sent = at;
                due += delay(profile, tick);
            }
            assert.ok(queue.length < 256, "Guest uplink backlog exceeded the trial limit");
            queue.push({ due, sample, send });
            if (timer === undefined) flush();
        },
        result() {
            assert.ok(first < 180 && next === 600 && queue.length === 0, "Incomplete guest timing trial");
            const result = { first, profile, offered, timed, total: measure(180, 600) };
            if (profile === "sparse") return result;
            return { ...result, clean: measure(180, 240), jitter: measure(240, 360),
                slow: measure(360, 480), recovered: measure(480, 600), tail: measure(540, 600) };
        },
        dispose() {
            clearTimeout(timer);
            queue.length = 0;
        },
    };
}
