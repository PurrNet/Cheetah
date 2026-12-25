import assert from "node:assert/strict";

// How each player of the comparison is built: which clock its session has (engine/src/session_consensus.h), and whether its
// room client asks the relay how early its inputs came (MARGIN, platform/src/consensus.c). `symbols`: what the library exports.
export function leadSession(mode, definition) {
    const [header, ...symbols] = definition.trim().split(/\s+/);
    assert.ok(header === "EXPORTS" && symbols.length && symbols.every(name => /^purr_embed_\w+$/.test(name)));
    assert.ok(["fixed", "adaptive", "margin"].includes(mode));
    return { symbols, flags: mode === "fixed" ? ["-DPURR_CONSENSUS_FIXED_TEST=1"] :
        mode === "adaptive" ? ["-DPURR_CONSENSUS_PLAIN_TEST=1"] : [] };
}
