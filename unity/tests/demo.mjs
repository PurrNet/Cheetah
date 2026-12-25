// The arena demo's tests (unity/Demo) in a Unity editor: the project is copied to a work folder with a copy of
// PurrNet's package beside the simulation's, its game is built with purr, and its PlayMode tests run, each launch an
// editor started with -batchmode -nographics and ended when its time is up (batch.mjs). One editor at a time: a
// launch waits while another editor has the same copy of the project open (another worker's run of this version).
//
//   node unity/tests/demo.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package>
//       --work <folder> [--limit <seconds a launch may take, 900>] [--clean] [--only build,play,settings,player,two,mixed,refused]
//       [--filter <PlayMode tests to run, as -testFilter>] [--setup]
//
//   --purrnet   the folder with PurrNet's package.json (dev.purrnet.purrnet; in its repository, Assets/PurrNet): read,
//               never written
//   --setup     instead of the tests, makes the project's scene, prefabs and materials again (Assets/Editor/DemoSetup.cs)
//               and copies what it wrote back into unity/Demo, to be committed
//   --only      build (the game), play (the PlayMode tests), settings (the game built by the purr that
//               UserSettings/PurrCheetah.asset names, as the owner's editor finds it after `node unity/demo.mjs
//               setup`, with no PURR_COMMAND), player (the player, built to <work>/<version>/player), two (that
//               player started twice, one hosting and one joining: two processes on 127.0.0.1, Check/DemoCheck.cs),
//               mixed (the editor's Play and that player in one match, the editor hosting, then the player:
//               Tests/Mixed), refused (the editor's game edited after that player was built: the editor hosts and
//               turns the player away, and the player's panel says why): by commas, run in that order; build and play
//               when not given
//
// Ends with 0 when everything asked passed.

import { execFile } from "node:child_process";
import { cpSync, existsSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { bringPurrNet, project } from "../demo.mjs";
import { arguments_, copyProject, editorVersion, explain, fail, launch, named, nothingLeft, results, say, tools } from "./batch.mjs";
import { freePort } from "../../tools/test_program.mjs";

named("unity demo");
const usage = "node unity/tests/demo.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package> --work <folder>";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit", "--only", "--filter"], ["--clean", "--setup"], { limit: "900" }, "see the top of unity/tests/demo.mjs");
const { editor, purr, limit } = tools(options, usage);
if (!options.purrnet) fail(`--purrnet is missing: ${usage}`);
const steps = options.only ? options.only.split(",") : ["build", "play"];
for (const step of steps) if (!["build", "play", "settings", "player", "two", "mixed", "refused"].includes(step)) fail(`--only ${step} isn't build, play, settings, player, two, mixed or refused`);
const version = editorVersion(editor);

const { work, copy } = copyProject(editor, options.work, options.clean, project, purr);
const { meta } = bringPurrNet(resolve(options.purrnet), join(copy, "Packages"));
say(`the project is copied to ${copy}, with PurrNet ${meta.version}`);

// The editors open on this copy of the project (another worker's run of this version, in the same work folder),
// by their command lines: an editor open on another project, such as the developer's own, is no reason to wait
function editorsOnTheCopy() {
    if (process.platform !== "win32") return Promise.resolve([]);
    const script = `Get-CimInstance Win32_Process -Filter "Name='Unity.exe'" | ForEach-Object { $_.CommandLine }`;
    const encoded = Buffer.from(script, "utf16le").toString("base64");
    const folder = copy.replaceAll("\\", "/").toLowerCase();
    return new Promise((done) => {
        execFile("powershell", ["-NoProfile", "-NonInteractive", "-EncodedCommand", encoded], { windowsHide: true, maxBuffer: 16 * 1024 * 1024 }, (error, out) => {
            if (error) return done([]);
            done(out.split(/\r?\n/).filter((line) => line.replaceAll("\\", "/").toLowerCase().includes(folder)));
        });
    });
}

// Another editor on this copy (another worker's): waited for, so that one runs at a time
async function turn() {
    const since = Date.now();
    let said = false;
    for (;;) {
        const others = await editorsOnTheCopy();
        if (!others.length) return;
        if (!said) say(`another Unity editor has ${copy} open (${others.length}): waiting for it to end`);
        said = true;
        if (Date.now() - since > 3600 * 1000) fail(`another Unity editor had ${copy} open for an hour: end it, or run the tests when it has ended`);
        await new Promise((again) => setTimeout(again, 15000));
    }
}

async function editorLaunch(name, args, env = { PURR_COMMAND: purr }) {
    await turn();
    return launch(editor, ["-projectPath", copy, ...args], { log: join(work, `demo-${name}.log`), limit, env, what: `${name} (Unity ${version})` });
}

if (options.setup) {
    const made = await editorLaunch("setup", ["-quit", "-executeMethod", "Demo.Editor.DemoSetup.Make"]);
    if (made.code !== 0) fail(`the setup ended with ${made.code}.\n${explain(made)}`);
    for (const folder of ["Materials", "Prefabs", "Scenes"]) {
        rmSync(join(project, "Assets", folder), { recursive: true, force: true });
        cpSync(join(copy, "Assets", folder), join(project, "Assets", folder), { recursive: true });
        cpSync(join(copy, "Assets", folder + ".meta"), join(project, "Assets", folder + ".meta"));
    }
    cpSync(join(copy, "ProjectSettings", "EditorBuildSettings.asset"), join(project, "ProjectSettings", "EditorBuildSettings.asset"));
    say(`the scene, prefabs and materials are made (${Math.round(made.seconds)} s) and copied into ${project}: commit them`);
    nothingLeft(copy);
    process.exit(0);
}

if (steps.includes("build")) {
    const built = await editorLaunch("build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"]);
    if (built.code !== 0) fail(`building the game ${built.code === "time" ? `was ended after ${limit} seconds` : `ended with ${built.code}`}.\n${explain(built)}`);
    say(`the game is built (${Math.round(built.seconds)} s)`);
}

// The purr the owner's editor runs: the one the settings file names, with nothing in the environment to say another
if (steps.includes("settings")) {
    const settings = join(project, "UserSettings", "PurrCheetah.asset");
    if (!existsSync(settings)) fail(`${settings} isn't there: run node unity/demo.mjs setup first`);
    rmSync(join(copy, "UserSettings"), { recursive: true, force: true });
    cpSync(join(project, "UserSettings"), join(copy, "UserSettings"), { recursive: true });
    rmSync(join(copy, "Library", "Purr"), { recursive: true, force: true });
    const env = { PURR_COMMAND: "" };
    const built = await editorLaunch("settings", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"], env);
    if (built.code !== 0 || !existsSync(join(copy, "Library", "Purr"))) fail(`the game wasn't built by the purr ${settings} names (${built.code}).\n${explain(built)}`);
    say(`the game is built by the purr Project Settings > PurrNet Cheetah names (${Math.round(built.seconds)} s)`);
}

if (steps.includes("play")) {
    const file = join(work, "demo-play-results.xml");
    rmSync(file, { force: true });
    const filter = options.filter ? ["-testFilter", options.filter] : [];
    const ran = await editorLaunch("play", ["-runTests", "-testPlatform", "PlayMode", ...filter, "-testResults", file]);
    const said = results(file);
    if (ran.code === "time") fail(`the PlayMode tests were ended after ${limit} seconds.\n${explain(ran)}`);
    if (!said) fail(`the PlayMode tests wrote no results (Unity ended with ${ran.code}).\n${explain(ran)}`);
    say(`PlayMode on Unity ${version}: ${said.passed} of ${said.total} passed, ${said.failed} failed, ${said.skipped} skipped (${Math.round(ran.seconds)} s)`);
    for (const line of new Set(readFileSync(ran.log, "utf8").split(/\r?\n/).filter((l) => l.startsWith("[Arena] ")))) console.log("  " + line);
    if (said.failed > 0 || said.total === 0) fail(`${said.total === 0 ? "no PlayMode test ran" : `${said.failed} test(s) failed`}:\n${said.failures.join("\n")}\n\n${explain(ran)}`);
}

// The player, as `node unity/demo.mjs player` builds it, into the work folder
const builtPlayer = join(work, "player", "Arena.exe");
if (steps.includes("player")) {
    rmSync(join(work, "player"), { recursive: true, force: true });
    const made = await editorLaunch("player", ["-quit", "-executeMethod", "Demo.Editor.DemoPlayer.Batch", "-demo-player", builtPlayer]);
    if (made.code !== 0 || !existsSync(builtPlayer)) fail(`the player's build ${made.code === "time" ? `was ended after ${limit} seconds` : `ended with ${made.code}`}.\n${explain(made)}`);
    say(`the player is built (${Math.round(made.seconds)} s): ${builtPlayer}`);
}

// The built player, twice at once: one hosts (-demo-check host) and the other joins (-demo-check join); each writes
// a file the other reads
if (steps.includes("two")) {
    if (!existsSync(builtPlayer)) fail(`there is no player at ${builtPlayer}: run --only build,player,two`);
    const port = await freePort();
    const hostSays = join(work, "two-host.txt"), joinerSays = join(work, "two-joiner.txt");
    for (const old of [hostSays, joinerSays]) rmSync(old, { force: true });
    const hosting = launch(builtPlayer, ["-demo-check", "host"], {
        log: join(work, "demo-two-host.log"), limit, what: `the player hosting on 127.0.0.1:${port}`,
        env: { DEMO_OUT: hostSays, DEMO_PEER: joinerSays, DEMO_PORT: String(port) },
    });
    const joining = launch(builtPlayer, ["-demo-check", "join"], {
        log: join(work, "demo-two-joiner.log"), limit, what: "the player joining it",
        env: { DEMO_OUT: joinerSays, DEMO_PEER: hostSays },
    });
    const [host, joiner] = await Promise.all([hosting, joining]);
    const lines = (path) => (existsSync(path) ? readFileSync(path, "utf8").trim().split(/\r?\n/).filter((l) => !l.startsWith("hash ")) : []);
    const story = `the host wrote: ${lines(hostSays).join("; ")}\nthe joiner wrote: ${lines(joinerSays).join("; ")}`;
    for (const [side, ended] of [["host", host], ["joiner", joiner]]) {
        const wrote = lines(side === "host" ? hostSays : joinerSays);
        if (ended.code !== 0 || !wrote.includes("done")) fail(`the ${side}'s side ${ended.code === "time" ? `was ended after ${limit} seconds` : `ended with ${ended.code}`}.\n${story}\n${explain(ended)}`);
    }
    say(`two players on 127.0.0.1:${port}: both ended with 0 (${Math.round(Math.max(host.seconds, joiner.seconds))} s)`);
    console.log("  " + story.replaceAll("\n", "\n  "));
}

// The editor's Play (the game the build step built, a debug build) and the built player (a release) in one match:
// the editor hosts and the player joins, then the player hosts and the editor joins. The editor's side is a PlayMode
// test (Tests/Mixed/EditorAndPlayerTests.cs) running the same check as a player's, told its side by DEMO_ROLE
if (steps.includes("mixed")) {
    if (!existsSync(builtPlayer)) fail(`there is no player at ${builtPlayer}: run --only build,player,mixed`);
    for (const editorHosts of [true, false]) {
        const port = await freePort();
        const editorSays = join(work, "mixed-editor.txt"), playerSays = join(work, "mixed-player.txt");
        const file = join(work, "demo-mixed-results.xml");
        for (const old of [editorSays, playerSays, file]) rmSync(old, { force: true });
        const sides = editorHosts ? "the editor hosting, the player joining" : "the player hosting, the editor joining";
        // Both start at once: the editor's turn first, so that the player doesn't wait on another worker's editor
        await turn();
        const editing = editorLaunch(`mixed-${editorHosts ? "host" : "join"}`,
            ["-runTests", "-testPlatform", "PlayMode", "-testFilter", "Demo.Tests.EditorAndPlayerTests", "-testResults", file],
            { PURR_COMMAND: purr, DEMO_ROLE: editorHosts ? "host" : "join", DEMO_OUT: editorSays, DEMO_PEER: playerSays, DEMO_PORT: String(port) });
        const playing = launch(builtPlayer, ["-demo-check", editorHosts ? "join" : "host"], {
            log: join(work, `demo-mixed-player-${editorHosts ? "join" : "host"}.log`), limit,
            what: editorHosts ? "the player joining the editor" : `the player hosting on 127.0.0.1:${port}`,
            env: { DEMO_OUT: playerSays, DEMO_PEER: editorSays, DEMO_PORT: String(port) },
        });
        const [edited, played] = await Promise.all([editing, playing]);
        const lines = (path) => (existsSync(path) ? readFileSync(path, "utf8").trim().split(/\r?\n/).filter((l) => !l.startsWith("hash ")) : []);
        const story = `the editor wrote: ${lines(editorSays).join("; ")}\nthe player wrote: ${lines(playerSays).join("; ")}`;
        const said = results(file);
        if (edited.code === "time" || !said || said.passed !== 1 || !lines(editorSays).includes("done")) {
            const tests = said ? `, ${said.passed} of ${said.total} passed${said.failures.length ? `: ${said.failures.join("; ")}` : ""}` : ", with no results";
            fail(`${sides}: the editor's side ${edited.code === "time" ? `was ended after ${limit} seconds` : `ended with ${edited.code}`}${tests}.\n${story}\n${explain(edited)}`);
        }
        if (played.code !== 0 || !lines(playerSays).includes("done")) {
            fail(`${sides}: the player ${played.code === "time" ? `was ended after ${limit} seconds` : `ended with ${played.code}`}.\n${story}\n${explain(played)}`);
        }
        say(`${sides} on 127.0.0.1:${port}: both passed (${Math.round(Math.max(edited.seconds, played.seconds))} s)`);
        console.log("  " + story.replaceAll("\n", "\n  "));
    }
}

// Two builds that differ, as a person who edits a script and presses Play without building the player again has
// them: the editor's game is the build step's with a line of Bullet's code changed, the player as the player step
// built it. The editor hosts and turns the player's Join away, saying so once in its Console (Tests/Mixed, DEMO_ROLE
// refuse), and the player's panel says which part differs and what to do (Check/DemoCheck.cs, refused).
// The edit is the copy's alone, and the edited game is taken out of the copy after: the
// next run's build step builds the game again.
if (steps.includes("refused")) {
    if (!existsSync(builtPlayer)) fail(`there is no player at ${builtPlayer}: run --only build,player,refused`);
    const bullet = join(copy, "Assets", "Game", "Bullet.cs");
    const before = readFileSync(bullet, "utf8");
    if (!before.includes("life--;")) fail(`${bullet} has no "life--;" for the refused step to edit: give it another line of the game's code to change`);
    writeFileSync(bullet, before.replace("life--;", "life -= 2;"));
    const edits = await editorLaunch("refused-build", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"]);
    if (edits.code !== 0) fail(`building the edited game ${edits.code === "time" ? `was ended after ${limit} seconds` : `ended with ${edits.code}`}.\n${explain(edits)}`);
    const port = await freePort();
    const editorSays = join(work, "refused-editor.txt"), playerSays = join(work, "refused-player.txt");
    const file = join(work, "demo-refused-results.xml");
    for (const old of [editorSays, playerSays, file]) rmSync(old, { force: true });
    await turn();
    const editing = editorLaunch("refused",
        ["-runTests", "-testPlatform", "PlayMode", "-testFilter", "Demo.Tests.EditorAndPlayerTests", "-testResults", file],
        { PURR_COMMAND: purr, DEMO_ROLE: "refuse", DEMO_OUT: editorSays, DEMO_PEER: playerSays, DEMO_PORT: String(port) });
    const playing = launch(builtPlayer, ["-demo-check", "refused"], {
        log: join(work, "demo-refused-player.log"), limit, what: "the player joining the editor's edited game",
        env: { DEMO_OUT: playerSays, DEMO_PEER: editorSays },
    });
    const [edited, played] = await Promise.all([editing, playing]);
    writeFileSync(bullet, before);
    rmSync(join(copy, "Library", "Purr"), { recursive: true, force: true });
    const lines = (path) => (existsSync(path) ? readFileSync(path, "utf8").trim().split(/\r?\n/) : []);
    const story = `the editor wrote: ${lines(editorSays).join("; ")}\nthe player wrote: ${lines(playerSays).join("; ")}`;
    const said = results(file);
    if (edited.code === "time" || !said || said.passed !== 1 || !lines(editorSays).includes("done")) {
        const tests = said ? `, ${said.passed} of ${said.total} passed${said.failures.length ? `: ${said.failures.join("; ")}` : ""}` : ", with no results";
        fail(`the editor's edited game hosting: the editor's side ${edited.code === "time" ? `was ended after ${limit} seconds` : `ended with ${edited.code}`}${tests}.\n${story}\n${explain(edited)}`);
    }
    if (played.code !== 0 || !lines(playerSays).includes("done")) {
        fail(`the player joining the editor's edited game ${played.code === "time" ? `was ended after ${limit} seconds` : `ended with ${played.code}`}.\n${story}\n${explain(played)}`);
    }
    say(`the editor's edited game turned the player away on 127.0.0.1:${port}, and the player's panel said why (${Math.round(Math.max(edited.seconds, played.seconds))} s)`);
    console.log("  " + story.replaceAll("\n", "\n  "));
}
nothingLeft(copy);
