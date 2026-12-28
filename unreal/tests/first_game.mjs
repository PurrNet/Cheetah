// The first game of docs/pages/getting-started.md as someone new to Cheetah makes it in Unreal: a C++ project as Unreal's
// template has one, the plugin put in it, the page's own headers, the level its steps say, Play, two games of the editor that the
// start flags put in one match, two in one room by its code with the flags cleared, and then the game packaged and played by two.
// Its keys and its menu's calls are FirstGame/FirstGamePlayers'.
//   node unreal/tests/first_game.mjs --unreal <engine folder> --plugin <folder with Purr.uplugin, or purr-unreal-plugin.zip>
//       --work <folder> [--purr <purr>] [--only play,packaged] [--again <anything>: with the project the last run built]
// Without --purr the plugin fetches its own, as a developer's does, into <work>: give a released plugin then. It plays over
// PurrNet's test relay, on the internet, so CTest doesn't run it. The packaged game is Player Hosted, which needs no account,
// and opens its port to this machine alone, so nothing asks to pass the firewall.

import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

import { building, editorProgram, run } from "./program.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const args = new Map();
for (let i = 2; i < process.argv.length; i += 2) args.set(process.argv[i], process.argv[i + 1]);
const need = (name) => {
    if (!args.get(name)) {
        console.error(`${name} is missing. See the top of unreal/tests/first_game.mjs.`);
        process.exit(2);
    }
    return resolve(args.get(name));
};
const engine = join(need("--unreal"), "Engine"), given = need("--plugin"), work = need("--work");
const only = (args.get("--only") ?? "play,packaged").split(",");
const system = { win32: "Win64", darwin: "Mac", linux: "Linux" }[process.platform], windows = process.platform === "win32";
const project = join(work, "FirstGame"), source = join(project, "Source"), uproject = join(project, "FirstGame.uproject");
const plugin = join(project, "Plugins", "Purr"), scripts = join(engine, "Build", "BatchFiles");
const env = { PURR: undefined };
if (args.get("--purr")) env.PURR = resolve(args.get("--purr"));
else env.PURR_TOOLCHAINS = join(work, "toolchains");
const quiet = ["-DDC=InstalledNoZenLocalFallback", "-NoZenAutoLaunch", "-notraceserver"];
const windowless = ["-unattended", "-nosound", "-nosplash", "-nullrhi", "-NoShaderCompile", "-stdout", "-FullStdOutLogOutput", ...quiet];
// A whole editor or a game draws nothing here and still needs its default material, which these compile
const whole = ["-RenderOffScreen", ...windowless.filter((word) => word !== "-NoShaderCompile")];
const again = args.has("--again");
const started = Date.now();
const say = (what) => console.log(`${what} (${Math.round((Date.now() - started) / 1000)} s)`);

const stop = (what, log) => {
    const lines = existsSync(log) ? readFileSync(log, "utf8").split(/\r?\n/) : [];
    console.error(lines.filter((l) => /LogPurr: (Error|Warning)|\berror\b.*:|Error:|Fatal/i.test(l)).slice(0, 20).join("\n"));
    console.error(`FAIL ${what}. Its output: ${log}`);
    process.exit(1);
};
async function step(what, command, words, name, seconds, more = {}) {
    const log = join(work, name);
    const code = await run(what, command, words, log, seconds, { ...env, ...more });
    if (code || /LogPurr: (Error|Warning)/.test(readFileSync(log, "utf8"))) stop(`${what} (${code})`, log);
    say(`ok   ${what}`);
}

// ---- 1. A project as Unreal's Blank C++ template makes it, and the plugin
for (const folder of [join(project, "Content"), join(project, "Saved"), ...(again ? [] : [source, join(project, "Config"), plugin])]) rmSync(folder, { recursive: true, force: true });
mkdirSync(join(source, "FirstGame"), { recursive: true });
mkdirSync(join(project, "Config"), { recursive: true });
mkdirSync(join(project, "Plugins"), { recursive: true });
const target = (name, type) => `using UnrealBuildTool;

public class ${name}Target : TargetRules
{
	public ${name}Target(TargetInfo Target) : base(Target)
	{
		Type = TargetType.${type};
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("FirstGame");
	}
}
`;
writeFileSync(join(source, "FirstGame.Target.cs"), target("FirstGame", "Game"));
writeFileSync(join(source, "FirstGameEditor.Target.cs"), target("FirstGameEditor", "Editor"));
const rules = `using UnrealBuildTool;

public class FirstGame : ModuleRules
{
	public FirstGame(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput" });

		PrivateDependencyModuleNames.AddRange(new string[] {  });
	}
}
`;
writeFileSync(join(source, "FirstGame", "FirstGame.h"), `#pragma once\n\n#include "CoreMinimal.h"\n`);
writeFileSync(join(source, "FirstGame", "FirstGame.cpp"), `#include "FirstGame.h"\n#include "Modules/ModuleManager.h"\n\nIMPLEMENT_PRIMARY_GAME_MODULE( FDefaultGameModuleImpl, FirstGame, "FirstGame" );\n`);
if (again) say("ok   the last run's project, again");
else if (statSync(given).isDirectory()) cpSync(given, plugin, { recursive: true, preserveTimestamps: true });
else {
    const out = spawnSync(windows ? join(process.env.SystemRoot, "System32", "tar.exe") : "unzip", windows ? ["-xf", given, "-C", join(project, "Plugins")] : ["-q", given, "-d", join(project, "Plugins")]);
    if (out.status) stop(`the plugin's zip is extracted: ${out.stderr}`, given);
}
if (!existsSync(join(plugin, "Purr.uplugin"))) stop("the page's Plugins/Purr/Purr.uplugin is there", plugin);
const page = readFileSync(join(here, "..", "..", "docs", "pages", "getting-started.md"), "utf8").replaceAll("\r\n", "\n");
const line = /`(PublicDependencyModuleNames\.Add\("Purr"\);)`/.exec(page);
if (!line) stop("the page says what Build.cs needs", "docs/pages/getting-started.md");
writeFileSync(join(source, "FirstGame", "FirstGame.Build.cs"), rules.replace("\t}\n}", `\t\t${line[1]}\n\t}\n}`));

// ---- 2. The page's classes
for (const [, file, text] of page.matchAll(/^```cpp unreal file=(\S+)\n([\s\S]*?)^```$/gm)) {
    writeFileSync(join(source, "FirstGame", file), text);
    writeFileSync(join(source, "FirstGame", file.replace(".h", ".cpp")), `#include "${file}"\n`);
}
if (!["Mover.h", "Spawner.h"].every((file) => existsSync(join(source, "FirstGame", file)))) stop("the page has Mover.h and Spawner.h", "docs/pages/getting-started.md");

// The test's own two modules, and no messaging, which listens on the network
for (const module of ["FirstGameEditor", "FirstGamePlayers"]) cpSync(join(here, "FirstGame", module), join(source, module), { recursive: true, preserveTimestamps: true });
writeFileSync(uproject, JSON.stringify({
    FileVersion: 3, EngineAssociation: "5.8",
    Modules: [{ Name: "FirstGame", Type: "Runtime", LoadingPhase: "Default" }, { Name: "FirstGamePlayers", Type: "Runtime", LoadingPhase: "Default" }, { Name: "FirstGameEditor", Type: "Editor", LoadingPhase: "Default" }],
    Plugins: ["UdpMessaging", "TcpMessaging"].map((Name) => ({ Name, Enabled: false })),
}, null, "\t"));
writeFileSync(join(project, "Config", "DefaultEngine.ini"), "[/Script/EngineSettings.GameMapsSettings]\nGameDefaultMap=/Game/First.First\nEditorStartupMap=/Game/First.First\n");
await step("the project builds with the plugin and the page's classes", windows ? join(scripts, "Build.bat") : join(scripts, system, "Build.sh"),
    ["FirstGameEditor", system, "Development", `-Project=${uproject}`, ...building, "-NoHotReload", "-WaitMutex"], "first-build.log", 1800);

// ---- 3. The Blueprint and the level
const editor = editorProgram(engine, system);
await step("BP_Mover and the level are made", editor, [uproject, "-run=MakeFirstLevel", ...windowless], "first-level.log", 600);

// ---- 4. Play, then two games by a room's code
const played = (what, said) => {
    const words = existsSync(said) ? readFileSync(said, "utf8") : "nothing\n";
    console.log(words.replace(/^/gm, "     ").trimEnd());
    if (!words.endsWith("PASSED\n")) stop(what, said);
    say(`ok   ${what}`);
};
const player = (role, name) => {
    const said = join(work, `${name}-${role}.txt`);
    rmSync(said, { force: true });
    return { said, env: { FIRST_GAME_ROLE: role, FIRST_GAME_SAID: said, FIRST_GAME_ROOM: join(work, `${name}-room.txt`) } };
};
async function two(what, name, command, words, seconds, roles = ["host", "join"]) {
    const both = roles.map((role) => ({ role, ...player(role, name) }));
    rmSync(both[0].env.FIRST_GAME_ROOM, { force: true });
    await Promise.all(both.map((one) => run(`${what}, the ${one.role}`, command, words, join(work, `${name}-${one.role}.log`), seconds, { ...env, ...one.env })));
    for (const one of both) played(`${what}: ${{ host: "the host", join: "the one who joins by the room's code" }[one.role] ?? `the ${one.role}`}`, one.said);
}
const settings = (words) => writeFileSync(join(project, "Config", "DefaultGame.ini"), `[/Script/Purr.PurrSettings]\n${words}`);
const cleared = "StartServerFlags=0\nStartClientFlags=0\n"; // As the page has them for a game whose menu decides
rmSync(join(project, "Config", "DefaultGame.ini"), { force: true });
const alone = player("alone", "first");
await step("Play, pressed in the editor", editor, [uproject, "-ExecCmds=Automation RunTests FirstGame.Play; Quit", "-TestExit=Automation Test Queue Empty", ...whole], "first-play.log", 1200, alone.env);
played("alone in Play", alone.said);
if (only.includes("play")) {
    await two("two Standalone Games, by the start flags", "first-flags", editor, [uproject, "/Game/First", "-game", ...whole], 400, ["first", "second"]);
    settings(cleared);
    await two("two Standalone Games", "first-game", editor, [uproject, "/Game/First", "-game", ...whole], 400);
}

// ---- 5. The game packaged, Player Hosted, for a friend
if (only.includes("packaged")) {
    settings(`HostingMode=PlayerHosted\n${cleared}\n[/Script/UnrealEd.ProjectPackagingSettings]\nbUseZenStore=False\nBuildConfiguration=PPBC_Shipping\n`);
    await step("Unreal packages it", join(scripts, windows ? "RunUAT.bat" : "RunUAT.sh"),
        ["BuildCookRun", `-project=${uproject}`, `-platform=${system}`, "-clientconfig=Shipping", "-build", "-cook", "-stage", "-pak", "-nop4", "-utf8output",
            "-unattended", "-nocompileeditor", "-nodebuginfo", `-ubtargs=${building.filter((w) => w !== "-NoLog").join(" ")}`, `-AdditionalCookerOptions=${quiet.join(" ")}`], "first-uat.log", 2400);
    const game = join(project, "Saved", "StagedBuilds", windows ? "Windows" : system, "FirstGame", "Binaries", system, windows ? "FirstGame-Win64-Shipping.exe" : "FirstGame-Linux-Shipping");
    // Hidden, a host is reached from this machine alone, and has a room only on a relay that is named (platform/src/rooms.c)
    env.PURR_HIDDEN = "1";
    env.PURR_RELAY = process.env.PURR_RELAY ?? "https://purrtransport.purrservers.com";
    await two("two packaged games", "packaged", game, ["-nullrhi", "-nosound", "-unattended"], 400);
}
say("ok   Unreal's first game, as the page says");
