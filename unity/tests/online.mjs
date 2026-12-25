// Online play in a new project with no PurrNet project linked, as someone new meets it: the package comes to an empty
// Unity project, then the first game of Documentation~/getting-started.md and the samples Host and Join and Arena.
// Built as it is, the first game warns that its Consensus rooms won't open, since a build needs a project. Then each game
// is built Player Hosted, and two of that player, two processes that share nothing but a room's code, meet
// on PurrNet's shared test relay by the sample's own Host and Join buttons.
//
//   node unity/tests/online.mjs --editor <Unity executable> --purr <purr command> --work <folder>
//       [--only first,arena] [--online] [--limit <seconds a launch may take, 900>]
//
//   --online   on the deployed test relay, over the internet. Without it, on a stand-in on this machine
//              (platform/tests/purrlay_local.mjs), which takes a room with no project as the deployed one does
//   --package  another copy of the Unity package, to see what this one is compared with do
//
// UDP port 7777 is held by this script while the players run. So the host opens no port, nothing asks to pass this
// machine's firewall, and the two can only have met through the relay. Ends with 0 when everything passed.

import { createSocket } from "node:dgram";
import { once } from "node:events";
import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { createPurrLay } from "../../platform/tests/purrlay_local.mjs";
import { arguments_, builtIn, bundled, editorVersion, explain, fail, launch, named, nothingLeft, repository, say, tools } from "./batch.mjs";

named("unity online");
const usage = "node unity/tests/online.mjs --editor <Unity executable> --purr <purr command> --work <folder> [--only first,arena] [--online]";
const options = arguments_(["--editor", "--purr", "--work", "--limit", "--only", "--package"], ["--online"], { limit: "900", only: "first,arena" }, usage);
const { editor, purr, limit } = tools(options, usage);
const here = join(dirname(fileURLToPath(import.meta.url)), "online");
const version = editorVersion(editor);
const work = join(resolve(options.work), version, "online");
const project = join(work, "NewGame");
const cheetah = options.package ? resolve(options.package) : join(repository, "unity", "dev.purrnet.cheetah");
const game = join(work, "player", "NewGame.exe");
const room = join(work, "room.txt");

rmSync(project, { recursive: true, force: true });
for (const folder of ["Assets/Opened", "Packages", "ProjectSettings"]) mkdirSync(join(project, folder), { recursive: true });
writeFileSync(join(project, "ProjectSettings", "ProjectVersion.txt"), `m_EditorVersion: ${version}\n`);
const modules = ["ai", "animation", "audio", "imgui", "jsonserialize", "particlesystem", "physics", "physics2d", "terrain", "ui", "uielements", "unitywebrequest"];
writeFileSync(join(project, "Packages", "manifest.json"), `${JSON.stringify({ dependencies: {
    "dev.purrnet.cheetah": "file:" + cheetah.replaceAll("\\", "/"),
    "com.unity.inputsystem": builtIn(editor, "com.unity.inputsystem", bundled(editor, "com.unity.inputsystem", "1.14.2")),
    "com.unity.ugui": builtIn(editor, "com.unity.ugui", "2.0.0"),
    ...Object.fromEntries(modules.map((module) => [`com.unity.modules.${module}`, "1.0.0"])),
} }, null, 2)}\n`);

// What the runs measured and said, for who reads this
const shown = (log) => [...new Set(readFileSync(log, "utf8").split(/\r?\n/).filter((line) => line.startsWith("[measured]")))].map((line) => "  " + line.slice(11)).join("\n");
const clean = { PURR_PROJECT_KEY: undefined, PURR_CONSENSUS_PUBLISHER_TOKEN: undefined, PURR_RELAY: undefined };
async function step(name, method) {
    const ran = await launch(editor, ["-projectPath", project, "-quit", "-executeMethod", method], { log: join(work, name + ".log"), limit, what: name, env: { ...clean, PURR_COMMAND: purr, ONLINE_PLAYER: game } });
    if (ran.code !== 0) fail(`${name} ${ran.code === "time" ? `was ended after ${limit} seconds` : `ended with ${ran.code}`}.\n${explain(ran)}`);
    const said = shown(ran.log);
    if (said) say("\n" + said);
    return readFileSync(ran.log, "utf8");
}

// The package first, as someone new has it
cpSync(join(here, "Opened.cs"), join(project, "Assets", "Opened", "Opened.cs"));
writeFileSync(join(project, "Assets", "Opened", "Opened.asmdef"), JSON.stringify({ name: "Opened", references: ["PurrNet.Cheetah.Editor", "PurrNet.Cheetah.Runtime"], includePlatforms: ["Editor"] }) + "\n");
await step("opened", "Opened.Look");

// Then the first game, from the page's own text, and the samples as the Package Manager imports them
const page = readFileSync(join(cheetah, "Documentation~", "getting-started.md"), "utf8").replaceAll("\r\n", "\n");
for (const name of ["Mover", "Spawner"]) {
    const code = [...page.matchAll(/```csharp[^\n]*\n(.*?)```/gs)].map((block) => block[1]).find((text) => text.includes(`public class ${name} `));
    if (!code) fail(`getting-started.md has no ${name}`);
    writeFileSync(join(project, "Assets", name + ".cs"), code);
}
for (const [sample, folder] of [["HostAndJoin", "Host and Join"], ["Arena", "Arena"]]) {
    cpSync(join(cheetah, "Samples~", sample), join(project, "Assets", "Samples", "PurrNet Cheetah", "0.0.0", folder), { recursive: true });
}
mkdirSync(join(project, "Assets", "Editor"));
cpSync(join(here, "MakeOnline.cs"), join(project, "Assets", "Editor", "MakeOnline.cs"));
cpSync(join(here, "OnlinePlayer.cs"), join(project, "Assets", "OnlinePlayer.cs"));

const relay = options.online ? null : await createPurrLay();
const port = createSocket("udp4");
port.bind(7777, "0.0.0.0");
await Promise.race([once(port, "listening"), once(port, "error").then(([error]) => fail(`UDP port 7777 is taken by another program: ${error.message}`))]);
const wrong = [];
for (const which of options.only.split(",")) {
    const log = await step(`${which}-build`, which === "arena" ? "MakeOnline.Arena" : "MakeOnline.FirstGame");
    const [asItIs, hosted] = log.split("Online: Player Hosted from here");
    if (which === "first" && !/no PurrNet project is linked, so it can't open or join rooms online/.test(asItIs)) wrong.push("first: a Consensus build with no project doesn't say its rooms won't open");
    if (/can't open or join rooms online|isn't registered for Consensus/.test(hosted)) wrong.push(`${which}: the build says its rooms won't open`);
    rmSync(room, { force: true });
    const players = await Promise.all(["host", "join"].map((role) => launch(game, [], {
        log: join(work, `${which}-${role}.log`), limit: 150, what: `${which}, the game that ${role === "host" ? "hosts" : "joins"}`,
        // A hidden run opens no room on a relay it wasn't given (purr_platform_host_open), and the deployed one is found, not given.
        // With port 7777 held here the players still open none
        env: { ...clean, PURR_RELAY: relay?.url, ...(options.online ? { PURR_HIDDEN: undefined } : {}), ONLINE_ROLE: role, ONLINE_ROOM: room },
    })));
    say("\n" + players.map((one) => shown(one.log)).join("\n"));
    for (const [i, one] of players.entries()) {
        const text = readFileSync(one.log, "utf8");
        const told = text.match(/^\[measured\] \w+ Console \w+: .*shared test relay.*Project Settings > PurrNet Cheetah.*$/gm) ?? [];
        if (one.code !== 0) wrong.push(`${which}: the game that ${i ? "joins" : "hosts"} ended with ${one.code}`);
        else if (!i && told.length !== 1) wrong.push(`${which}: the game that hosts said ${told.length} times that its room is on the shared test relay, not once`);
    }
    if (!wrong.length) say(`${which}: two games met by a room code alone, with no PurrNet project linked`);

    // A relay nothing answers at: the sample's own status line says why there is no room, and what to do
    const alone = await launch(game, [], { log: join(work, `${which}-nowhere.log`), limit: 90, what: `${which}, a game whose relay can't be reached`,
        env: { ...clean, PURR_RELAY: "http://127.0.0.1:9", ONLINE_ROLE: "nowhere", ONLINE_ROOM: room } });
    say("\n" + shown(alone.log));
    if (alone.code !== 0 || !/status line: .*didn't answer.*Check the connection/.test(shown(alone.log))) wrong.push(`${which}: a game whose relay can't be reached doesn't say so`);
}
port.close();
relay?.close();
if (wrong.length) fail(wrong.join("\n"));
nothingLeft(project);
say(`online play works in a new project on Unity ${version}, on ${options.online ? "the deployed test relay" : "a stand-in of it"}`);
