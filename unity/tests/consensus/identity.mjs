import { readFileSync } from "node:fs";
import { join } from "node:path";

// Use the Editor's generated simulation identity before a trusted worker
// exists. The macro is the printable ID, the bytes are what the game uses.
export function simulationIdentity(copy) {
    const file = join(copy, "Library/Purr/gen/game_identity.c");
    let lines;
    try { lines = readFileSync(file, "utf8").split(/\r?\n/); }
    catch (cause) { throw new Error("Cannot read " + file + ". Rebuild the Unity fixture.", { cause }); }
    const definitions = lines.filter(line => line.startsWith("#define PURR_SIMULATION_ID "));
    const bytes = lines.filter(line => line.startsWith("const uint8_t purr_game_identity["));
    const id = definitions.length === 1 && /^#define PURR_SIMULATION_ID "([0-9a-f]{64})"$/.exec(definitions[0])?.[1];
    if (!id || id === "0".repeat(64) || bytes.length !== 1 ||
        bytes[0] !== "const uint8_t purr_game_identity[32] = {" + Buffer.from(id, "hex").join(",") + "};")
        throw new Error("Missing or inconsistent simulation identity in " + file + ". Rebuild the Unity fixture.");
    return id;
}
