// purr_unreal_editor: the plugin built by a real Unreal with a project of the test's (PurrTest), and the bridge's game
// (unreal/native/tests/game) run in it with no window, its Actors checked (PurrBridgeCommandlet.cpp).
//   node unreal/tests/run.mjs --unreal <engine folder> --library <purr_unreal> --purr <purr> --bridge <purr_unreal_bridge> --work <folder> [--only <check>,<check>] [--pressed <test>,<test>]
// --only: those of PurrBlueprintTest.cpp's checks by name (CheckAlso: Rewind, Cameras) and nothing else, while one is being written
// --pressed: so, of the automation tests that press Play in a whole editor (Levels, Menus, and Fetch, which has its own)
// --share (or PURR_UNREAL_SHARE): a part of the run, for several machines: 1/3, 2/3 and 3/3 of what Play does, and rest, all that comes after
// The editor runs with what it would start beside itself off: Zen (where Unreal can do without it), the trace server, messaging.

import { cpSync, existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

import { startFetchFaultServer } from "../../tools/fetch_conformance.mjs";
import { createConsensus } from "../../platform/tests/consensus_local.mjs";
import { createPurrLay } from "../../platform/tests/purrlay_local.mjs";
import { startPackagesSite } from "../../tools/packages_site.mjs";
import { start } from "../../tools/test_program.mjs";
import { building, editorProgram, run, withoutZen } from "./program.mjs";
import { startRelease } from "./release.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const need = (name) => {
    if (!args.get(name)) {
        console.error(`${name} is missing. See the top of unreal/tests/run.mjs.`);
        process.exit(2);
    }
    return resolve(args.get(name));
};
const share = args.get("--share") ?? process.env.PURR_UNREAL_SHARE ?? "";
if (share && share !== "rest" && !(/^([1-9])\/([1-9])$/.exec(share) && share[0] <= share[2])) {
    console.error(`--share is ${share}: write 2/3 for the second third of what Play does, or rest for everything after it.`);
    process.exit(2);
}
const plays = !args.has("--pressed") && share !== "rest";
const only = args.has("--only") ? [`-Only=${args.get("--only")}`] : share && plays ? [`-Share=${share}`] : [];
const engine = join(need("--unreal"), "Engine"), library = need("--library"), purr = need("--purr"), bridge = need("--bridge"), work = need("--work");
const system = { win32: "Win64", darwin: "Mac", linux: "Linux" }[process.platform];
const windows = process.platform === "win32";

const project = join(work, "PurrTest"), plugin = join(project, "Plugins", "Purr"), installer = join(project, "Plugins", "PurrNet"), game = join(work, "game");
mkdirSync(project, { recursive: true });
// Levels too that are saved an Actor a file (Purr.Whole), which the last run's would lie among, and the streamed one, which an older run's lacks something of
const apart = ["PurrGround", "PurrPlain", "PurrWhole", "__ExternalActors__", "__ExternalObjects__", "PurrLevels/Rooms.umap"].map((name) => join(project, "Content", name));
for (const folder of [join(project, "Source"), join(plugin, "Source"), join(installer, "Source"), game, ...apart]) rmSync(folder, { recursive: true, force: true });
// With their times, so Unreal compiles again only what changed
const copy = (from, to) => cpSync(from, to, { recursive: true, preserveTimestamps: true });
copy(join(here, "PurrTest"), project);
copy(join(here, "..", "Purr"), plugin);
copy(join(here, "..", "PurrNet"), installer);
// The C++ purr is tested to lower (compiler/unreal/tests) compiles in Unreal as it is
for (const name of ["actions", "animator", "animator-body", "animator-curves", "arrays", "attached", "avoids", "cameras", "cars", "cells", "changed", "channels", "choices", "chunks", "clock", "clock-forces", "collision-enabled", "collision-sizes", "colors", "component-places", "constants", "constraints", "curves", "data-assets", "data-tables", "forces", "functions", "functions-apart", "geometry", "hero", "interfaces", "joints", "level-parents", "levels", "levels-joins", "library", "lifespans", "lists", "machines", "machines-more", "made", "maps", "native-events", "nav-links", "nav-links-asked", "nav-links-code", "navigation", "obstacles", "obstacles-asked", "obstacles-bodiless", "obstacles-code", "obstacles-doors", "orders", "overlap-events", "packets", "parts", "paths", "physics", "planes", "rescale", "resize", "result", "rewind", "rewind-waits", "runs", "set-input", "should-predict", "shared", "shared-heard", "shared-parts", "smooth", "spawner", "streams", "strings", "sums", "tags", "texts", "tick-order", "timers", "traces", "transforms", "trees", "virtual", "visibility", "waits", "walks", "wheels"]) {
    const to = join(project, "Source", "PurrTest", name);
    copy(join(here, "..", "..", "compiler", "unreal", "tests", name), to);
    for (const file of readdirSync(to, { recursive: true })) if (/^(expected\.|rig\.purr)|\.purr\.h$/.test(basename(file))) rmSync(join(to, file));
}
const { MajorVersion: major, MinorVersion: minor } = JSON.parse(readFileSync(join(engine, "Build", "Build.version"), "utf8"));
const older = (than) => major === 5 && minor < than;
// The compiler has what this Unreal calls types of its own, or it's an older one, some of whose types are gone
if (!older(8) && (!share || share.startsWith("1/")) && !args.has("--only") && !args.has("--pressed")) {
    const names = join(work, "names.log");
    if (await run("the names' check", process.execPath, [join(here, "..", "..", "tools", "unreal_names.mjs"), dirname(engine), "--check"], names, 300)) {
        console.error(readFileSync(names, "utf8"));
        process.exit(1);
    }
}
// Said another way for an Unreal without a function that C++ calls
const instead = (file, line, by) => {
    const at = join(project, "Source", "PurrTest", file), text = readFileSync(at, "utf8");
    if (!text.includes(line)) throw new Error(`${file} doesn't have ${line} anymore. Change unreal/tests/run.mjs too.`);
    writeFileSync(at, text.replace(line, by));
};
if (older(8)) instead("lists/Sorter.cpp", "Seen.SymmetricDifference(Even)", "Seen.Difference(Even).Union(Even.Difference(Seen))");
// Before 5.7 a hue below 0 came out another color, and one past 360 a digit less exact
if (older(7)) instead("colors/Painter.cpp", "for (int32 Hue = -60; Hue < 480; Hue += 45)", "for (int32 Hue = 0; Hue < 360; Hue += 20)");
if (older(7)) instead("colors/Painter.cpp", "i < 5; i++) Say(TEXT(\"its own\")", "i < 2; i++) Say(TEXT(\"its own\")");
if (older(7)) for (const line of ['const FQuat Turn = FRotator(10, 200, 30).Quaternion();', 'Say(TEXT("in degrees"), K::Quat_ToRotationVector(Turn));', 'Say(TEXT("of degrees"), K::Quat_MakeFromRotationVector(FVector(10, 20, 30)));']) instead("library/Abacus.cpp", line, "");
// What the editor leaves a project once it has run on a machine, by which Unreal's build writes the headers of its .purr
// files before it compiles what includes them. Its own is compared below
const shared = join(project, "Intermediate", `PurrShared.${windows ? "bat" : "sh"}`);
const atHome = windows ? purr.replace(`${process.env.LOCALAPPDATA}\\`, "%LOCALAPPDATA%\\") : purr;
const script = windows ? `@echo off\r\nif exist "${atHome}" "${atHome}" unreal --shared "%~dp0.."\r\n` : `[ -x '${purr}' ] || exit 0\nexec '${purr}' unreal --shared "$(dirname "$0")/.."\n`;
mkdirSync(dirname(shared), { recursive: true });
writeFileSync(shared, script);
copy(join(here, "..", "native", "purr_unreal.h"), join(plugin, "Native", "Include", "purr_unreal.h"));
copy(library, join(plugin, "Native", system, basename(library)));

let log = join(work, "game.log");
if (await run("purr", purr, ["unity", join(here, "..", "native", "tests", "game"), "-o", game], log, 200)) {
    console.error(readFileSync(log, "utf8"));
    process.exit(1);
}
log = join(work, "build.log");
const scripts = join(engine, "Build", "BatchFiles");
const build = windows ? join(scripts, "Build.bat") : join(scripts, system, "Build.sh");
if (await run("Unreal's build", build, ["PurrTestEditor", system, "Development", `-Project=${join(project, "PurrTest.uproject")}`,
    ...building, "-NoHotReload", "-WaitMutex"], log, 3600)) { // Minutes, or many where the PC is short of memory and UBT compiles a file at a time
    console.error(readFileSync(log, "utf8").split("\n").filter((l) => /error|warning|Result/i.test(l)).join("\n") || `See ${log}`);
    process.exit(1);
}
const editor = editorProgram(engine, system);
// The project's own C++ is an editor module, as it tests one, and only with the last may other Blueprints call its functions
const quiet = ["-nullrhi", "-unattended", "-nosound", "-nosplash", "-NoShaderCompile", ...withoutZen(engine),
    "-notraceserver", "-stdout", "-FullStdOutLogOutput", "-AllowUnsafeBlueprintCalls"];
const checksOf = (file) => {
    const lines = readFileSync(file, "utf8").split(/\r?\n/);
    return { lines, said: lines.filter((l) => l.includes("PURR_TEST ")).map((l) => l.slice(l.indexOf("PURR_TEST ") + 10)) };
};
function ended(code, file, expected = []) {
    const { lines, said } = checksOf(file);
    console.log(said.join("\n"));
    // The Output Log is for what needs fixing, and nothing here does but what a check brings about
    const stray = lines.filter((l) => /LogPurr: (Error|Warning|Display): /.test(l) && !expected.some((e) => l.includes(e)));
    console.log(`${stray.length ? "FAIL" : "ok  "} the Output Log has nothing else of the plugin's`);
    if (stray.length) {
        console.log(stray.slice(0, 10).join("\n"));
        process.exitCode = 1;
    }
    if ((!code || expected.length) && said.includes("PASSED") && !said.some((l) => l.startsWith("FAIL"))) return;
    console.error(lines.filter((l) => /Error:|LogPurr|Fatal/.test(l)).slice(0, 40).join("\n"));
    console.error(`Unreal exited with ${code}. Its output: ${file}`);
    process.exit(1);
}
// The PurrNet Packages window's site, for this run's checks and the window in the next
const site = await startPackagesSite("unreal");
writeFileSync(join(work, "packages.json"), JSON.stringify(site.expected));
const env = { PURR: purr, PURR_TEST_QUICK_BUILD: "1", PURRNET_API: site.api, PURRNET_CONFIG: join(work, "account"), PURRNET_EXPECTED: join(work, "packages.json") };
const noServer = "no branch for the server";
const noBody = "has a Purr Wheel, Lonely, and no Purr Body";
const noWheel = "has a Purr Car, Wheelless, and no Purr Wheel";
const noTriangles = "the match has only on scenery and Actors with no Purr Body";
// What Play does: the project's own C++ and a level built by purr and played. A process of its own, as one plays one build
log = join(work, "play.log");
for (const folder of ["Purr", "PurrSource"]) rmSync(join(project, "Intermediate", folder), { recursive: true, force: true });
if (plays) ended(await run("Unreal", editor, [join(project, "PurrTest.uproject"), "-run=PurrBridge", "-Play", ...only, ...quiet], log, 5400, env), log, ["Type the function's name in Function Name", "BP_LoneTracker, ShouldPredict, node", "the system ended purr before it was done", "Type the level's name in Level Name","have no places by number", "which simulated code may move, and in the match", "turns as its player looks (Use Pawn Control Rotation)", "the loop is already over", "each time round a loop","its two swings differ", "has a motor that turns nothing", "both implement IDamageable", "both implement ICarried", "both implement BPI_Answers", "node 'Destroy Actor'", "node 'Spend'", "what it's attached to changes as the tick ends", "It's a command", "no State Machine node named Nope", "comes back to its own State Machine node", "Step is Transient", "BP_Talk doesn't compile", "BP_Miscounts, EventGraph", "BP_Lost, EventGraph", "A method that returns an FMatchTask is for simulated code", "FMatchTask::IsRunning is for simulated code", "Wire a Make Array to Object Types", "Choose the simulated component's class", "Max Rewind is 0", "nothing it shoots at keeps its past", "uses the variable \"Sped\"", "uses the curve \"Reech\"", "Curver_Stand's Stab is a Notify State", "AStrider hears Stumbled", "BP_TimedWrong, EventGraph", "BP_SlidesWrong, EventGraph", "BP_SlidesHere, EventGraph", "BP_SlidesNever, EventGraph", "BP_Teller, EventGraph", "BP_Changer, Counts", "BP_Wrapper, EventGraph", "BP_Idle, EventGraph", "BP_Clerk, EventGraph", "BP_Idle, Patch", "so it's sent as none", "node 'Set Shown'", "node 'Break S Item'", "has the tag Boss, which simulated code asks for, but isn't in the match", "has no Player Class", "BP_Looter, EventGraph",
    "which the match doesn't have. Point it at an Actor", "FVector can't be the player's input", "This machine sets its player's input", "A match has one result, and another graph has", "can't be the match's result with its Holder",
    "Set Match Result is for simulated code", "changed Match::Result<FRaceResult>(), which is this machine's copy", "both derive from FMatchResult", "asks a baked NavMesh, and the match has none", "asks the NavMesh of the agent \"Huge\"", "walks the NavMesh of the agent \"Tiny\"", "walks a baked NavMesh, and the match has none", "has a Purr Path Following and no Purr Character Movement", "none of the match's baked ground is UNavArea_LowHeight", "nobody in the match has Use RVOAvoidance on", "blocks the ground where it stood when paths were built", "BP_Gate, EventGraph", "BP_LinkKeeper, EventGraph", "BP_Stuck, EventGraph", "BP_LoopsAfterSet, EventGraph", "joins nothing, so nobody takes it", "has no ground at its", "has no smart link: switching it does nothing", "which simulated code may move, has the links of", "BP_Advice, EventGraph, node", "so FRemark wasn't sent", "purrtest.remark takes ", "already hears FRemark with that method", "Subscribe to FRemark was given no object", "Every machine runs this graph, so each would send one", "BP_Gossip", "SendPacket: FWave has a number", "SendPacket: FPointing has ", "Packets of FSpoken can't be sent or heard", "Can't send Ring.Restart: no match is running.", "Can't send Ring.Heal: Astray is on no simulated Actor.", "Probed", "ABP_Settings", "Strider has a Purr Animator, and none", "Strider's Purr Animator plays Other", noServer, noBody, noWheel, noTriangles]);
else ended(await run("Unreal", editor, [join(project, "PurrTest.uproject"), "-run=PurrBridge", "-Play", "-Share=rest", ...quiet], log, 400, env), log); // The level that the project's C++ streams
const withKeys = plays && (args.has("--only") ? args.get("--only").split(",").includes("Packages") : !share || share.startsWith("1/"));
for (const [ok, what] of withKeys ? site.keyChecks() : []) {
    console.log(`${ok ? "ok  " : "FAIL"} ${what}`);
    if (!ok) process.exitCode = 1;
}
for (const [check, said, what] of plays && !args.has("--only") ? [["Wheels", noBody, "which Actor's wheels have no Purr Body"], ["Cars", noWheel, "which Actor's Purr Car has no Purr Wheel"]] : []) {
    const text = readFileSync(log, "utf8");
    if (text.includes(said) || (share && !text.includes(`PURR_TEST ran ${check}`))) continue; // Another share's
    console.log(`FAIL the Output Log says ${what}`);
    process.exitCode = 1;
}
if (only.length) {
    await site.close();
    process.exit(process.exitCode ?? 0);
}
const whole = (tests) => [join(project, "PurrTest.uproject"), `-ExecCmds=Automation RunTests ${tests}; Quit`, "-TestExit=Automation Test Queue Empty", "-RenderOffScreen", ...quiet.filter((w) => w !== "-NoShaderCompile")];
const passed = (text, name) => new RegExp(`Result=\\{Success\\} Name=\\{${name}\\}`).test(text);
const wentWrong = (text) => console.error(text.split(/\r?\n/).filter((l) => /LogAutomation|LogPurr|Fatal/.test(l) && /Error|Fatal|Result/.test(l)).slice(0, 20).join("\n"));
const presses = args.get("--pressed")?.split(",");
// An editor whose plugin is a release's, on a machine that hasn't its purr: Play waits for it to come (PurrFetchPlayTest.cpp)
if (!presses || presses.includes("Fetch")) {
    const kept = join(work, "fetched"), names = join(plugin, "purr.json"), was = readFileSync(names);
    log = join(work, "fetch.log");
    rmSync(kept, { recursive: true, force: true });
    mkdirSync(kept);
    const release = await startRelease(dirname(dirname(purr)), join(kept, "go.txt"));
    writeFileSync(names, release.says);
    const code = await run("Unreal's editor", editor, whole("PurrFetch."), log, 600, { ...env, PURR: undefined, PURR_RELEASES: undefined, PURR_TOOLCHAINS: kept });
    writeFileSync(names, was);
    await release.close();
    rmSync(kept, { recursive: true, force: true });
    const text = readFileSync(log, "utf8"), ok = passed(text, "Fetch") && release.stats.asked === 1 && release.stats.held > 0;
    console.log(`${ok ? "ok  " : "FAIL"} Play waits for the plugin's purr as it's downloaded, and builds the match with it`);
    if (!ok) {
        wentWrong(text);
        console.error(`Unreal exited with ${code}, and asked for purr ${release.stats.asked} times. Its output: ${log}`);
        process.exit(1);
    }
    if (presses?.length === 1) process.exit(process.exitCode ?? 0);
}
// The Play button, in a whole editor that opens no window. It draws nothing, and still needs its default material. Its
// rooms are on a relay of this process's
log = join(work, "editor.log");
const scoring = join(project, "Source", "PurrTest", "shared", "Rules", "Scoring.purr.h"), written = existsSync(scoring) && readFileSync(scoring, "utf8");
for (const file of [shared, scoring]) rmSync(file, { force: true });
const consensus = await createConsensus({ kept: ["unlinked:"] });
const pressed = await run("Unreal's editor", editor, whole(presses?.map((t) => "Purr." + t).join("+") ?? "Purr."), log, 1800, { ...env, PURR_RELAY: consensus.url });
consensus.close();
await site.close();
const played = readFileSync(log, "utf8");
const inEditor = [["Levels", "a simulated OpenLevel opens the level on this machine, and the match goes on there"],
    ["Streams", "a simulated LoadStreamLevel has Unreal load the level beside, and UnloadStreamLevel lets it go"],
    ["StreamsKept", "a room opened or joined keeps the levels Unreal has, the streamed ones too, with what's in them"],
    ["Menus", "a level opened from a menu has its match, in the room the menu asked for"], ["Play","Play in the editor builds the match and plays it, takes in a saved method, and ends where it can't"], ["Whole", "a World Partition nobody has loaded and Level Instances play whole"], ["Graph", "and a graph compiled while it plays"], ["Packages", "the PurrNet Packages window opens from Tools and shows what there is"],
    ["Windows", "the Match, the Profiler and the Schedule open from Tools, and say what the match does by its C++ names"],
    ["Hints", "the Outliner and the Details say what the match takes of an Actor, and what it leaves out"],
    ["Inspect", "Details in Play has a body's and a wheel's settings of the match, and greys what can't be changed"],
    ["MakeSimulated", "a right-click makes an Actor's Simulate Physics the match's, with its values"],
    ["NewClass", "New C++ Class writes a simulated class that purr takes"],
    ["Optimized", "the toolbar's Play Optimized plays the match compiled as a packaged game's is, and Play after it as ever"],
    ["Resume", "Play goes on with the last Play's match where that is asked for, and says why where it can't"],
    ["StartFlags", "with the start flags on, Play and a Standalone Game meet in one match by themselves"],
    ["Asks", "and an Open of the game's own as its level begins keeps its port"],
    ["Restarts", "a game of one level opens it again each time it's told to"],
    ["Lost", "a level Unreal can't open is said, with what to do"]]
    .filter(([name]) => !presses || presses.includes(name)).map(([name, what]) => [passed(played, name), what]);
inEditor.push([written && existsSync(scoring) && readFileSync(scoring, "utf8") === written, "the editor writes the headers of the project's .purr files as it opens, as the build did"],
    [existsSync(shared) && readFileSync(shared, "utf8") === script, "and leaves Unreal's build the way to"]);
for (const [ok, what] of inEditor) console.log(`${ok ? "ok  " : "FAIL"} ${what}`);
if (inEditor.some(([ok]) => !ok)) {
    wentWrong(played);
    console.error(`Unreal exited with ${pressed}. Its output: ${log}`);
    process.exit(1);
}
if (presses) process.exit(process.exitCode ?? 0);
// The second half of the run is two machines on a PurrLay of this process's, on 127.0.0.1: Unreal opens its match in a
// room, and the native bridge joins it by its code
const purrLay = await createPurrLay({ projects: { pk_test_unreal: "unreal" } });
const online = { PURR_RELAY: purrLay.url };
const roomFile = join(work, "room.txt"), joinLog = join(work, "join.log");
rmSync(roomFile, { force: true });
let over = false;
const roomSaid = (file = roomFile) => {
    try {
        return readFileSync(file, "utf8").trim();
    } catch {
        return ""; // Not there yet, or Unreal is writing it
    }
};
const joining = (async () => {
    while (!over && roomSaid().length < 6) await new Promise((r) => setTimeout(r, 100));
    if (over) return 1;
    const code = roomSaid();
    return run("the joiner", bridge, [library, game, "join", code, "pk_test_unreal"], joinLog, 60, online);
})();
// The plugin's fetch of purr, against the server every engine's is held to (C10_fetch_faults)
const releases = await startFetchFaultServer({ version: "0.0.1" });
const serverFile = join(work, "fetch.json");
writeFileSync(serverFile, JSON.stringify(releases.info()));
log = join(work, "run.log");
// ...then in another, which a second Unreal joins
const room2File = join(work, "room2.txt"), log2 = join(work, "run2.log");
for (const file of [room2File, `${room2File}.banned`]) rmSync(file, { force: true });
const second = run("The second Unreal", editor, [join(project, "PurrTest.uproject"), "-run=PurrBridge", "-Join", `-Game=${game}`, `-Room2=${room2File}`,
    "-ProjectKey=pk_test_unreal", ...quiet], log2, 400, online);
// Pass the Unicode cache path at process startup. Unreal's Unix environment setter converts text to ANSI.
const toolchains = join(work, "purrs of Zoë 猫");
const code = await run("Unreal", editor, [join(project, "PurrTest.uproject"), "-run=PurrBridge", `-Game=${game}`, `-Room=${roomFile}`, `-Room2=${room2File}`, `-Fetch=${serverFile}`,
    "-ProjectKey=pk_test_unreal", ...quiet], log, 400, { ...online, PURR: purr, PURR_TOOLCHAINS: toolchains });
const code2 = await second;
over = true;
const joined = await joining;
// Both sent the project's key, which is what its traffic is counted by
const asked = purrLay.asked.filter((a) => a.path !== "/servers" && a.path !== "/ping");
const keyed = asked.length > 0 && asked.every((a) => a.headers.project_key === "pk_test_unreal");
purrLay.close();
const fetched = releases.caseChecks();
await releases.close();
console.log(existsSync(roomFile) ? readFileSync(joinLog, "utf8") : "FAIL nobody joined: Unreal had no room");
console.log(`${keyed ? "ok  " : "FAIL"} every call to PurrLay names the project (${asked.length} calls)`);
for (const [ok, what] of fetched) console.log(`${ok ? "ok  " : "FAIL"} ${what}`);
if (joined || !keyed || fetched.some(([ok]) => !ok)) process.exitCode = 1;
console.log(checksOf(log2).said.join("\n"));
if (code2) process.exitCode = 1;
// A match that hides something from the one that joins it: a level built and hosted by one Unreal, and joined by another
{
    const room = join(work, "room4.txt"), logs = [join(work, "secrets.log"), join(work, "secrets2.log")];
    rmSync(room, { force: true });
    const relay = await createPurrLay({ projects: { pk_test_unreal: "unreal" } });
    const both = logs.map((file, i) => run(`Unreal ${i + 1} of a match with secrets`, editor, [join(project, "PurrTest.uproject"), "-run=PurrBridge", `-Secrets=${room}`, ...(i ? ["-Join"] : []),
        "-ProjectKey=pk_test_unreal", ...quiet], file, 400, { ...env, PURR_RELAY: relay.url }));
    const codes = await Promise.all(both);
    relay.close();
    codes.forEach((one, i) => ended(one, logs[i]));
}
// A Consensus room, beside a relay and a purrnet.dev of this process's: Unreal registers the build with the account signed
// in, the native bridge joins, and goes on once Unreal has left
{
    const key = "pk_pub_" + "a1".repeat(32), room3File = join(work, "room3.txt"), log3 = join(work, "run3.log"), account = join(work, "rooms-account");
    rmSync(room3File, { force: true });
    rmSync(account, { recursive: true, force: true });
    const relay = await createConsensus({ projects: [key], registered: [], regions: ["local", "france"], hosts: { local: "elsewhere.invalid" } });
    const registry = await startPackagesSite("unreal", relay.registered), registered = registry.builds.asked;
    let left = false, said = "", entered = 1;
    const unreal = run("Unreal in a Consensus room", editor, [join(project, "PurrTest.uproject"), "-run=PurrBridge", `-Game=${game}`, `-Rooms=${room3File}`, `-ProjectKey=${key}`, ...quiet],
        log3, 400, { PURR: purr, PURR_RELAY: relay.url, PURRNET_API: registry.api, PURRNET_CONFIG: account }).then((code) => { left = true; return code; });
    while (!left && roomSaid(room3File).length < 6) await new Promise((r) => setTimeout(r, 100));
    if (!left) {
        const joins = start(bridge, [library, game, "enter", roomSaid(room3File), key], { what: "the one who enters", seconds: 120, input: true, env: { PURR_RELAY: relay.url } });
        await unreal;
        joins.child.stdin.write("\n");
        const { code, out, why } = await joins.ended;
        entered = code ?? 1;
        said = why ? `${out}\n${why}` : out;
    }
    const code3 = await unreal;
    const once = registered.length === 1 && registered[0].by === "account" && registered[0].projectKey === key && registered[0].maxPlayers >= 2;
    const regions = relay.asked.filter((a) => a.path === "/consensus/allocate").map((a) => a.headers.region);
    relay.close();
    await registry.close();
    console.log(said);
    console.log(`${once ? "ok  " : "FAIL"} the build is registered once, by the account signed in (${JSON.stringify(registered)})`);
    console.log(`${regions.length && regions.every((r) => r === "france") ? "ok  " : "FAIL"} the room opens in the region the project says (${regions})`);
    if (entered || !once || !regions.length || regions.some((r) => r !== "france")) process.exitCode = 1;
    ended(code3, log3, ["Sign in with Tools > PurrNet"]);
}
ended(code, log, ["The authenticator /Script/PurrTest.Nobody isn't in the project", "is this machine's own, who runs the match, so this does nothing"]);
