// A game's debug build and its release play one match: the
// build's mode is no part of the identity, as the packages that come with purr give the same bits in every mode and
// a game's own C is expected to. For Box3D and Box2D, a scene of bodies that move and touch, and for a game with C of
// its own, a count the simulation keeps through a C function: each is built in debug and with --release, the two
// builds have one simulation identity, and each replays the match the other recorded with the world's hash the same
// every tick. So does a debug build that takes the engine and the physics that came compiled with purr (lib/editor)
// with one that compiled them, and both have the same constants worked out by code. And who joins a match may start it itself (purr_game.pure_start) where its handlers ask a package that
// comes with purr, and not where they call C of the game's own.
// node compiler/cli/tests/package_modes_test.mjs --purr <installation>/bin/purr [--keep]
// It needs a purr that can build games, as cache_test.mjs does (PURR_TEST_INSTALLATION, compiler/cli/CMakeLists.txt).
import { cpSync, existsSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { run as program } from "../../../tools/test_program.mjs";

let purr = null, keep = false;
for (let i = 2; i < process.argv.length; i++) {
    if (process.argv[i] === "--purr") purr = resolve(process.argv[++i] ?? "");
    else if (process.argv[i] === "--keep") keep = true;
    else throw new Error(`unknown argument ${process.argv[i]}: node compiler/cli/tests/package_modes_test.mjs --purr <installation>/bin/purr [--keep]`);
}
if (purr && !existsSync(purr) && existsSync(`${purr}.exe`)) purr += ".exe"; // <installation>/bin/purr, on Windows
if (!purr || !existsSync(purr)) throw new Error(`--purr needs an installation's purr, which builds games; there is none at ${purr}`);

const exe = process.platform === "win32" ? ".exe" : "";

function check(condition, message) {
    if (!condition) throw new Error(message);
}

async function run(executable, args, cwd) {
    const { code, out, why } = await program(executable, args, { cwd, seconds: 600 });
    return { code, said: why ? `${out}\n${why}` : out };
}

// Crates stacked a little askew on a floor, and balls thrown at them: bodies that fall, slide, hit and come to rest;
// and a count kept by C of the game's own, through extern, with waves that code works out as the game builds
const games = {
    box3d: { "purr.packages": "box3d\n", "game.purr": `using Box3D;

scene Main { }

event(EarlySpawned) Build(with Main)
{
    Spawn(Body { type = BodyType.Static, position = float3(0, -0.5, 0) }, Box { size = float3(40, 1, 40) });
    for (int i = 0; i < 6; i++) Spawn(Body { position = float3(0.03 * i, 0.5 + 1.05 * i, 0.02 * i) }, Box);
    for (int i = 0; i < 4; i++)
    {
        Spawn(Body { position = float3(-6 + 0.4 * i, 2 + i, 0.1 * i), velocity = float3(8, 0, 0.3) }, Sphere { radius = 0.3, bounce = 0.4 });
    }
}

singleton Floor { bool met; }

event(PlayerJoined joined) Look(mut Floor floor, Physics physics)
{
    floor.met = physics.Raycast(float3(0, 20, 0), float3(0, -20, 0), out RayHit _);
}
` },
    box2d: { "purr.packages": "box2d\n", "game.purr": `using Box2D;

scene Main { }

event(EarlySpawned) Build(with Main)
{
    Spawn(Body { type = BodyType.Static, position = float2(0, -0.5) }, Box { size = float2(40, 1) });
    for (int i = 0; i < 6; i++) Spawn(Body { position = float2(0.03 * i, 0.5 + 1.05 * i) }, Box);
    for (int i = 0; i < 4; i++)
    {
        Spawn(Body { position = float2(-6 + 0.4 * i, 2 + i), velocity = float2(8, 0) }, Circle { radius = 0.3, bounce = 0.4 });
    }
}

singleton Floor { bool met; }

event(PlayerJoined joined) Look(mut Floor floor, Physics physics)
{
    floor.met = physics.Raycast(float2(0, 20), float2(0, -20), out RayHit _);
}
` },
    c: { "game.purr": `scene Main { }

singleton Tally { int total; float swung; }

extern int c_add(int a, int b);

const List<float> Waves = Made();

List<float> Made()
{
    mut List<float> waves = [];
    mut float at = 0.1;
    for (int i = 0; i < 200; i++)
    {
        at = Math.Sin(at * 1.7 + i) + Math.Sqrt(Math.Abs(at)) * 0.3;
        waves.Add(at);
    }
    return waves;
}

system Count(mut Tally tally)
{
    tally.total = c_add(tally.total, 3);
    tally.swung += Waves[tally.total % 200];
}

event(PlayerJoined joined) More(mut Tally tally)
{
    tally.total = c_add(tally.total, 100);
}
`, "add.c": `int c_add(const int a, const int b)
{
    return a + b;
}
` },
};

const root = mkdtempSync(join(tmpdir(), "purr-package-modes-"));

// The installation given, and a copy of it that differs in one thing: one of them has the engine and the physics
// compiled, as a release does, and the other compiles them in the game
async function installations() {
    const given = dirname(dirname(purr)), copy = join(root, "installation");
    for (const name of readdirSync(given).filter(name => name !== "wasi" && name !== "web")) cpSync(join(given, name), join(copy, name), { recursive: true });
    const copied = join(copy, "bin", `purr${exe}`), libraries = join(copy, "lib", "editor");
    if (existsSync(libraries)) {
        rmSync(libraries, { recursive: true });
        return { debug: copied, release: purr, shipped: purr };
    }
    const clang = /^clang:\s+(.+?)\s*$/m.exec((await run(purr, ["version"], root)).said)?.[1];
    const ar = [process.env.LLVM_ROOT && join(process.env.LLVM_ROOT, "bin"), clang && dirname(clang)].filter(Boolean)
        .map(folder => join(folder, `llvm-ar${exe}`)).find(path => existsSync(path));
    check(ar, "no llvm-ar to make the libraries of a release with; set LLVM_ROOT");
    const work = join(root, "libraries");
    mkdirSync(work);
    const made = await run(copied, ["--precompile-editor", ar], work);
    check(made.code === 0, `the libraries of a release weren't made:\n${made.said}`);
    mkdirSync(dirname(libraries), { recursive: true });
    renameSync(join(work, "editor"), libraries);
    return { debug: purr, release: purr, shipped: copied };
}

try {
    const installed = await installations();
    for (const [name, files] of Object.entries(games)) {
        const game = join(root, name);
        const builds = {};
        for (const mode of ["debug", "release", "shipped"]) {
            const from = mode === "shipped" ? join(root, mode, name) : game;
            mkdirSync(from, { recursive: true });
            for (const [file, text] of Object.entries(files)) writeFileSync(join(from, file), text);
            const output = join(root, `${name}-${mode}${exe}`);
            const built = await run(installed[mode], ["build", from, "-o", output, ...(mode === "release" ? ["--release"] : [])], from);
            check(built.code === 0, `${name} ${mode} didn't build:\n${built.said}`);
            const own = existsSync(join(from, ".purr", mode === "release" ? "native-release" : "native-debug", "engine"));
            check(own === (mode !== "shipped"), `${name} ${mode}: the engine was ${own ? "" : "not "}compiled in the game`);
            builds[mode] = { output, simulation: readFileSync(`${output}.simulation`, "utf8").trim() };
        }
        const made = join(game, ".purr", "native-debug", "gen");
        const starts = readdirSync(made).some((f) => f.endsWith(".c") && readFileSync(join(made, f), "utf8").includes(".pure_start = true"));
        check(starts === (name !== "c"), `${name}: who joins ${starts ? "may" : "may not"} start the match itself`);
        check(builds.debug.simulation === builds.release.simulation,
            `${name}: a debug build and a release have one simulation identity: ${builds.debug.simulation} and ${builds.release.simulation}`);
        check(builds.debug.simulation === builds.shipped.simulation,
            `${name}: builds with an engine of their own and with purr's have one simulation identity: ${builds.debug.simulation} and ${builds.shipped.simulation}`);
        // Each build records a match of 240 frames, and the other replays it: the same world, by its hash, every tick
        for (const [recorder, replayer] of [["debug", "release"], ["release", "debug"], ["debug", "shipped"], ["shipped", "debug"]]) {
            const recording = join(root, `${name}-${recorder}.recording`);
            const recorded = await run(builds[recorder].output, ["--frames", "240", "--record-match", recording], game);
            check(recorded.code === 0 && existsSync(recording), `${name} ${recorder} didn't record its match:\n${recorded.said}`);
            const replayed = await run(builds[replayer].output, ["--replay-match", recording], game);
            const same = replayed.said.match(/SAME: (\d+) ticks/);
            check(replayed.code === 0 && same && Number(same[1]) >= 100,
                `${name}: the ${replayer} build replays the ${recorder} build's match with the same world every tick:\n${replayed.said}`);
            console.log(`${name}: the ${replayer} build replays the ${recorder} build's ${same[1]} ticks, the same every tick`);
        }
        console.log(`${name}: debug and release are one simulation, ${builds.debug.simulation}`);
    }
    console.log("package modes: passed");
} finally {
    if (keep) console.log(`kept ${root}`);
    else rmSync(root, { recursive: true, force: true, maxRetries: 5, retryDelay: 100 });
}
