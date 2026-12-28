// A dedicated server an editor starts beside itself: everyone who joins plays in one match, and it stops as the editor
// does. Its options' own errors too.
import assert from "node:assert/strict";
import { spawn, spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { freePort } from "../../tools/test_program.mjs";

const [server] = process.argv.slice(2);
const env = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };
const args = (port, ...rest) => ["--anonymous", "--udp-only", "--local", "--port", String(port), "--frames", "20000", ...rest];

const refused = (words, why) => {
    const run = spawnSync(server, words, { encoding: "utf8", timeout: 10000, env });
    assert.notEqual(run.status, 0, words.join(" "));
    assert.match(run.stderr, why);
};
const port = await freePort();
refused(["--anonymous", "--local", "--frames", "10"], /--local needs --udp-only/);
const folder = mkdtempSync(join(tmpdir(), "purr-server-local-"));
try {
    const big = join(folder, "opening");
    writeFileSync(big, Buffer.alloc(4096));
    refused(args(port, "--opening", join(folder, "none")), /--opening: /);
    refused(args(port, "--opening", big), /--opening: /);

    // It goes with the program that started it, or as that one deletes a file
    const goes = join(folder, "goes");
    const parent = spawn(process.execPath, ["-e", "setTimeout(() => {}, 60000)"], { stdio: "ignore" });
    try {
        await stops(["--parent", String(parent.pid)], () => parent.kill());
        writeFileSync(goes, "");
        await stops(["--while", goes], () => rmSync(goes));
    } finally {
        parent.kill();
    }
} finally {
    rmSync(folder, { recursive: true });
}

// A server started with `words` runs until `stop`, and ends then
async function stops(words, stop) {
    const child = spawn(server, args(port, "--one-match", ...words), { env, stdio: ["ignore", "ignore", "pipe"] });
    let said = "";
    child.stderr.on("data", text => { said += text; });
    const over = new Promise(done => child.on("exit", (code, signal) => done({ code, signal })));
    try {
        for (const end = Date.now() + 10000; !said.includes(`listening on port ${port}`);) {
            assert.ok(Date.now() < end, said);
            await new Promise(done => setTimeout(done, 20));
        }
        await new Promise(done => setTimeout(done, 300));
        assert.equal(child.exitCode, null, said);
        stop();
        const ended = await Promise.race([over, new Promise(done => setTimeout(() => done(null), 5000))]);
        assert.deepEqual(ended, { code: 0, signal: null }, said);
    } finally {
        child.kill();
    }
}
