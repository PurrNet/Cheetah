import assert from "node:assert/strict";
import test from "node:test";
import { canaryMetrics, canaryMode } from "./canary.mjs";

test("canary lead requires an explicit player and a clean reconnect run", () => {
    assert.equal(canaryMode({ player: "baseline", reconnect: true }), null);
    for (const mode of ["fixed", "adaptive", "margin"]) {
        const valid = { player: mode, reconnect: true, "canary-lead": mode };
        assert.equal(canaryMode(valid), mode);
        for (const change of [{ reconnect: false }, { player: "" }, { "canary-lead": "other" },
            { stalls: true }, { lead: "stress" }, { baseline: "old.dll" }])
            assert.throws(() => canaryMode({ ...valid, ...change }), /--reconnect/);
    }
});

const guest = { mode: "margin", joins: 2, welcomes: 2, seat: 1, live: 1500, timed: 1500,
    missed: 2, measured: 1490, totalUs: 59600000, p95Us: 50250, depthSamples: 3000,
    depthSum: 7500, maxDepth: 4, runTicks: 1530, againTicks: 21 };

test("only numbered accepted decisions contribute latency and only counters are published", () => {
    assert.deepEqual(canaryMetrics({ ...guest, extra: "discard" }, "margin", "guest"), {
        seat: 1, live: 1500, timed: 1500, missed: 2, measured: 1490, meanMs: 40, p95Ms: 50.25,
        depthSamples: 3000, meanDepth: 2.5, maxDepth: 4, runTicks: 1530, againTicks: 21,
    });
    for (const mode of ["fixed", "adaptive"]) {
        const creator = { ...guest, mode, seat: 0 };
        assert.throws(() => canaryMetrics(creator, mode, "creator"));
        assert.equal(canaryMetrics({ ...creator, timed: 0 }, mode, "creator").timed, 0);
    }
});

test("fallback, incomplete reconnects and inconsistent counters disqualify a canary", () => {
    for (const change of [{ timed: 0 }, { timed: 1499 }, { joins: 1 }, { welcomes: 1 }, { seat: 0 },
        { mode: "fixed" }, { measured: 0 }, { measured: 1499 }, { missed: -1 }, { p95Us: null },
        { depthSamples: 0 }, { maxDepth: 2 }, { againTicks: 1531 }])
        assert.throws(() => canaryMetrics({ ...guest, ...change }, "margin", "guest"));
});
