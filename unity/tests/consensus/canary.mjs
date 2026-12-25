import assert from "node:assert/strict";

export function canaryMode(options) {
    const mode = options["canary-lead"];
    if (mode === undefined) return null;
    assert.ok(["fixed", "adaptive", "margin"].includes(mode) && options.player && options.reconnect &&
        options.lead === undefined && options.baseline === undefined && !options.stalls,
        "Use --player <directory> --reconnect --canary-lead <fixed|adaptive|margin> with --site <website> or --hosted.");
    return mode;
}

// Only report known counters. A missing probe or an older relay that
// silently fell back to plain decisions cannot qualify a margin run.
export function canaryMetrics(metrics, mode, role) {
    const { joins, welcomes, seat, live, timed, missed, measured, totalUs, p95Us,
        depthSamples, depthSum, maxDepth, runTicks, againTicks } = metrics;
    assert.equal(metrics.mode, mode);
    assert.equal(joins, 2);
    assert.equal(welcomes, joins);
    assert.equal(seat, role === "guest" ? 1 : 0);
    assert.equal(timed, mode === "margin" ? live : 0);
    for (const value of [live, missed, measured, totalUs, p95Us, depthSamples, depthSum, maxDepth, runTicks, againTicks])
        assert.ok(Number.isSafeInteger(value) && value >= 0);
    assert.ok(live <= 1800 && measured > 0 && measured + missed <= live && totalUs >= p95Us && p95Us > 0);
    assert.ok(depthSamples > 0 && maxDepth <= 1800 && depthSum >= maxDepth && depthSum <= maxDepth * depthSamples);
    assert.ok(runTicks > 0 && againTicks <= runTicks);
    return { seat, live, timed, missed, measured, meanMs: totalUs / measured / 1000, p95Ms: p95Us / 1000,
        depthSamples, meanDepth: depthSum / depthSamples, maxDepth, runTicks, againTicks };
}
