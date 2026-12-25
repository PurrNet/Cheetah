import test from "node:test";
import assert from "node:assert/strict";
import { compare, summarize } from "./performance.mjs";

test("ECS timings use nearest rank and reject partial runs", () => {
    const rows = Array.from({ length: 100 }, (_, i) => [100 - i, i, 0]);
    assert.deepEqual(summarize(rows, 100).tick, { p50: 50, p95: 95, p99: 99 });
    assert.throws(() => summarize(rows, 101), /Incomplete/);
    rows[0][1] = -1;
    assert.throws(() => summarize(rows, 100), /invalid/);
});

test("ECS comparisons need compatible environments, timings and simulation histories", () => {
    const current = {
        context: { threads: 1 },
        results: [1000, 10000, 100000].map(entities => ({
            entities, digest: "abc", ns: summarize([[15, 20, 0]], 1),
        })),
    };
    const baseline = structuredClone(current);
    baseline.results[0].ns.tick.p50 = 10;
    const [delta] = compare(current, baseline);
    assert.equal(delta.percent.tick.p50, 50);
    assert.equal(delta.percent.snapshot.p50, null);
    assert.throws(() => compare(current, { ...baseline, context: { threads: 2 } }), /Incompatible/);
    baseline.results[2].digest = "changed";
    assert.throws(() => compare(current, baseline), /determinism/);
    delete baseline.results[0].ns.hash.p95;
    assert.throws(() => compare(current, baseline), /Invalid baseline/);
});
