// A ranked match in built Unity players with no NetworkManager: each player is a process of its own, which starts in a
// menu and joins the match with a pass of its own (docs/pages/ranked-matches.md). The match is in the level of whoever
// comes first, whichever way they came to it, and in that one for everyone.
//
//   node unity/tests/ranked.mjs --editor <Unity executable> --purr <purr command> --work <folder>
//       [--limit <seconds a launch of the editor may take, 900>] [--only build,play]
//
// The relay is a stand-in on this machine (platform/tests/consensus_local.mjs). Ends with 0 when everything passed.

import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { createConsensus } from "../../platform/tests/consensus_local.mjs";
import { arguments_, builtIn, bundled, editorVersion, explain, fail, launch, named, nothingLeft, repository, say, tools } from "./batch.mjs";

named("unity ranked");
const usage = "node unity/tests/ranked.mjs --editor <Unity executable> --purr <purr command> --work <folder> [--only build,play]";
const options = arguments_(["--editor", "--purr", "--work", "--limit", "--only"], [], { limit: "900", only: "build,play" }, usage);
const { editor, purr, limit } = tools(options, usage);
const steps = options.only.split(",");
const here = join(dirname(fileURLToPath(import.meta.url)), "ranked");
const version = editorVersion(editor);
const work = join(resolve(options.work), version, "ranked");
const project = join(work, "Ranked");
const cheetah = join(repository, "unity", "dev.purrnet.cheetah");
const game = join(work, "player", process.platform === "win32" ? "Ranked.exe" : "Ranked");
const KEY = "pk_pub_" + "a1".repeat(32);
const clean = { PURR_PROJECT_KEY: undefined, PURR_CONSENSUS_PUBLISHER_TOKEN: undefined, PURR_RELAY: undefined };

if (steps.includes("build")) {
    rmSync(project, { recursive: true, force: true });
    for (const folder of ["Assets/Editor", "Packages", "ProjectSettings"]) mkdirSync(join(project, folder), { recursive: true });
    writeFileSync(join(project, "ProjectSettings", "ProjectVersion.txt"), `m_EditorVersion: ${version}\n`);
    const modules = ["ai", "animation", "audio", "imgui", "jsonserialize", "particlesystem", "physics", "physics2d", "terrain", "ui", "uielements", "unitywebrequest"];
    writeFileSync(join(project, "Packages", "manifest.json"), `${JSON.stringify({ dependencies: {
        "dev.purrnet.cheetah": "file:" + cheetah.replaceAll("\\", "/"),
        "com.unity.inputsystem": builtIn(editor, "com.unity.inputsystem", bundled(editor, "com.unity.inputsystem", "1.14.2")),
        "com.unity.ugui": builtIn(editor, "com.unity.ugui", "2.0.0"),
        ...Object.fromEntries(modules.map((module) => [`com.unity.modules.${module}`, "1.0.0"])),
    } }, null, 2)}\n`);
    // The first game of getting-started.md is the one they play
    const page = readFileSync(join(cheetah, "Documentation~", "getting-started.md"), "utf8").replaceAll("\r\n", "\n");
    for (const name of ["Mover", "Spawner"]) {
        const code = [...page.matchAll(/```csharp[^\n]*\n(.*?)```/gs)].map((block) => block[1]).find((text) => text.includes(`public class ${name} `));
        if (!code) fail(`getting-started.md has no ${name}`);
        writeFileSync(join(project, "Assets", name + ".cs"), code);
    }
    cpSync(join(here, "MakeRanked.cs"), join(project, "Assets", "Editor", "MakeRanked.cs"));
    cpSync(join(here, "RankedPlayer.cs"), join(project, "Assets", "RankedPlayer.cs"));
    const ran = await launch(editor, ["-projectPath", project, "-quit", "-executeMethod", "MakeRanked.Player"],
        { log: join(work, "build.log"), limit, what: "build", env: { ...clean, PURR_COMMAND: purr, RANKED_PLAYER: game } });
    if (ran.code !== 0) fail(`build ${ran.code === "time" ? `was ended after ${limit} seconds` : `ended with ${ran.code}`}.\n${explain(ran)}`);
}

const shown = (log) => existsSync(log) ? readFileSync(log, "utf8").split(/\r?\n/).filter((line) => line.startsWith("[ranked] ")).map((line) => line.slice(9)) : [];
const pause = (ms) => new Promise((done) => setTimeout(done, ms));
const wrong = [];

// A built player. Unity's Linux one faults with -nographics, so it has a screen nobody sees (xvfb-run)
function player(log, seconds, what, env) {
    if (process.platform !== "linux") return launch(game, [], { log, limit: seconds, what, env });
    say(`${what} (at most ${seconds} s): ${log}`);
    const child = spawn("timeout", [String(seconds), "xvfb-run", "-a", game, "-batchmode", "-force-glcore", "-logFile", log],
        { stdio: "ignore", env: { ...process.env, PURR_HIDDEN: "1", PURR_EXTERNAL_DIRS: "", ...env } });
    return new Promise((done) => {
        child.on("exit", (code) => done({ code, log }));
        child.on("error", (error) => fail(`can't start ${game}: ${error.message}`));
    });
}

// `first` opens the match, from a level of its own, and `second` is the one of another
async function match(name, first, second) {
    const id = createHash("sha256").update(name).digest("hex").slice(0, 32);
    const lay = await createConsensus({ projects: [KEY], matches: { [id]: { players: 2 } } });
    const play = (who, seat, way, level) => player(join(work, `${name}-${who}.log`), 150, `${name}: the ${who} player`, { ...clean, PURR_RELAY: lay.url,
        PURR_PROJECT_KEY: KEY, RANKED_PASS: `m_${id}_0${seat}_${"aB3-_xYz9k".repeat(3).slice(0, 22)}`, RANKED_WAY: way, RANKED_LEVEL: level });
    // The first is in the second seat, so that being the first is what counts
    const log = join(work, `${name}-first.log`);
    rmSync(log, { force: true });
    const a = play("first", 1, first, "Large");
    let over = false;
    a.then(() => (over = true));
    while (!over && !shown(log).some((line) => line.startsWith("in "))) await pause(100);
    const ended = await Promise.all([a, play("second", 0, second, "Small")]);
    for (const [i, one] of ended.entries()) {
        const lines = shown(one.log), who = `${name}: the ${i ? "second" : "first"} player`;
        say(`${who}\n${lines.map((line) => "  " + line).join("\n")}`);
        if (one.code !== 0) wrong.push(`${who} ended with ${one.code}`);
        const wanted = `in Large as player ${i ? 1 : 2} of m_${id}`;
        if (lines.find((line) => line.startsWith("in ")) !== wanted) wrong.push(`${who} isn't "${wanted}"`);
        if (!lines.includes("both in Large")) wrong.push(`${who} didn't play with the other in Large`);
    }
    const opened = lay.asked.filter((one) => one.path === "/consensus/allocate").length;
    if (opened !== 1) wrong.push(`${name}: the room was asked for ${opened} times`);
    if (lay.apart !== undefined) wrong.push(`${name}: the worlds came apart at tick ${lay.apart}`);
    lay.close();
}

if (steps.includes("play")) {
    mkdirSync(work, { recursive: true });
    await Promise.all([
        match("from-the-menu", "menu", "level"), // Session.Join(pass), then the level is loaded
        match("from-a-level", "level", "menu"), // The level is played alone, then Session.Join(pass)
        match("back-in-the-menu", "back", "back"), // ...left for the menu, and from there as at first
    ]);
    if (wrong.length) fail(wrong.join("\n"));
    say(`ranked matches are in the level of who comes first on Unity ${version}`);
}
nothingLeft(project);
