// The package's Arena sample (Samples~/Arena) in a Unity editor, as a project that imported it has it: a project is
// made in a work folder from unity/tests/samples/project, PurrNet's package and the sample copied to where the Package
// Manager imports it (Assets/Samples/PurrNet Cheetah/<version>/Arena); the tests' scene is made from the sample's,
// the game is built with purr, and the PlayMode tests play it (moving into a wall, shooting, three hits scoring a
// point). Each launch is an editor started with -batchmode -nographics and ended when its time is up (batch.mjs).
//
//   node unity/tests/samples.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package>
//       --work <folder> [--limit <seconds a launch may take, 900>] [--clean] [--filter <PlayMode tests>] [--setup]
//
//   --purrnet  the folder with PurrNet's package.json (dev.purrnet.purrnet; in its repository, Assets/PurrNet): read,
//              never written
//   --setup    instead of the tests, makes the sample's scene, prefabs and materials again
//              (project/Assets/Editor/MakeArena.cs) and copies them back into Samples~/Arena, to be committed: run it
//              on the oldest editor the package says it works in, as a newer one's scene may not open there
//
// Ends with 0 when everything asked passed.

import { cpSync, existsSync, readdirSync, rmSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { arguments_, copyProject, editorVersion, explain, fail, launch, named, nothingLeft, results, say, tools, withPurrNet } from "./batch.mjs";

named("unity samples");
const here = dirname(fileURLToPath(import.meta.url));
const repository = dirname(dirname(here));
const sample = join(repository, "unity", "dev.purrnet.cheetah", "Samples~", "Arena");
const usage = "node unity/tests/samples.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package> --work <folder>";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit", "--filter"], ["--clean", "--setup"], { limit: "900" }, "see the top of unity/tests/samples.mjs");
const { editor, purr, limit } = tools(options, usage);
const version = editorVersion(editor);

const { work, copy } = copyProject(editor, options.work, options.clean, join(here, "samples", "project"), purr);
const purrnet = withPurrNet(editor, copy, options.purrnet);
// Where the Package Manager imports it (MakeArena.Dir), with a space in the path as there
const imported = join(copy, "Assets", "Samples", "PurrNet Cheetah", "0.0.0", "Arena");
cpSync(sample, imported, { recursive: true });
say(`the project is copied to ${copy}, with PurrNet ${purrnet.version} and the Arena sample`);

async function editorLaunch(name, args) {
    return launch(editor, ["-projectPath", copy, ...args], { log: join(work, `samples-${name}.log`), limit, env: { PURR_COMMAND: purr }, what: `${name} (Unity ${version})` });
}

async function exec(name, method) {
    const ran = await editorLaunch(name, ["-quit", "-executeMethod", method]);
    if (ran.code !== 0) fail(`${method} ${ran.code === "time" ? `was ended after ${limit} seconds` : `ended with ${ran.code}`}.\n${explain(ran)}`);
    return ran;
}

if (options.setup) {
    const made = await exec("setup", "MakeArena.Make");
    // What Make writes, and nothing else: the scripts are the package's as they are
    const ours = (file) => /\.(unity|prefab|mat)(\.meta)?$/.test(file);
    for (const file of readdirSync(sample)) if (ours(file)) rmSync(join(sample, file));
    for (const file of readdirSync(imported)) if (ours(file)) cpSync(join(imported, file), join(sample, file));
    say(`the sample's scene, prefabs and materials are made (${Math.round(made.seconds)} s) and copied into ${sample}: commit them`);
    nothingLeft(copy);
    process.exit(0);
}

await exec("scenes", "MakeArena.TestScenes");
const built = await editorLaunch("build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"]);
if (built.code !== 0) fail(`building the game ${built.code === "time" ? `was ended after ${limit} seconds` : `ended with ${built.code}`}.\n${explain(built)}`);
say(`the game is built (${Math.round(built.seconds)} s)`);

const file = join(work, "samples-play-results.xml");
rmSync(file, { force: true });
const filter = options.filter ? ["-testFilter", options.filter] : [];
const ran = await editorLaunch("play", ["-runTests", "-testPlatform", "PlayMode", ...filter, "-testResults", file]);
const said = existsSync(file) ? results(file) : null;
if (ran.code === "time") fail(`the PlayMode tests were ended after ${limit} seconds.\n${explain(ran)}`);
if (!said) fail(`the PlayMode tests wrote no results (Unity ended with ${ran.code}).\n${explain(ran)}`);
say(`PlayMode on Unity ${version}: ${said.passed} of ${said.total} passed, ${said.failed} failed, ${said.skipped} skipped (${Math.round(ran.seconds)} s)`);
if (said.failed > 0 || said.total === 0) fail(`${said.total === 0 ? "no PlayMode test ran" : `${said.failed} test(s) failed`}:\n${said.failures.join("\n")}\n\n${explain(ran)}`);
nothingLeft(copy);
