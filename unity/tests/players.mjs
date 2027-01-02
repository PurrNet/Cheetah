// A player built from the identities project plays the editor's match: the project (unity/Identities) is copied to a
// work folder as run.mjs copies it, an editor in batch mode builds its player with nothing placed by hand (the
// package's build processor does it: Editor/PurrPlayerBuild.cs), and the player is run, also in batch mode with no
// graphics and under a time limit. The editor's Play and the player each play the same match tick by tick with the
// same commands at the same ticks and write it down (Assets/Record/MatchRecord.cs): each tick's world hash, where
// Unity has each entity's GameObject, and what plain C# reads of its simulated classes. The two files are compared
// from the first tick both have, and every line is the same or the test says the first that isn't.
//
//   node unity/tests/players.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package>
//       --work <folder>
//       [--target windows|linux|webgl|android|ios, windows] [--backend mono|il2cpp|coreclr, mono]
//       [--limit <seconds an editor launch may take, 1800>] [--clean] [--only <steps, by commas>]
//       [--browser <Chrome or Edge>]
//       --only game,build,crowd for the separate Windows crowd benchmark, then --only crowd to repeat in reverse order.
//       --only game,build,scenes for the scenes every engine is measured by (Assets/Record/SceneRecord.cs), in the same
//       player; then --only scenes [--against <another build's Identities.exe>] [--rounds <5>] plays the two in turn and
//       prints each scene's median of each one's rounds, side by side.
//
//   windows   built, run and compared; then built again with nothing changed, for what the game adds to a build
//             then; then run with its game's library gone, with another purr's, with the host gone, and with a host
//             another purr built, each of which the player says in words. Unity 6000's players are Mono's or
//             IL2CPP's, Unity 7000's CoreCLR's.
//   linux     built by any system's editor that has Linux Build Support, run on Linux or, elsewhere, in a container of
//             Ubuntu 22.04, the oldest Unity 6000.3's own player starts on (tools/on_linux.mjs), and compared: so a Windows editor's match and a
//             Linux player's have the same world hash. Then built again and run with its game's library gone, as above
//   webgl     built, and what the page needs of the game is checked to be in it; then, where there is a Chrome or
//             an Edge (--browser, PURR_BROWSER, or where they install), served to it headless and muted by the
//             repository's runner of served web tests (cmake/run_web_served_test.mjs), and compared
//   android   built, and the game's library is checked to be in the APK for the CPU built (not run here). purr needs
//             an NDK for it (ANDROID_NDK_HOME's, or else Unity's own) and its installation the Android platform layer
//   ios       the Xcode project is written, which any system's editor does, and what a Mac then compiles is checked
//             to be in it: the game's sources as a target of their own with their flags, and its pack (not compiled
//             or run here: that is Xcode's, on a Mac)
//
//   --only    of game (the editor's build of the game), editor (the editor's record), build, run, again, broken, kept
//
//             kept, of a Windows or a Linux player: one built with a menu scene first in the list and three scenes more
//             leaves a match that went on to the second of them and comes back to it, and what the match kept out of
//             the first is there, and so for the third (Assets/Record/KeptRecord.cs)
//             menu, asked for alone, of a Windows or a WebGL player: one built with a menu scene first in the list
//             plays the level the menu loads, twice (Assets/Record/MenuRecord.cs)
//             and dev, asked for alone, of a Windows or a Linux player whose scripts are .NET's (Mono's or CoreCLR's): it
//             is built as a development build beside the release one, and what is [Dev] (Bell.cs's cheats) is in the
//             first's game and scripts and in neither of the second's, which were built from the same C# (neither is
//             run). On Unity 7 the first is the Debug Managed Code Variant's, and the second has Development Build ticked
//
// Managed code is stripped at Unity's highest level in every player built here. One build at a time: an IL2CPP or a
// WebGL build takes the whole machine.

import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { basename, dirname, join } from "node:path";
import { arguments_, copyProject, explain, fail, gone, launch, named, needsModule, nothingLeft, repository, results, say, tail, tools, withPurrNet } from "./batch.mjs";
import { noLinux, runOnLinux } from "../../tools/on_linux.mjs";

named("unity players");
const usage = "node unity/tests/players.mjs --editor <Unity executable> --purr <purr command> --purrnet <PurrNet's package> --work <folder> [--target windows|linux|webgl|android|ios] [--backend mono|il2cpp|coreclr]";
const options = arguments_(["--editor", "--purr", "--purrnet", "--work", "--limit", "--only", "--target", "--backend", "--browser", "--against", "--rounds"], ["--clean"],
    { limit: "1800", target: "windows", backend: "mono", rounds: "5" }, "see the top of unity/tests/players.mjs");
const { editor, purr, limit } = tools(options, usage);
const target = options.target, desktop = target === "windows" || target === "linux", backend = desktop ? options.backend : "il2cpp";
if (!["windows", "linux", "webgl", "android", "ios"].includes(target)) fail(`--target ${target} isn't windows, linux, webgl, android or ios`);
if (!["mono", "il2cpp", "coreclr"].includes(options.backend)) fail(`--backend ${options.backend} isn't mono, il2cpp or coreclr`);
if (target === "windows" && process.platform !== "win32") fail("a Windows player is built and run on Windows: --target linux is built on any system");
const steps = options.only ? options.only.split(",") : ["game", "editor", "build", "run", "again", "broken", ...(desktop ? ["kept"] : [])];
for (const step of steps) {
    if (!["game", "editor", "build", "run", "again", "broken", "crowd", "scenes", "dev", "menu", "kept"].includes(step)) fail(`Unknown player step: ${step}`);
}
if (steps.includes("dev") && (!desktop || backend === "il2cpp")) fail("The dev step reads a Mono or CoreCLR player's scripts: use --target windows or linux, and --backend mono or coreclr");
if (steps.includes("menu") && target !== "windows" && target !== "webgl") fail("The menu step runs a Windows or a WebGL player");
if (steps.includes("kept") && !desktop) fail("The kept step runs a Windows or a Linux player");
const crowd = steps.includes("crowd") || steps.includes("scenes");
if (crowd && (target !== "windows" || steps.some(s => !["game", "build", "crowd", "scenes"].includes(s)))) fail("Use --target windows --only game,build,crowd,scenes, or any of them");
const rounds = Number(options.rounds);
if (!(rounds >= 1)) fail(`--rounds ${options.rounds} isn't a number of rounds`);
if (options.against && !existsSync(options.against)) fail(`there is no player at ${options.against} (--against)`);

// The editor has what builds this player, or the test says which module to add
const needs = {
    windows: [`windowsstandalonesupport/Variations/win64_player_nondevelopment_${backend}`,
        backend === "il2cpp" ? "Windows Build Support (IL2CPP)" : backend === "coreclr" ? "Windows Build Support (CoreCLR), which Unity 7000 has and Unity 6000 has not" : "Windows Build Support (Mono), which Unity 6000 has and Unity 7000 has not"],
    linux: [`LinuxStandaloneSupport/Variations/linux64_player_nondevelopment_${backend}`, `Linux Build Support (${backend === "il2cpp" ? "IL2CPP" : backend === "coreclr" ? "CoreCLR" : "Mono"})`],
    webgl: ["WebGLSupport", "Web Build Support"],
    android: ["AndroidPlayer", "Android Build Support"],
    ios: ["iOSSupport", "iOS Build Support"],
}[target];
needsModule(editor, ...needs, `a ${target} ${backend} player`);

if (!options.purrnet) fail(`--purrnet is missing: ${usage}`);
const { version, work, copy } = copyProject(editor, options.work, options.clean, undefined, purr);
// Both purr and Unity read the copy's first enabled scene. Give them the same list
// before either build, leaving the project's normal Arena recording untouched.
if (crowd) {
    const settings = join(copy, "ProjectSettings", "EditorBuildSettings.asset");
    const folder = join(copy, "Assets", "Scenes");
    const others = readdirSync(folder).filter(file => file.endsWith(".unity") && file !== "Crowd.unity").sort();
    const scenes = ["Crowd.unity", ...others].map(file => {
        const guid = readFileSync(join(folder, file + ".meta"), "utf8").match(/^guid: ([0-9a-f]{32})/m)?.[1];
        if (!guid) fail(`No scene GUID for ${file}`);
        return `  - enabled: 1\n    path: Assets/Scenes/${file}\n    guid: ${guid}\n`;
    });
    const text = readFileSync(settings, "utf8");
    const updated = text.replace(/  m_Scenes:[\s\S]*?(?=  m_configObjects:)/, "  m_Scenes:\n" + scenes.join(""));
    if (!updated.includes("m_Scenes:\n  - enabled: 1\n    path: Assets/Scenes/Crowd.unity")) fail("Cannot set the benchmark's startup scene");
    writeFileSync(settings, updated);
}
// Exercise player builds with PurrNet installed (batch.mjs)
withPurrNet(editor, copy, options.purrnet);
const name = `${target}-${backend}${crowd ? "-crowd" : ""}`;
const players = join(work, "players"), records = join(work, "records");
mkdirSync(records, { recursive: true });
const output = join(players, name, target === "windows" ? "Identities.exe" : target === "linux" ? "Identities" : target === "android" ? "Identities.apk" : "");
const editorRecord = join(records, "editor.txt"), playerRecord = join(records, `${name}.txt`);
const measured = [];

function editorLaunch(what, args, env = {}) {
    return launch(editor, ["-projectPath", copy, ...args],
        { log: join(work, `players-${name}-${what}.log`), limit, env: { PURR_COMMAND: purr, ...env }, what: `${what} (Unity ${version})` });
}

// The editor's game, and the C# purr writes of it, which the editor that builds the player compiles as it opens
if (steps.includes("game")) {
    const built = await editorLaunch("game", ["-quit", "-executeMethod", "PurrNet.Cheetah.Editor.PurrBuild.Batch"]);
    if (built.code !== 0) fail(`building the game ${built.code === "time" ? `was ended after ${limit} seconds` : `ended with ${built.code}`}.\n${explain(built)}`);
    say(`the game is built on Unity ${version} (${built.seconds} s)`);
}

// The match as the editor's Play has it
if (steps.includes("editor")) {
    rmSync(editorRecord, { force: true });
    const file = join(work, `players-${name}-editor-results.xml`);
    rmSync(file, { force: true });
    const ran = await editorLaunch("editor", ["-runTests", "-testPlatform", "PlayMode", "-testFilter", "Identities.Tests.RecordTests", "-testResults", file],
        { PURR_MATCH_RECORD: editorRecord });
    const said = results(file);
    if (ran.code === "time") fail(`the editor's record was ended after ${limit} seconds.\n${explain(ran)}`);
    if (!said || said.total !== 1 || said.passed !== 1) fail(`the editor's Play didn't write the match (${said ? `${said.passed} of ${said.total} passed` : `no results, Unity ended with ${ran.code}`}):\n${said ? said.failures.join("\n") : ""}\n\n${explain(ran)}`);
    say(`the editor's Play wrote the match (${ran.seconds} s)`);
}

// What the package's build processor says of itself in the editor's log, the last time
function gameSeconds(log) {
    const lines = readFileSync(log, "utf8").split(/\r?\n/).filter((line) => line.startsWith("[PurrNet Cheetah] the player's game: "));
    if (lines.length === 0) fail(`the package's build processor said nothing of the player's game in ${log}: it didn't run.\n${tail(log, 80)}`);
    const match = lines.at(-1).match(/game: ([\d.]+) s of this build \(([\d.]+) s of them purr's own\)/);
    if (!match) fail(`can't read the seconds in "${lines.at(-1)}"`);
    return { all: Number(match[1]), purr: Number(match[2]) };
}

function unitySeconds(log) {
    const match = readFileSync(log, "utf8").match(/\[PlayerBuilds\] \S+ \S+: (\S+) in ([\d.]+) s/);
    if (!match) fail(`the build said nothing of how it went in ${log}.\n${tail(log, 80)}`);
    return { result: match[1], seconds: Number(match[2]) };
}

async function build(what, into = output || join(players, name), more = []) {
    const extra = target === "linux" ? ["-buildTarget", "Linux64"] : target === "webgl" ? ["-buildTarget", "WebGL"] : target === "android" ? ["-buildTarget", "Android"] : target === "ios" ? ["-buildTarget", "iOS"] : [];
    const built = await editorLaunch(what, [...extra, "-quit", "-executeMethod", "Identities.Editor.PlayerBuilds.Build",
        "-purr-player", into, "-purr-target", target, "-purr-backend", backend, ...more]);
    if (built.code === "time") fail(`the ${name} player's build was ended after ${limit} seconds.\n${explain(built)}`);
    if (built.code !== 0) fail(`the ${name} player's build ended with ${built.code}.\n${explain(built)}`);
    const unity = unitySeconds(built.log), game = gameSeconds(built.log);
    if (unity.result !== "Succeeded") fail(`the ${name} player's build ${unity.result}.\n${explain(built)}`);
    return { unity: unity.seconds, game, launch: built.seconds };
}

const data = desktop ? join(players, name, "Identities_Data") : null;
const placed = data ? join(data, "StreamingAssets", "Purr") : null;

if (steps.includes("build")) {
    gone(join(players, name));
    mkdirSync(join(players, name), { recursive: true });
    const first = await build("build");
    say(`the ${name} player is built on Unity ${version}: BuildPlayer took ${first.unity} s, ${first.game.all} s of them the game's (${first.game.purr} s purr's own)`);
    measured.push(`[measured] ${name} player on Unity ${version}: BuildPlayer ${first.unity} s, the game's part ${first.game.all} s (purr ${first.game.purr} s)`);
    if (desktop) {
        for (const file of target === "linux" ? ["libpurr_embed.so", "game.so", "unity.json", "made-by"] : ["purr_embed.dll", "game.dll", "unity.json", "schema.json", "made-by"]) {
            if (!existsSync(join(placed, file))) fail(`the build put no ${file} in the player (${placed} has ${existsSync(placed) ? readdirSync(placed).join(", ") : "nothing: it isn't there"})`);
        }
    } else if (target === "webgl") {
        const folder = join(players, name);
        if (!existsSync(join(folder, "purr-game.js"))) fail(`the build put no purr-game.js beside the page (${readdirSync(folder).join(", ")})`);
        const page = readFileSync(join(folder, "index.html"), "utf8");
        if (!/<script src="purr-game\.js"><\/script>/.test(page)) fail("the page doesn't load purr-game.js: index.html has no script of it");
        say(`the WebGL player's page loads the game: purr-game.js is ${Math.round(statSync(join(folder, "purr-game.js")).size / 1024)} KiB beside index.html`);
    } else if (target === "android") {
        if (!existsSync(output)) fail(`the build wrote no ${output}`);
        // An APK is a zip, whose list of files has each name as it is: the game's one library for the CPU built
        const library = "lib/arm64-v8a/libpurr_game.so";
        if (!readFileSync(output).includes(Buffer.from(library))) fail(`the APK has no ${library}: the game's library isn't in the player (${output})`);
        say(`the Android player is ${Math.round(statSync(output).size / 1024)} KiB and has ${library}: ${output}`);
    } else {
        // What Xcode compiles on a Mac: the game's sources as purr listed them, a target of their own that
        // UnityFramework links, each file with the flags that keep its floats the other machines', and the pack
        const folder = join(players, name);
        const listed = join(folder, "Libraries", "Purr", "sources.txt");
        if (!existsSync(listed)) fail(`the Xcode project has no Libraries/Purr/sources.txt: the game's sources aren't in it (${folder})`);
        const sources = readFileSync(listed, "utf8").split(/\r?\n/).filter((line) => line.startsWith("source\t")).map((line) => line.split("\t")[1]);
        if (sources.length === 0) fail(`${listed} lists no source`);
        for (const source of sources) {
            if (!existsSync(join(folder, "Libraries", "Purr", source))) fail(`the Xcode project lacks ${source}, which ${listed} lists`);
        }
        const projects = readdirSync(folder).filter((entry) => entry.endsWith(".xcodeproj"));
        if (projects.length !== 1) fail(`the build wrote no Xcode project in ${folder} (${readdirSync(folder).join(", ")})`);
        const project = readFileSync(join(folder, projects[0], "project.pbxproj"), "utf8");
        for (const needed of ["PurrGame", "com.apple.product-type.library.static", "-ffp-contract=off", "-fno-fast-math", `Libraries/Purr/${sources[0]}`]) {
            if (!project.includes(needed)) fail(`the Xcode project doesn't say ${needed}: the game isn't a target of its own with its files' flags (${projects[0]}/project.pbxproj)`);
        }
        const plist = readFileSync(join(folder, "Info.plist"), "utf8");
        if (!plist.includes("NSLocalNetworkUsageDescription")) fail("Info.plist doesn't say why the app looks for players on the local network");
        const packed = existsSync(join(folder, "Data", "Raw", "Purr", "pack"));
        say(`the Xcode project has the game: ${sources.length} sources in the PurrGame target with their flags${packed ? ", and its pack among the app's files" : " (the game has no pack)"}: ${folder}`);
    }
}

// What is [Dev]: in a development build, and nothing of it in a release
if (steps.includes("dev")) {
    const development = join(players, `${name}-development`);
    for (const [folder, what, more] of [[join(players, name), "dev-release", ["-purr-release"]], [development, "dev-development", ["-purr-development"]]]) {
        gone(folder);
        mkdirSync(folder, { recursive: true });
        const built = await build(what, join(folder, basename(output)), more);
        say(`the ${name} player is built ${folder === development ? "as a development build" : "as a release"} (${built.unity} s)`);
    }
    const [game, embed] = target === "linux" ? ["game.so", "libpurr_embed.so"] : ["game.dll", "purr_embed.dll"];
    const holds = (folder, file, words, encoding) => readFileSync(join(folder, "Identities_Data", ...file)).includes(Buffer.from(words, encoding));
    for (const [folder, has] of [[join(players, name), false], [development, true]]) {
        if (holds(folder, ["StreamingAssets", "Purr", "schema.json"], "RingLabel", "utf8"))
            fail("A local console method leaked into the match schema.");
        for (const [file, words, encoding] of [
            [["StreamingAssets", "Purr", game], "bell cheat: simulated", "utf8"],
            [["StreamingAssets", "Purr", "schema.json"], "Bell_CheatRings", "utf8"],
            [["StreamingAssets", "Purr", embed], "purr_embed_console", "utf8"],
            [["Managed", "PurrNet.Cheetah.Runtime.dll"], "DEV CONSOLE", "utf16le"],
            [["Managed", "Identities.Game.dll"], "bell cheat: local", "utf16le"],
            [["Managed", "Identities.Game.dll"], "bell cheat: plain", "utf16le"], // As a .NET assembly keeps text
        ]) {
            if (!existsSync(join(folder, "Identities_Data", ...file))) fail(`${folder} has no ${file.join("/")}`);
            if (holds(folder, file, words, encoding) !== has) fail(`${file.at(-1)} of the ${has ? "development build has no" : "release player has"} "${words}", which is [Dev]'s (${folder})`);
        }
    }
    say("what is [Dev] is in the development build's game and scripts, and in neither of the release player's");
}

// A match as a record has it: its ticks, each with its lines
function read(path, whose) {
    if (!existsSync(path)) fail(`${whose} wrote no match at ${path}`);
    const lines = readFileSync(path, "utf8").split("\n");
    const failed = lines.find((line) => line.startsWith("failed: "));
    if (failed) fail(`${whose} didn't play the match through: ${failed.slice(8)}`);
    if (lines[0] !== "purr match record 1" || !lines.includes("done")) fail(`${whose} didn't write the match whole (${path})`);
    const ticks = new Map();
    let now = null;
    for (const line of lines) {
        const tick = line.match(/^tick (\d+) ([0-9a-f]{16})$/);
        if (tick) ticks.set(Number(tick[1]), now = [line]);
        else if (now && line.startsWith("  ")) now.push(line);
    }
    return ticks;
}

function compare() {
    const ours = read(editorRecord, "the editor's Play"), theirs = read(playerRecord, `the ${name} player`);
    const from = Math.max(Math.min(...ours.keys()), Math.min(...theirs.keys()));
    const to = Math.max(...ours.keys());
    if (Math.max(...theirs.keys()) !== to) fail(`the editor's match ends at tick ${to} and the player's at ${Math.max(...theirs.keys())}`);
    let objects = 0;
    for (let tick = from; tick <= to; tick++) {
        const a = ours.get(tick), b = theirs.get(tick);
        if (!a || !b) fail(`tick ${tick} is in ${a ? "the editor's match and not the player's" : "the player's match and not the editor's"}`);
        for (let i = 0; i < Math.max(a.length, b.length); i++) {
            if (a[i] === b[i]) continue;
            fail(`the ${name} player's match isn't the editor's at tick ${tick}${i === 0 ? ": the world's hash differs" : ""}:\n  editor: ${a[i] ?? "(no such line)"}\n  player: ${b[i] ?? "(no such line)"}\n(${editorRecord}, ${playerRecord})`);
        }
        objects = Math.max(objects, a.length - 2);
    }
    return { from, to, objects };
}

if (steps.includes("crowd")) {
    // Reverse the order on a repeat without a build to expose warmup or load bias.
    for (const mode of steps.includes("build") ? ["rebuild", "reuse"] : ["reuse", "rebuild"]) {
        const path = join(records, `${name}-${mode}.txt`);
        rmSync(path, { force: true });
        const ran = await launch(output, ["-purr-crowd", path, "--frames", "240", ...(mode === "rebuild" ? ["-purr-rebuild"] : [])],
            { log: join(work, `players-${name}-${mode}.log`), limit: 180, what: `crowd benchmark (${mode})` });
        if (ran.code !== 0 || !existsSync(path)) fail(`Crowd benchmark failed (${ran.code}).\n${explain(ran)}`);
        measured.push(`[measured] ${mode}: ${readFileSync(path, "utf8").trim()}`);
    }
}

// Each scene's line in turn, as SceneRecord.cs writes them: its name, then its median and p95, then its parts
if (steps.includes("scenes")) {
    const played = [{ said: options.against ? "this" : "", exe: output, runs: [] }];
    if (options.against) played.unshift({ said: "against", exe: options.against, runs: [] });
    for (let round = 0; round < (options.against ? rounds : 1); round++) {
        for (const one of round % 2 ? [...played].reverse() : played) {
            const path = join(records, `${name}-scenes${one.said ? "-" + one.said : ""}.txt`);
            rmSync(path, { force: true });
            const ran = await launch(one.exe, ["-purr-scenes", path, "--frames", "240"],
                { log: join(work, `players-${name}-scenes${one.said ? "-" + one.said : ""}.log`), limit: 180, what: `the scenes${one.said ? ` (${one.said}, round ${round + 1})` : ""}` });
            if (ran.code !== 0 || !existsSync(path)) fail(`The scenes ended with ${ran.code}.\n${explain(ran)}`);
            one.runs.push(readFileSync(path, "utf8").trim().split(/\r?\n/));
        }
    }
    const middle = (values) => values.sort((a, b) => a - b)[Math.floor(values.length / 2)];
    // The numbers after the scene's name, each the median of the rounds' (with the lowest and the highest of the first)
    const line = (runs, i) => {
        const at = runs[0][i].indexOf(": ") + 2;
        const each = runs.map((run) => run[i].slice(at).match(/\d+(\.\d+)?/g)?.map(Number) ?? []);
        let n = 0;
        return runs[0][i].slice(0, at) + runs[0][i].slice(at).replace(/\d+(\.\d+)?/g, () => String(middle(each.map((one) => one[n])) + (n++ > 0 || runs.length === 1 ? "" : ` [${Math.min(...each.map((one) => one[0]))} to ${Math.max(...each.map((one) => one[0]))}]`)));
    };
    if (played.length === 1) measured.push(`[measured] ${played[0].runs[0].join("\n")}`);
    else {
        measured.push(`[measured] ${rounds} rounds, each figure the median of them\n${played[0].runs[0][0]}`);
        for (let i = 1; i < played[0].runs[0].length; i++) {
            if (played[1].runs[0][i]?.split(": ")[0] !== played[0].runs[0][i].split(": ")[0]) fail(`the two players measure different scenes: "${played[0].runs[0][i]}" and "${played[1].runs[0][i]}"`);
            measured.push(`against ${line(played[0].runs, i)}\nthis    ${line(played[1].runs, i)}`);
        }
    }
}

if (steps.includes("run") && target === "windows") {
    rmSync(playerRecord, { force: true });
    const ran = await launch(output, ["-purr-record", playerRecord], { log: join(work, `players-${name}-run.log`), limit: 300, what: `the ${name} player` });
    if (ran.code === "time") fail(`the ${name} player was ended after 300 seconds.\n${tail(ran.log, 80)}`);
    if (ran.code !== 0) fail(`the ${name} player ended with ${ran.code}${existsSync(playerRecord) ? "" : " and wrote no match"}.\n${explain(ran)}`);
    const same = compare();
    say(`the ${name} player plays the editor's match: ticks ${same.from} to ${same.to} have the same world hash, and up to ${same.objects} GameObjects are where the editor has them with the same values read by plain C# (${ran.seconds} s)`);
}

// A Linux player, on Linux: this machine's, or a container's with nothing of Unity's or purr's in it
function onLinux(program, record, seconds, log, asks = "-purr-record") {
    // On a screen nobody sees: with -nographics Unity 6000.3's Linux player ends in a fault of its own (InputProcess)
    const ran = runOnLinux(program, ["-batchmode", "-force-glcore", "-logFile", "-", asks, { in: 0, path: basename(record) }],
        { folders: [dirname(record)], seconds, env: { HOME: "/tmp" }, display: true, image: "ubuntu:22.04" }); // Unity's own player asks for glibc 2.35, not the game's library
    writeFileSync(log, `${ran.stdout ?? ""}\n${ran.stderr ?? ""}`);
    if (ran.error) fail(`the ${name} player couldn't be run: ${ran.error.message}`);
    return ran.status;
}
const notOnLinux = target === "linux" && ["run", "broken", "kept"].some((step) => steps.includes(step)) ? noLinux() : null;
if (notOnLinux) say(`the ${name} player was built and not run: ${notOnLinux}`);

if (steps.includes("run") && target === "linux" && !notOnLinux) {
    rmSync(playerRecord, { force: true });
    const log = join(work, `players-${name}-run.log`), started = Date.now();
    const code = onLinux(output, playerRecord, 300, log);
    if (code !== 0) fail(`the ${name} player ended with ${code}${existsSync(playerRecord) ? "" : " and wrote no match"}.\n${tail(log, 80)}`);
    const same = compare();
    say(`the ${name} player plays the editor's match on Linux: ticks ${same.from} to ${same.to} have the same world hash, and up to ${same.objects} GameObjects are where the editor has them with the same values read by plain C# (${Math.round((Date.now() - started) / 100) / 10} s)`);
}

// A WebGL player is a page: served to a headless, muted Chrome or Edge by the runner the repository's web tests
// use, cross-origin isolated as Purr's threads need. The player posts its match as it ends (MatchRecord.jslib).
function browser() {
    const candidates = [options.browser, process.env.PURR_BROWSER,
        "C:/Program Files/Google/Chrome/Application/chrome.exe", "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe",
        "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "/usr/bin/google-chrome", "/usr/bin/chromium"];
    return candidates.find((path) => path && existsSync(path));
}

// A player that opens in a menu: its match starts with the level the menu loads
if (steps.includes("menu")) {
    const folder = join(players, `${name}-menu`), wrote = join(records, `${name}-menu.txt`);
    gone(folder);
    mkdirSync(folder, { recursive: true });
    rmSync(wrote, { force: true });
    await build("menu", target === "windows" ? join(folder, "Identities.exe") : folder, ["-purr-menu"]);
    let log = join(work, `players-${name}-menu-run.log`);
    if (target === "windows") {
        const ran = await launch(join(folder, "Identities.exe"), ["-purr-menu", wrote], { log, limit: 200, what: "the player that opens in a menu" });
        log = ran.log;
    } else {
        const found = browser();
        if (!found) fail("the menu step needs a Chrome or an Edge (--browser or PURR_BROWSER)");
        const ran = spawnSync(process.execPath, [join(repository, "cmake", "run_web_served_test.mjs"), found, join(folder, "index.html"),
            join(work, `players-${name}-menu-browser`), "purr-menu", "--seconds", "200", "--routes", join(repository, "unity", "tests", "web_player.mjs")],
            { encoding: "utf8", timeout: 260 * 1000, windowsHide: true, maxBuffer: 64 * 1024 * 1024, env: { ...process.env, PURR_WEB_PLAYER: folder, PURR_MATCH_RECORD: wrote } });
        writeFileSync(log, `${ran.stdout ?? ""}\n${ran.stderr ?? ""}`);
    }
    const said = existsSync(wrote) ? readFileSync(wrote, "utf8") : "it wrote nothing";
    if (said !== "ok") fail(`the ${name} player that opens in a menu didn't play the levels it loaded: ${said}.\n${tail(log, 80)}`);
    say(`the ${name} player that opens in a menu plays the level it loads, and again after going back to the menu`);
}

if (steps.includes("run") && target === "webgl") {
    const folder = join(players, name);
    const found = browser();
    if (!found) {
        say("the WebGL player was not run: no Chrome or Edge was found (name one with --browser or PURR_BROWSER)");
    } else {
        rmSync(playerRecord, { force: true });
        const log = join(work, `players-${name}-run.log`);
        const seconds = 240;
        say(`the ${name} player in ${found}, headless and muted (at most ${seconds + 60} s): ${log}`);
        const started = Date.now();
        const ran = spawnSync(process.execPath, [join(repository, "cmake", "run_web_served_test.mjs"), found, join(folder, "index.html"),
            join(work, `players-${name}-browser`), "purr-record", "--seconds", String(seconds), "--routes", join(repository, "unity", "tests", "web_player.mjs")],
            { encoding: "utf8", timeout: (seconds + 60) * 1000, windowsHide: true, maxBuffer: 64 * 1024 * 1024,
                env: { ...process.env, PURR_HIDDEN: "1", PURR_WEB_PLAYER: folder, PURR_MATCH_RECORD: playerRecord } });
        writeFileSync(log, `${ran.stdout ?? ""}\n${ran.stderr ?? ""}`);
        if (ran.status !== 0) fail(`the ${name} player's page ${ran.error ? `couldn't be run: ${ran.error.message}` : `ended with ${ran.status}`}${existsSync(playerRecord) ? "" : " and posted no match"}.\n${tail(log, 80)}`);
        const same = compare();
        say(`the ${name} player plays the editor's match in a browser: ticks ${same.from} to ${same.to} have the same world hash, and up to ${same.objects} GameObjects are where the editor has them with the same values read by plain C# (${Math.round((Date.now() - started) / 100) / 10} s)`);
    }
}

// Nothing changed: what the game adds to a build then
if (steps.includes("again")) {
    const again = await build("again");
    say(`built again with nothing changed: BuildPlayer took ${again.unity} s, ${again.game.all} s of them the game's (${again.game.purr} s purr's own)`);
    measured.push(`[measured] ${name} player again, nothing changed: BuildPlayer ${again.unity} s, the game's part ${again.game.all} s (purr ${again.game.purr} s)`);
    if (again.game.all > 5) fail(`a build with nothing changed spent ${again.game.all} s on the game: it should add close to none`);
}

if (steps.includes("broken") && target === "linux" && !notOnLinux) {
    const broken = join(players, `${name}-broken`), log = join(work, `players-${name}-broken.log`);
    gone(broken);
    cpSync(dirname(output), broken, { recursive: true });
    rmSync(join(broken, "Identities_Data", "StreamingAssets", "Purr", "game.so"));
    const code = onLinux(join(broken, "Identities"), join(records, `${name}-broken.txt`), 120, log);
    const words = /Purr: .*game\.so isn't in this player, so the game can't run/;
    if (!words.test(readFileSync(log, "utf8"))) fail(`the player with its game's library gone didn't say so (expected ${words}):\n${tail(log, 60)}`);
    if (code === 0) fail("the player with its game's library gone played a match all the same");
    say("the player with its game's library gone says so and runs no match");
    gone(broken);
}

// A player whose game can't run says why, in words
if (steps.includes("broken") && target === "windows") {
    const broken = join(players, `${name}-broken`);
    const brokenPurr = join(broken, "Identities_Data", "StreamingAssets", "Purr");
    const cases = [
        ["its game's library gone", () => rmSync(join(brokenPurr, "game.dll")), /Purr: .*game\.dll isn't in this player, so the game can't run\. Build the player again in Unity with the PurrNet Cheetah package/],
        ["a game another purr built", () => writeFileSync(join(brokenPurr, "made-by"), "0.0.1 (0123456789abcdef)"),
            /Purr: .*game\.dll was built by purr .*, but the rest of this player by purr 0\.0\.1 \(0123456789abcdef\), so the game can't run/],
        ["the host gone", () => rmSync(join(brokenPurr, "purr_embed.dll")), /Purr: .*purr_embed\.dll isn't in this player, so the game can't run/],
        // The host says which purr built it (purr_embed_built_by), in text it holds: written over where it is with
        // text as long, the host is another purr's as far as anything can ask, with the game and made-by left
        ["a host another purr built", () => {
            const by = readFileSync(join(brokenPurr, "made-by"), "utf8").trim();
            const other = (by[0] === "9" ? "8" : "9") + by.slice(1);
            const host = join(brokenPurr, "purr_embed.dll");
            const bytes = readFileSync(host);
            let found = 0;
            for (let at = bytes.indexOf(by, 0, "latin1"); at >= 0; at = bytes.indexOf(by, at + 1, "latin1")) {
                bytes.write(other, at, "latin1");
                found++;
            }
            if (!found) fail(`purr_embed.dll doesn't hold the text made-by says (${by}), so this test can't make it another purr's: the host says it some other way now`);
            writeFileSync(host, bytes);
        }, /Purr: .*purr_embed\.dll was built by purr .*, but the game next to it \(.*game\.dll\) by purr .*, so the game can't run/],
    ];
    for (const [what, change, words] of cases) {
        gone(broken);
        cpSync(dirname(output), broken, { recursive: true });
        change();
        const record = join(records, `${name}-broken.txt`);
        rmSync(record, { force: true });
        const ran = await launch(join(broken, "Identities.exe"), ["-purr-record", record], { log: join(work, `players-${name}-broken.log`), limit: 120, what: `the ${name} player with ${what}` });
        if (ran.code === "time") fail(`the player with ${what} was ended after 120 seconds: it should say what's wrong and end.\n${tail(ran.log, 60)}`);
        const log = existsSync(ran.log) ? readFileSync(ran.log, "utf8") : "";
        if (!words.test(log)) fail(`the player with ${what} didn't say so (expected ${words}):\n${log.split(/\r?\n/).filter((line) => line.startsWith("Purr: ")).join("\n") || tail(ran.log, 60)}`);
        if (ran.code === 0) fail(`the player with ${what} played a match all the same`);
        say(`the player with ${what} says so and runs no match`);
    }
    gone(broken);
}

// A player who comes back to a match that left the scene its kept objects are from
if (steps.includes("kept")) {
    const folder = join(players, `${name}-kept`), wrote = join(records, `${name}-kept.txt`), log = join(work, `players-${name}-kept-run.log`);
    const program = join(folder, target === "windows" ? "Identities.exe" : "Identities");
    gone(folder);
    mkdirSync(folder, { recursive: true });
    rmSync(wrote, { force: true });
    await build("kept", program, ["-purr-menu", "-purr-kept"]);
    if (!notOnLinux) {
        if (target === "windows") await launch(program, ["-purr-kept", wrote], { log, limit: 200, what: "the player that comes back to a match" });
        else onLinux(program, wrote, 200, log, "-purr-kept");
        const said = existsSync(wrote) ? readFileSync(wrote, "utf8") : "it wrote nothing";
        if (said !== "ok") fail(`the ${name} player that comes back to a match hasn't what the match kept: ${said}.\n${tail(log, 80)}`);
        say(`the ${name} player that comes back to a match has what it kept from a scene that is gone`);
    }
}

for (const line of measured) console.log("  " + line);
nothingLeft(copy);
say(`the ${name} player's test passed on Unity ${version}`);
