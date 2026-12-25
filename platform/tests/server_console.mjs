import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";

for (const [server, dev] of [[process.argv[2], true], [process.argv[3], false]]) {
    const run = spawnSync(server, ["--anonymous", "--udp-only", "--port", "39487", "--frames", "100"], {
        encoding: "utf8", input: "help\nmatches\nhash 99\ncalc (10 + 5) * 2\n", timeout: 10000,
        env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" }
    });
    assert.equal(run.status, 0, run.stderr);
    assert.equal(/^30\r?$/m.test(run.stdout), dev, run.stdout);
    assert.equal(run.stdout.includes("0 active matches"), dev, run.stdout);
    assert.equal(run.stdout.includes("No such match"), dev, run.stdout);
}
