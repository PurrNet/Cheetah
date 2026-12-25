import assert from "node:assert/strict";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { test } from "node:test";
import { simulationIdentity } from "./identity.mjs";

test("the Editor announces only a complete, unambiguous simulation identity", t => {
    const copy = mkdtempSync(join(tmpdir(), "purr-identity-"));
    t.after(() => rmSync(copy, { recursive: true, force: true }));
    const dir = join(copy, "Library/Purr/gen");
    mkdirSync(dir, { recursive: true });
    assert.throws(() => simulationIdentity(copy), /Rebuild the Unity fixture/);
    const read = text => {
        writeFileSync(join(dir, "game_identity.c"), text);
        return simulationIdentity(copy);
    };
    const id = "00ffa901".repeat(8);
    const define = `#define PURR_SIMULATION_ID "${id}"`;
    const bytes = `const uint8_t purr_game_identity[32] = {${Array(8).fill("0,255,169,1").join(",")}};`;
    for (const newline of ["\n", "\r\n"])
        assert.equal(read([define, "", bytes, "const uint8_t purr_game_identity_parts[1] = {0};"].join(newline)), id);
    for (const bad of [define, bytes, define + "\n" + define + "\n" + bytes,
        define + "\n" + bytes + "\n" + bytes, define + "\n" + bytes.replace("255", "254"),
        define.replace(id, id.toUpperCase()) + "\n" + bytes, define.replace(id, id.slice(2)) + "\n" + bytes,
        define.replace(id, "0".repeat(64)) + "\n" + bytes.replaceAll("0,255,169,1", "0,0,0,0")])
        assert.throws(() => read(bad), /Rebuild the Unity fixture/);
});
