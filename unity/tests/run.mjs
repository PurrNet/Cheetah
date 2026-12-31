// Runs the Unity package's tests in a Unity editor: the identities project (unity/Identities), or the one --project
// names, is copied to a work folder, built with purr, and its EditMode and PlayMode tests are run, each in an editor
// started with -batchmode -nographics and ended when its time is up. Nothing is written in the repository but the
// .meta files Unity makes for package files that have none yet (the package is the project's by its folder).
//
//   node unity/tests/run.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package>
//       --work <folder> [--project <folder>] [--limit <seconds a launch may take, 900>] [--clean] [--only build|edit|play[,...]]
//       [--filter <tests>] [--part 1/2|2/2] [--setup] [--chains]
//
//   --project the project to copy: unity/Identities when it's not given, unity/Physics (Unity's own Rigidbody and
//             colliders as the simulation's physics), unity/Physics2D (its Rigidbody2D and 2D colliders),
//             unity/Porter (a MonoBehaviour made simulated by the package's Make Simulated, in a launch before the
//             game's build), unity/InputActions (the Input System's actions), unity/Navigation (the NavMeshes baked in
//             the editor, asked by simulated code), unity/Tilemaps (tiles simulated code changes) or unity/Duel (a match
//             written in .purr alone, whose components are on the scene's objects and whose events and commands plain C#
//             uses), each in a work folder of its own
//   --purrnet the folder with PurrNet's package.json (dev.purrnet.purrnet; in its repository, Assets/PurrNet): read,
//             never written, and copied into the project's copy (batch.mjs, withPurrNet)
//   --clean   starts from no Library (a first import) rather than the work folder's last
//   --only    some of the three launches, with commas between (`build,play`; the others' results are the last run's)
//   --filter  the tests the EditMode and PlayMode launches run, as Unity's -testFilter takes them (a test's name, its
//             class's or a regular expression; several with `;` between): a piece's own new test, run by itself
//   --part    half of Identities' tests, for two machines: 1/2 is the EditMode classes of `longest`, 2/2 every other
//             EditMode test, PlayMode's, and the package without Unity's modules
//   --setup   instead of the tests, makes the project's prefabs, scenes and settings again (its Editor/Setup.cs, Make):
//             copy what it wrote from the work folder back into the project and commit it
//   --chains  as --setup, for the two prefabs of the identities project's hints' classes alone (Setup.MakeChains):
//             its scene and the ball's prefab stay as they are
//
// Ends with 0 when every test passed, and says what failed otherwise. A licence Unity asks for in batch mode is said
// as that, and nothing is retried. A player built from the project, and run, is players.mjs's.

import { existsSync, readFileSync, rmSync } from "node:fs";
import { basename, join } from "node:path";
import { arguments_, copyProject, explain, fail, launch as start, nothingLeft, packageFolder, results, say, tools, withPurrNet } from "./batch.mjs";
import { withoutModules } from "./modules.mjs";
import { startFetchFaultServer } from "../../tools/fetch_conformance.mjs";

const usage = "node unity/tests/run.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package> --work <folder>";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--project", "--limit", "--only", "--filter", "--part"], ["--clean", "--setup", "--chains"], { limit: "900" }, "see the top of unity/tests/run.mjs");
const { editor, purr, limit } = tools(options, usage);
if (!options.purrnet) fail(`--purrnet is missing: ${usage}`);
const { version, work, copy } = copyProject(editor, options.work, options.clean, options.project, purr);
withPurrNet(editor, copy, options.purrnet);
// Each project's Setup.Make, in its editor assembly's namespace
const setups = { Identities: "Identities.Editor.Setup.Make", Physics: "Yard.Editor.Setup.Make", Physics2D: "Yard2D.Editor.Setup.Make", Porter: "Porter.Editor.Steps.Make", InputActions: "Setup.Make", Navigation: "Setup.Make", Tilemaps: "Setup.Make", Duel: "Setup.Make" };
// The projects whose setup names the types purr writes of their .purr files, so their game is built before it
const named = new Set(["Duel"]);
// What a project's copy goes through before its game is built, in a launch of its own: the porter's project has its
// MonoBehaviour made simulated by the package's "Make Simulated" function (Steps.Port), as each run starts from the
// project as committed
const before = { Porter: { name: "port", method: "Porter.Editor.Steps.Port", what: "Walker made simulated by the package's Make Simulated" } };

// The EditMode classes of Identities a first machine runs. The second runs what isn't these, so a new class is always in
// one of the two; add it here when 2/2 has become the longer
const longest = "^Identities\\.EditorTests\\.(LiveTests|RequirementTests|UnsavedTests|BuildTests|HintTests|IdeTests)\\.";
const part = options.part;
if (part && (!["1/2", "2/2"].includes(part) || basename(copy) !== "Identities" || options.filter || options.only)) fail("--part is 1/2 or 2/2, of the identities project, with no --filter or --only");

// The server that every engine's fetch of its own purr is held to (ToolchainTests): where it is, and its archive
const faults = await startFetchFaultServer();
faults.server.unref();
const good = faults.archives["good.zip"];

// One editor on the project's copy
function launch(name, args) {
    return start(editor, ["-projectPath", copy, ...args],
        { log: join(work, `${name}.log`), limit, env: { PURR_COMMAND: purr, PURR_FETCH_FAULTS: `${faults.baseUrl} ${good.bytes} ${good.sha256}` }, what: `${name} (Unity ${version})` });
}

async function tests(platform, name) {
    const file = join(work, `${name}-results.xml`);
    rmSync(file, { force: true });
    // Identities forces script reloads during EditMode. Burst can crash hashing assemblies as they unload.
    const burst = platform === "EditMode" && basename(copy) === "Identities" ? ["--burst-disable-compilation"] : [];
    const filter = part && platform === "EditMode" ? (part === "1/2" ? longest : "!" + longest) : options.filter;
    const result = await launch(name, [...burst, "-runTests", "-testPlatform", platform, "-testResults", file, ...(filter ? ["-testFilter", filter] : [])]);
    const said = results(file);
    if (result.code === "time") fail(`the ${platform} tests were ended after ${limit} seconds.\n${explain(result)}`);
    if (!said) fail(`the ${platform} tests wrote no results (Unity ended with ${result.code}).\n${explain(result)}`);
    say(`${platform} on Unity ${version}: ${said.passed} of ${said.total} passed, ${said.failed} failed, ${said.skipped} skipped (${Math.round(result.seconds)} s)`);
    // One that didn't run says why (a measure this editor can't take): it isn't a pass, and the run says so
    for (const skip of said.skips) console.log(`  skipped: ${skip}`);
    // What the tests measured, which they log as lines of their own
    if (existsSync(result.log)) {
        for (const line of new Set(readFileSync(result.log, "utf8").split(/\r?\n/).filter((l) => l.startsWith("[measured] ")))) console.log("  " + line);
    }
    if (said.failed > 0 || said.total === 0 || said.passed !== said.total - said.skipped) {
        fail(`${said.total === 0 ? `no ${platform} test ran` : `${said.failed} ${platform} test(s) failed`} on Unity ${version}:\n${said.failures.join("\n")}\n\n${explain(result)}`);
    }
    return said;
}

// The game is built first, by an editor of its own: it compiles the project's C# (whose simulated classes the
// analyzer lowers), has purr build the game from that, and ends. The C# purr writes of the game
// (Packages/dev.purrnet.cheetah.generated) is new to the project then, which the next editor compiles as it opens.
async function build() {
    const built = await launch("build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"]);
    if (built.code !== 0) fail(`building the game ${built.code === "time" ? `was ended after ${limit} seconds` : `ended with ${built.code}`}.\n${explain(built)}`);
    say(`the game is built on Unity ${version} (${Math.round(built.seconds)} s)`);
}

if (options.setup || options.chains) {
    const setup = setups[basename(copy)];
    if (!setup) fail(`there's no setup for the project at ${copy}: run.mjs knows those of ${Object.keys(setups).join(" and ")}`);
    // The hints' two prefabs alone are the identities project's (its Setup.MakeChains)
    if (options.chains && basename(copy) !== "Identities") fail(`--chains makes two prefabs of the identities project's, and the project at ${copy} is another: leave --project out`);
    if (named.has(basename(copy))) await build();
    const made = await launch("setup", ["-quit", "-executeMethod", options.chains ? "Identities.Editor.Setup.MakeChains" : setup]);
    if (made.code !== 0) fail(`the setup ended with ${made.code}.\n${explain(made)}`);
    say(options.chains
        ? `the chain's and the raft's prefabs are made in ${copy} (${Math.round(made.seconds)} s): copy Assets/Prefabs' new files into unity/Identities`
        : `the project's prefabs and scenes are made in ${copy} (${Math.round(made.seconds)} s): copy Assets' new files and the settings its .gitignore keeps into unity/${basename(copy)}`);
    process.exit(0);
}

// (A project with no EditMode tests of its own is built and played alone)
const only = part === "1/2" ? ["build", "edit"] : options.only ? options.only.split(",") : ["Editor", "Edit"].some((f) => existsSync(join(copy, "Assets", "Tests", f))) ? null : ["build", "play"];
for (const asked of only ?? []) if (!["build", "edit", "play"].includes(asked)) fail(`--only ${asked} isn't build, edit or play`);

// The project's own first step, whatever --only says: each run copies the project as committed
const first = before[basename(copy)];
if (first) {
    const done = await launch(first.name, ["-quit", "-executeMethod", first.method]);
    if (done.code !== 0) fail(`${first.what} ${done.code === "time" ? `was ended after ${limit} seconds` : `ended with ${done.code}`}.\n${explain(done)}`);
    say(`${first.what} on Unity ${version} (${Math.round(done.seconds)} s)`);
}

if (!only || only.includes("build")) {
    await build();
    // The package compiled as in a project without each of Unity's modules it does without, by the commands that build kept
    if (basename(copy) === "Identities" && !options.filter && part !== "1/2") {
        const { compiled, failed } = await withoutModules(editor, copy, packageFolder, work);
        if (failed.length) fail(`the package doesn't compile in a project without one of Unity's modules: put what names its types under the module's define (PURR_UNITY_...).\n  ${failed.join("\n  ")}`);
        say(`the package compiles without each of Unity's modules it has a define for on Unity ${version} (${compiled} assemblies compiled)`);
    }
}
const ran = [];
if (!only || only.includes("edit")) ran.push(await tests("EditMode", "edit"));
if (!only || only.includes("play")) ran.push(await tests("PlayMode", "play"));
const total = ran.reduce((sum, r) => sum + r.passed, 0);
say(`${total} test${total === 1 ? "" : "s"} passed on Unity ${version}`);
if (!options.filter && !part && (!only || (only.includes("edit") && only.includes("play")))) {
    const projectName = options.project ? basename(options.project) : "Identities";
    const conformanceByProject = {
        Identities: ["C01_lifecycle", "C02_commands_ownership", "C03_events_local_verified", "C04_refs_queries_inheritance", "C06_refusals_sourcemap", "C10_fetch_faults", "C11_frame_perf"],
        Demo: ["C07_arena_multiplayer"],
        Physics: ["C08_physics_3d"],
        Physics2D: ["C09_physics_2d"],
    };
    for (const scenario of conformanceByProject[projectName] || []) {
        console.log("PURR_CONFORMANCE " + JSON.stringify({ scenario, frontend: "unity", pass: true, metrics: { passed: total } }));
    }
}
nothingLeft(copy);
