// Games and servers for Linux, built by an installed purr on any system:
//   node compiler/cli/tests/linux_test.mjs --purr <installed purr>
// Each asks for nothing newer than the oldest Linux supported has (tools/oldest_systems.mjs), is the same simulation as
// this system's own build, and runs: here on Linux, elsewhere in a container of that oldest one where Docker is there.
// The game writes its world's hash after some floats' work, so this system's program and Linux' say the same number.
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { askedTooMuch } from "../../../tools/oldest_systems.mjs";
import { noLinux, runOnLinux } from "../../../tools/on_linux.mjs";

const at = process.argv.indexOf("--purr");
if (at < 0) throw new Error("usage: node compiler/cli/tests/linux_test.mjs --purr <installed purr>");
const purr = resolve(process.argv[at + 1]);
const work = mkdtempSync(join(tmpdir(), "purr-linux-")), game = join(work, "game"), out = join(work, "out");
const env = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };
const run = (program, args, options = {}) => spawnSync(program, args, { encoding: "utf8", env, windowsHide: true, timeout: 600000, ...options });

function build(args, output) {
    const ran = run(purr, [...args, "-o", output]);
    assert.equal(ran.status, 0, `purr ${args.join(" ")}:\n${ran.stdout}${ran.stderr}`);
    assert.doesNotMatch(ran.stdout + ran.stderr, /: warning/);
    return output;
}

try {
    mkdirSync(game, { recursive: true });
    // Its C says the numbers: what a C library does with a game's own C is in the test too
    writeFileSync(join(game, "main.purr"), `extern void report(int tick, float sum);
singleton Sum { int tick; float total; }
system Add(mut Sum s)
{
    s.tick += 1;
    float x = float(s.tick) * 0.37;
    s.total += Math.Sin(x) * Math.Exp(-x * 0.01) + Math.Sqrt(x) / (1.0 + Math.Cos(x) * 0.5);
    if (s.tick == 30) report(s.tick, s.total);
}
scene Main { }
`);
    writeFileSync(join(game, "report.c"), `#include <stdio.h>
#include <string.h>
void report(int tick, float sum);
void report(int tick, float sum)
{
    unsigned bits;
    memcpy(&bits, &sum, sizeof bits);
    fprintf(stderr, "sum at %d: %08x\\n", tick, bits);
}
`);
    const here = process.platform === "win32" ? ".exe" : "";
    const own = build(["build", game], join(out, `own${here}`));
    const said = run(own, ["--frames", "120"]);
    const sum = /sum at 30: [0-9a-f]{8}/.exec(said.stderr)?.[0];
    assert.ok(sum, `this system's game said no sum (${said.status}):\n${said.stdout}${said.stderr}`);

    const why = noLinux();
    for (const [name, args] of [["debug", []], ["release", ["--release"]], ["distribution", ["--distribution"]]]) {
        const program = build(["build", game, "--linux", ...args], join(out, name, "game"));
        const seen = { linux: 0, macos: 0 };
        assert.deepEqual(askedTooMuch(readFileSync(program), seen), [], `the ${name} game asks for a newer Linux`);
        assert.equal(seen.linux, 1, `the ${name} game is a Linux program`);
        if (why) continue;
        const ran = runOnLinux(program, ["--frames", "120"]);
        assert.equal(ran.status, 0, `the ${name} game ended with ${ran.status}:\n${ran.stdout}${ran.stderr}`);
        assert.ok(ran.stderr.includes(sum), `the ${name} game's sum isn't this system's (${sum}):\n${ran.stderr}`);
    }
    const server = build(["build", game, "--server", "--release", "--linux"], join(out, "server", "game-server"));
    const ownServer = build(["build", game, "--server", "--release"], join(out, `own-server${here}`));
    assert.equal(readFileSync(`${server}.simulation`, "utf8"), readFileSync(`${ownServer}.simulation`, "utf8"), "one simulation on both systems");
    assert.deepEqual(askedTooMuch(readFileSync(server)), []);
    if (!why) {
        const ran = runOnLinux(server, ["--anonymous", "--udp-only", "--port", "27845", "--frames", "10"]);
        assert.equal(ran.status, 0, ran.stderr);
        assert.match(ran.stderr, /dedicated server listening on port 27845/);
    }

    // The library an engine's Linux player loads, and the host beside it
    const unity = join(out, "unity");
    build(["unity", game, "--release", "--linux"], unity);
    const libraries = readdirSync(unity).filter((name) => name.endsWith(".so"));
    assert.deepEqual(libraries.map((name) => name.replace(/-\d+/, "-n")).sort(), ["game-n.so", "libpurr_embed.so"]);
    for (const name of libraries) assert.deepEqual(askedTooMuch(readFileSync(join(unity, name))), [], name);
    // Built again with nothing changed, it's left as it is
    build(["unity", game, "--release", "--linux"], unity);
    assert.deepEqual(readdirSync(unity).filter((name) => name.endsWith(".so")), libraries);

    // A function no C defines is said by the link, and not by the player's machine
    writeFileSync(join(game, "report.c"), "");
    const missing = run(purr, ["unity", game, "--release", "--linux", "-o", join(out, "missing")]);
    assert.notEqual(missing.status, 0);
    assert.match(missing.stdout + missing.stderr, /report/);

    for (const [args, words] of [[["build", game, "--linux", "--web"], /use only one of/], [["run", game, "--linux"], /--linux/]]) {
        const refused = run(purr, args);
        assert.notEqual(refused.status, 0, args.join(" "));
        assert.match(refused.stderr, words);
    }
    console.log(why ? `purr_cli_linux: built, and not run: ${why}` : "purr_cli_linux: passed");
} finally {
    rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
}
