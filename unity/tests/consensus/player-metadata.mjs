// Requires a local purr install containing each selected platform's runtime.
// Android uses the installed NDK. iOS generates the sources for Xcode.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { parseArgs } from "node:util";

const { values, positionals } = parseArgs({
    options: { purr: { type: "string" }, work: { type: "string" } }, allowPositionals: true,
});
assert.ok(values.purr && values.work, "Supply --purr <purr> --work <scratch> [native web android ios]");
const targets = positionals.length ? positionals : ["native", "web", "android", "ios"];
const purr = resolve(values.purr), work = resolve(values.work);
mkdirSync(work, { recursive: true });
const root = mkdtempSync(join(work, "metadata-"));
try {
    mkdirSync(join(root, "Assets"));
    writeFileSync(join(root, "Assets/game.purr"), `
settings { tickRate = 60; maxPlayers = 6; title = "Metadata"; appId = "tests.consensus.metadata"; }
singleton State { int count; }
scene Main { }
system Tick(mut State state) { state.count++; }
`);
    let expected;
    for (const target of targets) {
        assert.ok(["native", "web", "android", "ios"].includes(target));
        const folder = join(root, target), file = join(folder, "player.simulation");
        const flags = target === "native" ? [] : ["--" + target];
        function compile() {
            return execFileSync(purr, ["unity", "Assets", "--assets", "Assets", "--release", ...flags, "-o", folder], {
                cwd: root, windowsHide: true, timeout: 240000, encoding: "utf8", stdio: "pipe",
                env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "",
                    PURR_CONSENSUS_PLAYER: undefined, PURR_CONSENSUS_PUBLISHER_TOKEN: undefined },
            });
        }
        compile();
        const metadata = readFileSync(file, "utf8");
        const [build, seats, producer, ...rest] = metadata.split("\n");
        assert.match(build, /^[a-f0-9]{64}$/);
        assert.notEqual(build, "0".repeat(64));
        assert.equal(build, expected ??= build, "One simulation must have one identity across player platforms");
        assert.equal(seats, "6");
        assert.equal(rest.length, 0);
        assert.ok(producer && producer === readFileSync(join(folder, "made-by"), "utf8"));
        assert.match(compile(), /nothing changed since the last build/);
        writeFileSync(file, "stale");
        assert.doesNotMatch(compile(), /nothing changed since the last build/);
        assert.equal(readFileSync(file, "utf8"), metadata, "A stale identity must invalidate the build cache");
        console.log(target + " simulation metadata, tool stamp and cache passed.");
    }
} finally {
    rmSync(root, { force: true, recursive: true });
}
