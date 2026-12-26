// A Mac's games for both of its CPUs, built by an installed purr on Apple silicon:
//   node compiler/cli/tests/mac_universal_test.mjs --purr <installed purr> [--keep <folder>]
// What ships (a release, a distribution, a server, an engine's library) is one file for Apple silicon and Intel, and
// plays the same match on both: here as it is and under Rosetta. With --keep, a folder gets the programs and what they
// said, for an Intel Mac to play them again:
//   node compiler/cli/tests/mac_universal_test.mjs --played <folder>
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { askedTooMuch } from "../../../tools/oldest_systems.mjs";

const option = (name) => {
    const at = process.argv.indexOf(name);
    return at < 0 ? null : resolve(process.argv[at + 1]);
};
const env = { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "" };
const run = (program, args, more = {}) => spawnSync(program, args, { encoding: "utf8", env: { ...env, ...more }, timeout: 900000, maxBuffer: 64 * 1024 * 1024 });
const SERVER = ["--anonymous", "--udp-only", "--port", "27847", "--frames", "10"];

function sumOf(program, starts = []) {
    const ran = run([...starts, program][0], [...starts, program, "--frames", "120"].slice(1));
    const sum = /sum at 30: [0-9a-f]{8}/.exec(ran.stderr)?.[0];
    assert.ok(ran.status === 0 && sum, `${[...starts, program].join(" ")} ended with ${ran.status} and no sum:\n${ran.stdout}${ran.stderr}${ran.error ?? ""}`);
    return sum;
}

function serves(program, starts = []) {
    const ran = run([...starts, program][0], [...starts, program, ...SERVER].slice(1));
    assert.equal(ran.status, 0, ran.stderr);
    assert.match(ran.stderr, /dedicated server listening on port 27847/);
}

const played = option("--played");
if (played) {
    const said = readFileSync(join(played, "said.txt"), "utf8").trim();
    for (const name of ["release", "distribution", "large"]) assert.equal(sumOf(join(played, name, "game")), said, `the ${name} game on ${process.arch}`);
    serves(join(played, "server", "game-server"));
    console.log(`mac universal: ${process.arch} plays the match the other Mac did (${said})`);
    process.exit(0);
}

const purr = option("--purr"), keep = option("--keep");
if (!purr) throw new Error("usage: node compiler/cli/tests/mac_universal_test.mjs --purr <installed purr> [--keep <folder>]");
const cpus = (file) => {
    const ran = run("lipo", ["-archs", file]);
    assert.equal(ran.status, 0, ran.stderr);
    return ran.stdout.trim().split(/\s+/).sort().join(" ");
};
const BOTH = "arm64 x86_64";
assert.equal(cpus(join(dirname(purr), "..", "lib", "native", "libpurr_platform.a")), BOTH, "this installation's platform layer is for one CPU (.github/mac-universal.sh)");

const work = mkdtempSync(join(tmpdir(), "purr-mac-")), game = join(work, "game"), out = join(work, "out");
function build(args, output, warns = false) {
    const ran = run(purr, [...args, "-o", output]);
    const said = `${ran.stdout}${ran.stderr}`;
    assert.equal(ran.status, 0, `purr ${args.join(" ")}:\n${said}`);
    if (!warns) assert.doesNotMatch(said, /warning/);
    return warns ? said : output;
}
const source = (systems = "") => `extern void report(int tick, float sum);
singleton Sum { int tick; float total; }
system Add(mut Sum s)
{
    s.tick += 1;
    float x = float(s.tick) * 0.37;
    s.total += Math.Sin(x) * Math.Exp(-x * 0.01) + Math.Sqrt(x) / (1.0 + Math.Cos(x) * 0.5);
    if (s.tick == 30) report(s.tick, s.total);
}
${systems}scene Main { }
`;
const report = `#include <stdio.h>
#include <string.h>
void report(int tick, float sum);
void report(int tick, float sum)
{
    unsigned bits;
    memcpy(&bits, &sum, sizeof bits);
    fprintf(stderr, "sum at %d: %08x\\n", tick, bits);
}
`;

try {
    mkdirSync(game, { recursive: true });
    writeFileSync(join(game, "main.purr"), source());
    writeFileSync(join(game, "report.c"), report);

    // A build to try here is this Mac's alone: it compiles once
    const own = build(["build", game], join(out, "own", "game"));
    assert.equal(cpus(own), process.arch === "arm64" ? "arm64" : "x86_64");
    const sum = sumOf(own);

    const rosetta = run("arch", ["-x86_64", "/usr/bin/true"]).status === 0;
    const both = rosetta ? [[], ["arch", "-x86_64"]] : [[]];
    const kept = (name) => keep && cpSync(join(out, name), join(keep, name), { recursive: true });
    for (const name of ["release", "distribution"]) {
        const program = build(["build", game, `--${name}`], join(out, name, "game"));
        assert.equal(cpus(program), BOTH, `the ${name} game`);
        assert.deepEqual(askedTooMuch(readFileSync(program)), [], `the ${name} game asks for a newer macOS`);
        for (const starts of both) assert.equal(sumOf(program, starts), sum, `the ${name} game's match, ${starts.join(" ") || "as it is"}`);
        kept(name);
    }
    const server = build(["build", game, "--server", "--release"], join(out, "server", "game-server"));
    assert.equal(cpus(server), BOTH);
    for (const starts of both) serves(server, starts);
    kept("server");
    // A server's debug build is put online too, and its plumbing is compiled another way
    assert.equal(cpus(build(["build", game, "--server"], join(out, "debug-server", "game-server"))), BOTH);

    // What an engine's player loads
    const ships = join(work, "ships");
    build(["unity", game, "--release", "--staged", ships], join(out, "unity"));
    const libraries = readdirSync(ships).filter((name) => name.endsWith(".dylib")).sort();
    assert.deepEqual(libraries, ["game.dylib", "libpurr_embed.dylib"]);
    for (const name of libraries) {
        assert.equal(cpus(join(ships, name)), BOTH, name);
        assert.deepEqual(askedTooMuch(readFileSync(join(ships, name))), [], name);
    }
    // ...and what its editor's Play does
    build(["unity", game], join(out, "play"));
    const play = readdirSync(join(out, "play")).find((name) => /^game-\d+\.dylib$/.test(name));
    assert.equal(cpus(join(out, "play", play)), process.arch === "arm64" ? "arm64" : "x86_64");

    // A game big enough for its C to be in parts
    const large = join(work, "large");
    mkdirSync(large);
    writeFileSync(join(large, "main.purr"), source(`singleton State { int value; }\n${Array.from({ length: 400 }, (_, i) =>
        `system Many${i}(mut State state) {\n${`state.value = state.value * 31 + ${i};\n`.repeat(200)}}\n`).join("")}`));
    writeFileSync(join(large, "report.c"), report);
    const largeGame = build(["build", large, "--release"], join(out, "large", "game"));
    assert.ok(existsSync(join(large, ".purr", "native-release", "gen", "game_part1.c")), "the large game's C is in parts");
    assert.equal(cpus(largeGame), BOTH);
    for (const starts of both) assert.equal(sumOf(largeGame, starts), sum);
    kept("large");
    if (keep) writeFileSync(join(keep, "said.txt"), `${sum}\n`);

    // A game's own library: with both CPUs it's as any game, and with one the game is that one's, which is said
    const twice = join(work, "twice.c"), sdk = { SDKROOT: run("xcrun", ["--show-sdk-path"]).stdout.trim() };
    writeFileSync(twice, "int twice(int n);\nint twice(int n) { return n * 2; }\n");
    writeFileSync(join(game, "main.purr"), source().replace("system Add", "extern int twice(int n);\nsystem Add").replace("s.tick == 30", "twice(s.tick) == 60"));
    for (const [name, kind] of [["libtwice.dylib", ["-shared", "-install_name", "@rpath/libtwice.dylib"]], ["twice.o", ["-c"]]]) {
        for (const [arches, wants] of [[["-arch", "arm64", "-arch", "x86_64"], BOTH], [["-arch", "arm64"], "arm64"]]) {
            const made = join(work, name), library = join(game, name.replace("twice.o", "libtwice.a"));
            const compiled = run(purr, ["cc", ...arches, "-mmacosx-version-min=12.0", ...kind, twice, "-o", made], sdk);
            assert.equal(compiled.status, 0, compiled.stderr);
            if (name.endsWith(".o")) assert.equal(run("libtool", ["-static", "-o", library, made]).status, 0);
            else cpSync(made, library);
            const program = join(out, "library", "game");
            const said = build(["build", game, "--release"], program, true);
            assert.equal(cpus(program), wants, `with a ${wants} ${name}`);
            assert.equal(/libtwice\.\w+ has no x86_64 code/.test(said), wants !== BOTH, said);
            assert.equal(sumOf(program), sum);
            rmSync(library);
        }
    }
    console.log(`mac universal: passed${rosetta ? "" : " (Rosetta isn't installed: the Intel halves weren't run)"}`);
} finally {
    rmSync(work, { recursive: true, force: true, maxRetries: 10, retryDelay: 100 });
}
