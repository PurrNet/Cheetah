// purr_unreal_demo: the demo (unreal/Demo) built by a real Unreal, and played in its editor with no window: Play is
// pressed in its level, its keys move and shoot, its panel opens a room (PurrArenaCheck/ArenaTest.cpp), which a second player
// joins, in a game of its own (PurrArenaGuest/ArenaGuest.cpp).
//   node unreal/tests/demo.mjs --unreal <engine folder> --library <purr_unreal> --purr <purr> --work <folder>
//     --level yes: first makes the demo's level again and puts it in unreal/Demo (PurrArenaCheck/MakeArenaCommandlet.cpp).
//       With the oldest Unreal supported, as an older one than it was saved by can't open it
//     --picture <file.png>: draws, and keeps what the player sees

import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

import { createConsensus } from "../../platform/tests/consensus_local.mjs";
import { building, editorProgram, run, withoutZen } from "./program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const need = (name) => {
    if (!args.get(name)) {
        console.error(`${name} is missing. See the top of unreal/tests/demo.mjs.`);
        process.exit(2);
    }
    return resolve(args.get(name));
};
const engine = join(need("--unreal"), "Engine"), library = need("--library"), purr = need("--purr"), work = need("--work");
const system = { win32: "Win64", darwin: "Mac", linux: "Linux" }[process.platform], windows = process.platform === "win32";
const demo = join(here, "..", "Demo"), level = join("Content", "Arena.umap");
const project = join(work, "PurrArena"), plugin = join(project, "Plugins", "Purr"), uproject = join(project, "PurrArena.uproject");
mkdirSync(project, { recursive: true });
for (const folder of [join(project, "Source"), join(project, "Content"), join(plugin, "Source")]) rmSync(folder, { recursive: true, force: true });
// With their times, so Unreal compiles again only what changed
const copy = (from, to) => cpSync(from, to, { recursive: true, preserveTimestamps: true });
copy(demo, project);
for (const module of ["PurrArenaCheck", "PurrArenaGuest"]) copy(join(here, module), join(project, "Source", module));
copy(join(here, "..", "Purr"), plugin);
copy(join(here, "..", "native", "purr_unreal.h"), join(plugin, "Native", "Include", "purr_unreal.h"));
copy(library, join(plugin, "Native", system, basename(library)));
// The test's modules beside the game's, and no messaging, which listens on the network
const described = JSON.parse(readFileSync(uproject, "utf8"));
described.Modules.push({ Name: "PurrArenaCheck", Type: "Editor", LoadingPhase: "Default" }, { Name: "PurrArenaGuest", Type: "Runtime", LoadingPhase: "Default" });
for (const Name of ["UdpMessaging", "TcpMessaging"]) described.Plugins.push({ Name, Enabled: false });
writeFileSync(uproject, JSON.stringify(described, null, "\t"));

const fail = (what, log, lines) => {
    console.error(lines.slice(0, 30).join("\n"));
    console.error(`FAIL ${what}. Its output: ${log}`);
    process.exit(1);
};
const linesOf = (log) => readFileSync(log, "utf8").split(/\r?\n/);
let log = join(work, "demo-build.log");
const scripts = join(engine, "Build", "BatchFiles");
if (await run("Unreal's build", windows ? join(scripts, "Build.bat") : join(scripts, system, "Build.sh"), ["PurrArenaEditor", system, "Development",
    `-Project=${uproject}`, ...building, "-NoHotReload", "-WaitMutex"], log, 1800)) fail("the demo builds", log, linesOf(log).filter((l) => /error|warning|Result/i.test(l)));
console.log("ok   the demo builds");
const editor = editorProgram(engine, system);
const quiet = ["-unattended", "-nosound", "-nosplash", ...withoutZen(engine), "-notraceserver", "-stdout", "-FullStdOutLogOutput"];
const makeLevel = async () => {
    rmSync(join(project, level), { force: true }); // Unreal saves no level over one it hasn't loaded
    const log = join(work, "demo-level.log");
    if (await run("Unreal", editor, [uproject, "-run=MakeArena", "-nullrhi", "-NoShaderCompile", ...quiet], log, 300)) fail("its level is made", log, linesOf(log).filter((l) => /Error:/.test(l)));
};
if (args.get("--level")) {
    await makeLevel();
    mkdirSync(join(demo, "Content"), { recursive: true });
    copy(join(project, level), join(demo, level));
    console.log("ok   its level is made");
}
if (!existsSync(join(project, level))) fail("the demo has its level", "", ["unreal/Demo/Content/Arena.umap is missing: --level yes makes it"]);

// The Consensus room it opens is on a PurrLay of this process's, on 127.0.0.1, with no project linked: as the demo comes
const purrLay = await createConsensus();
log = join(work, "demo-play.log");
const picture = args.get("--picture"), online = { PURR: purr, PURR_TEST_QUICK_BUILD: "1", PURR_RELAY: purrLay.url };
const room = join(work, "arena-room.txt"), log2 = join(work, "demo-guest.log");
rmSync(room, { force: true });
let over = false;
const guest = (async () => {
    while (!over && !existsSync(room)) await new Promise((r) => setTimeout(r, 200));
    if (over) return null;
    return run("The second player", editor, [uproject, "/Game/Arena", "-game", `-ArenaJoin=${room}`, "-nullrhi", "-NoShaderCompile", "-RenderOffScreen", ...quiet], log2, 200, online);
})();
await run("Unreal's editor", editor, [uproject, "-ExecCmds=Automation RunTests Purr.Arena; Quit", "-TestExit=Automation Test Queue Empty", "-RenderOffScreen", `-ArenaRoom=${room}`,
    // Few shader compilers, as each takes over half a gigabyte
    ...(picture ? [`-ArenaPicture=${resolve(picture)}`, "-ResX=1280", "-ResY=720", "-ini:Engine:[DevOptions.Shaders]:NumUnusedShaderCompilingThreads=12"] : ["-nullrhi"]), ...quiet], log, picture ? 900 : 400, online);
over = true;
const joined = await guest;
purrLay.close();
const played = linesOf(log);
const passed = ["Arena", "ArenaLevel"].every((name) => played.some((l) => l.includes(`Result={Success} Name={${name}}`)));
const second = joined === null ? [] : linesOf(log2);
const stray = [...played, ...second].filter((l) => /LogPurr: (Error|Warning)/.test(l));
if (played.some((l) => l.includes("Package is unloadable") && l.includes("Arena.umap"))) {
    // A level opens in the Unreal that saved it and in newer ones: the oldest supported saves it. A .log, as Validate keeps those
    const made = join(work, "Arena.umap.log");
    await makeLevel();
    copy(join(project, level), made);
    fail("this Unreal opens the demo's level", log, [`A newer Unreal saved unreal/Demo/Content/Arena.umap. Put ${made}, saved by this one, in its place.`]);
}
if (!passed || stray.length) fail("the demo plays", log, played.filter((l) => /LogAutomation|LogPurr|Fatal/.test(l) && /Error|Warning|Fatal|Result/.test(l)));
if (joined === null) fail("a second player joins", log, ["There was no room to join"]);
console.log(second.filter((l) => l.includes("PURR_TEST ")).map((l) => l.slice(l.indexOf("PURR_TEST ") + 10)).join("\n"));
if (joined || !second.some((l) => l.includes("PURR_TEST PASSED"))) fail("a second player plays with the first", log2, second.filter((l) => /FAIL|LogPurr|Fatal|Error:/.test(l)));
console.log("ok   Play gives the player a hero that walks, shoots and scores, and a room that a second player joins and plays in");
