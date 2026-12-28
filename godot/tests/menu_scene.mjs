// A game that opens in a menu (docs/pages/scenes.md, "A menu before the match"), each way in a project of its own,
// built by a script and played with no window:
//   plain: the main scene is a menu whose plain script changes to the level itself. The match doesn't have the level: the
//     build says so where a scene set in the level is missing, and warns of a class only the level has; the game warns once
//     as the level opens. A change to a scene with nothing of the match in it says nothing
//   over: the level is the main scene, the page's menu is over it and the start flags are clear: no match runs till the menu
//     starts one, which has the player, and nothing is said. A join that fails brings the menu back, over no match
//   lobby: the main scene is the page's lobby, whose command changes the scene: the level is the match's, and its
//     spawner makes the player, and nothing is said
//   uid: the lobby again, the main scene set as the editor's Set as Main Scene saves it, a uid://, and named by its path in
//     the level's simulated code: the match has it once, by its path
//   rows: a C# game whose match is only rows, which a plain node shows: the scene has no node of the match, so another copy of
//     it, which plain code loads, shows the rows as the first did, and nothing is said
//
//   node godot/tests/menu_scene.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder>
//     [--case plain,over,lobby,uid,rows] [--csharp]     (--csharp: the page's C# scripts and C# ones of the game's, on a Godot .NET)

import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { run as program } from "../../tools/test_program.mjs";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, purr: { type: "string" },
    case: { type: "string" }, csharp: { type: "boolean" } } });
const csharp = values.csharp ?? false, said = `godot menu scene${csharp ? " (C#)" : ""}`;
function fail(message) {
    console.error(`${said}: FAILED: ${message}`);
    process.exit(1);
}
for (const needed of ["godot", "addon", "work", "purr"]) if (!values[needed]) fail(`--${needed} is needed`);

/** A file the page shows its reader, by the name its block has. */
function shown(file) {
    const page = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", "..", "docs", "pages", "scenes.md"), "utf8").replaceAll("\r\n", "\n");
    const block = new RegExp(`^\`\`\`\\w+ ${csharp ? "godot-csharp" : "godot"} (?=[^\\n]*\\bfile=${file.replace(".", "\\.")}\\b)(?![^\\n]*support)[^\\n]*\\n([^]*?)^\`\`\`$`, "m").exec(page);
    return block ? `${csharp ? "using Godot;\nusing PurrNet.Cheetah;\nusing static PurrNet.Cheetah.Match;\n" : ""}${block[1]}` : fail(`docs/pages/scenes.md shows no ${file}`);
}

const scene = (parts, nodes) => `[gd_scene format=3]\n\n${parts.map((path, i) => `[ext_resource type="${path.endsWith(".tscn") ? "PackedScene" : "Script"}" path="res://${path}" id="${i + 1}"]\n`).join("")}\n${nodes}`;
const node = (name, type, script, more = "") => `[node name="${name}" type="${type}"${more}]\n${script ? `script = ExtResource("${script}")\n` : ""}\n`;
const under = ' parent="."';
const S = csharp ? { spawner: "Spawner.cs", player: "Player.cs", menu: "Menu.cs", over: "TitleMenu.cs", lobby: "Lobby.cs", button: "LobbyButton.cs", back: "Back.cs", prop: "PlayerScene" }
    : { spawner: "spawner.gd", player: "player.gd", menu: "menu.gd", over: "title_menu.gd", lobby: "lobby.gd", button: "lobby_button.gd", back: "back.gd", prop: "player_scene" };
const level = [S.spawner, "player.tscn"];
const spawner = node("Spawner", "Node3D", 1, under).trimEnd() + `\n${S.prop} = ExtResource("2")\n\n`;
const files = {
    [S.player]: csharp ? `using Godot;
using PurrNet.Cheetah;

public partial class Player : SimulatedIdentity
{
    public int Steps;

    [Simulate]
    void Step() => Steps += 1;
}
` : `class_name Player
extends SimulatedIdentity

var steps := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	steps += 1
`,
    [S.spawner]: csharp ? `using Godot;
using PurrNet.Cheetah;

public partial class Spawner : SimulatedIdentity
{
    [Export] public PackedScene PlayerScene;

    [On<Events.PlayerJoined>]
    void Joined(Events.PlayerJoined e)
    {
        var made = PlayerScene.Instantiate<Player>();
        made.GiveOwnership(e.Player);
        AddSibling(made);
    }
}
` : `class_name Spawner
extends SimulatedIdentity

@export var player_scene: PackedScene


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _joined)


func _joined(player: int) -> void:
	var made := player_scene.instantiate() as Player
	made.give_ownership(player)
	add_sibling(made)
`,
    [S.menu]: csharp ? `using Godot;

public partial class Menu : Control
{
    public void Go(string path) => GetTree().ChangeSceneToFile(path);
}
` : `extends Control


func Go(path: String) -> void:
	get_tree().change_scene_to_file(path)
`,
    "player.tscn": scene([S.player], node("Player", "Node3D", 1)),
    "arena.tscn": scene(level, node("Arena", "Node3D") + spawner),
    "menu.tscn": scene([S.menu], node("Menu", "Control", 1)),
    "credits.tscn": scene([S.menu], node("Credits", "Control", 1)),
    "build_game.gd": `extends SceneTree


func _initialize() -> void:
	var build := PurrBuild.new()
	var ok := build.run(true)
	for problem in build.diagnostics:
		printerr(PurrDock.line_of(problem))
	if not ok:
		printerr(build.output)
	quit(0 if ok and build.diagnostics.is_empty() else 1)
`,
    // An autoload, so the game starts as a player starts it, from its main scene
    "driver.gd": `extends Node

const Kit := preload("res://test_kit.gd")
var _case := "" if OS.get_cmdline_user_args().is_empty() else OS.get_cmdline_user_args()[0]


func _ready() -> void:
	if _case != "":
		_run.call_deferred()


func _wait(what: String, ready: Callable) -> void:
	var late: String = await Kit.until(what, ready, 120.0)
	if late != "":
		printerr("FAIL: %s. The scene: %s, players: %d" % [late, get_tree().current_scene, _players().size()])
		get_tree().quit(1)
		while true:   # (the program ends with this frame)
			await get_tree().process_frame


func _players() -> Array:
	return get_tree().root.find_children("Player*", "Node3D", true, false).filter(func(n: Node) -> bool:
		return n.get("Steps" if ${csharp} else "steps") != null and int(n.get("Steps" if ${csharp} else "steps")) > 5)


# Whether no match runs here, and nobody has a player: said, and the program ended, where one does
func _alone() -> bool:
	if Session.players.is_empty() and _players().is_empty():
		return true
	printerr("FAIL: a match runs under the menu, with %d players" % _players().size())
	get_tree().quit(1)
	return false


func _is_at(path: String) -> bool:
	return get_tree().current_scene != null and get_tree().current_scene.scene_file_path == path


func _run() -> void:
	if _case != "over":
		await _wait("the match", func() -> bool: return Match.tick > 5 and get_tree().current_scene != null)
	match _case:
		"plain":
			for path: String in ["res://credits.tscn", "res://arena.tscn", "res://credits.tscn", "res://arena.tscn"]:
				get_tree().current_scene.call("Go" , path) if get_tree().current_scene.has_method("Go") else get_tree().change_scene_to_file(path)
				await _wait(path, _is_at.bind(path))
				for i in 10:
					await get_tree().process_frame
				print("at: " + path)
		"over":
			await _wait("the level", func() -> bool: return get_tree().current_scene != null)
			var menu: CanvasLayer = get_tree().current_scene.get_node("Menu")
			for i in 60:
				await get_tree().process_frame
			if not menu.visible or not _alone():
				return
			menu.call("Play" if ${csharp} else "play")
			if menu.visible:
				printerr("FAIL: the menu is still there")
				get_tree().quit(1)
				return
			await _wait("a player in the menu's match", func() -> bool: return Match.tick > 5 and _players().size() == 1)
			# A join that nothing answers: the menu is away while it tries, then back, with no match under it
			var purr := get_node("/root/Purr")
			purr.set("godot_network", true)
			menu.call("Join" if ${csharp} else "join", "127.0.0.1:9")
			if menu.visible:
				printerr("FAIL: the menu is there while it joins")
				get_tree().quit(1)
				return
			await _wait("the menu back after a failed join", func() -> bool: return menu.visible)
			print("said: %s" % purr.get("message"))
			for i in 60:
				await get_tree().process_frame
			if not _alone():
				return
		"lobby", "uid":
			get_tree().current_scene.get_node("Button").call("Press")
			await _wait("the level", _is_at.bind("res://arena.tscn"))
			await _wait("a player in the level", func() -> bool: return _players().size() == 1)
		"rows":
			var shows := func() -> bool: return get_tree().current_scene != null and get_tree().current_scene.get("Health") > 5
			await _wait("the hero shown", shows)
			var first := get_tree().current_scene.get_instance_id()
			get_tree().reload_current_scene()
			await _wait("the hero shown by another copy", func() -> bool: return shows.call() and get_tree().current_scene.get_instance_id() != first)
			for i in 10:
				await get_tree().process_frame
	print("ok: " + _case)
	get_tree().quit()
`,
};
const mainUid = "uid://c5h5fmc5fl7wk";
const cases = {
    plain: () => ({ main: "menu.tscn" }),
    over: () => ({
        main: "main.tscn", [S.over]: shown(S.over),
        "main.tscn": scene([...level, S.over], node("Arena", "Node3D") + spawner + node("Menu", "CanvasLayer", 3, under)),
    }),
    lobby: () => ({
        main: "main.tscn", [S.lobby]: shown(S.lobby),
        [S.button]: csharp ? `using Godot;

public partial class LobbyButton : Button
{
    public void Press() => GetNode<Lobby>("../Lobby").Play();
}
` : `extends Button


func Press() -> void:
	Simulated.send_command((get_node("../Lobby") as Lobby).play, [])
`,
        "main.tscn": scene([S.lobby, S.button], node("Main", "Node3D") + node("Lobby", "Node3D", 1, under) + node("Button", "Button", 2, under)),
    }),
    uid: () => {
        const lobby = cases.lobby();
        return {
            ...lobby, setting: mainUid, "main.tscn": lobby["main.tscn"].replace("format=3", `format=3 uid="${mainUid}"`),
            [S.back]: csharp ? `using Godot;
using PurrNet.Cheetah;

public partial class Back : SimulatedIdentity
{
    public bool Leaving;

    [Simulate]
    void Step()
    {
        if (Leaving) GetTree().ChangeSceneToFile("res://main.tscn");
    }
}
` : `class_name Back
extends SimulatedIdentity

var leaving := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if leaving:
		get_tree().change_scene_to_file("res://main.tscn")
`,
            "arena.tscn": scene([...level, S.back], node("Arena", "Node3D") + spawner + node("Back", "Node3D", 3, under)),
        };
    },
    rows: () => ({
        main: "main.tscn", "main.tscn": scene(["View.cs"], node("Main", "Node3D", 1)), "View.cs": `using Godot;
using PurrNet.Cheetah;

public partial class View : Node3D
{
    public int Health;

    public override void _Process(double delta)
    {
        var heroes = Match.FindAll<Hero>();
        if (heroes.Count > 0) Health = heroes[0].Health;
    }
}
`, "Rows.cs": `using PurrNet.Cheetah;

[assembly: Settings(startScene = typeof(Night))]

public struct Night : IScene { }

public struct Hero : IComponent { public int Health; }

public static class Rows
{
    [On<Events.PlayerJoined>]
    static void Join(Events.PlayerJoined e) => Match.Spawn(new Hero { Health = 5 });

    [Simulate]
    static void Heal(ref Hero hero) => hero.Health++;
}
`,
        // (Nothing here is another case's)
        [S.player]: "", [S.spawner]: "", "player.tscn": scene([], node("Player", "Node3D")), "arena.tscn": scene([], node("Arena", "Node3D")),
    }),
};
const warned = "res://arena.tscn was changed to by this machine's code";

const work = resolve(values.work);
const env = { PURR: resolve(values.purr), PURR_TOOLCHAINS: join(work, "toolchains") };
// Runs Godot in `project`: what it said, once it ended with 0. An error or a warning in it fails, but one with `allowed` in it
async function run(what, seconds, project, args, allowed = "\0", ends = 0) {
    const ended = await program(values.godot, ["--headless", "--path", project, ...args], { what, seconds, env }), { out } = ended;
    if (ended.code !== ends) fail(`${ended.why ?? `${what} ended with 0, not ${ends}`}\n${out.slice(-4000)}`);
    const bad = out.split(/\r?\n/).find((line) => /(ERROR|WARNING): /.test(line) && !line.includes(allowed)
        && !line.includes("Unable to start the timer because it's not inside the scene tree")); // its own editor's (run.cmake)
    if (bad) fail(`${what} said: ${bad}\n${out.slice(-4000)}`);
    console.log(`${said}: ${what} (${ended.seconds.toFixed(1)} s)`);
    return out;
}

for (const name of (values.case ?? `plain,over,lobby,uid${csharp ? ",rows" : ""}`).split(",")) {
    const { main, setting, ...own } = cases[name]();
    const project = join(work, name);
    rmSync(project, { recursive: true, force: true });
    mkdirSync(join(project, ".godot"), { recursive: true });
    cpSync(resolve(values.addon), join(project, "addons", "purr"), { recursive: true });
    for (const [file, text] of Object.entries({ ...files, ...own })) writeFileSync(join(project, file), text);
    cpSync(new URL("test_kit.gd", import.meta.url), join(project, "test_kit.gd"));
    writeFileSync(join(project, "project.godot"), `config_version=5

[application]

config/name="Menus"
run/main_scene="res://${main}"

[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"
Driver="*res://driver.gd"

[dotnet]

project/assembly_name="Menus"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg")
${name === "over" ? `
[cheetah]

testing/start_server_flags=0
testing/start_client_flags=0
` : ""}`);
    // The SDK of the Godot this runs on, which has it beside it
    const sdk = csharp && readdirSync(join(dirname(values.godot), "GodotSharp", "Tools", "nupkgs")).map((name) => /^Godot\.NET\.Sdk\.([\d.]+)\.nupkg$/.exec(name)?.[1]).find(Boolean);
    if (csharp) writeFileSync(join(project, "Menus.csproj"), `<Project Sdk="Godot.NET.Sdk/${sdk}">
  <PropertyGroup>
    <TargetFramework>${Number(sdk.split(".")[1]) >= 8 ? "net10.0" : "net8.0"}</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
  </PropertyGroup>
  <Import Project="addons/purr/csharp/PurrNet.Cheetah.Godot.props" />
</Project>
`);
    // Godot 4.7.2's import faults on an extension it finds meanwhile
    writeFileSync(join(project, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
    const compile = () => {
        const compiled = csharp && spawnSync("dotnet", ["build", join(project, "Menus.csproj"), "--nologo", "-v", "q"], { encoding: "utf8", windowsHide: true });
        if (compiled && compiled.status !== 0) fail(`${name}: dotnet build ended with ${compiled.status}\n${compiled.stdout}${compiled.stderr}`);
    };
    compile();
    await run(`${name}: imported`, 120, project, ["--import"]);
    // Set once the project knows the scene's uid, as in the editor: Godot's first import may look it up before its own scan
    if (setting) {
        const settings = join(project, "project.godot");
        writeFileSync(settings, readFileSync(settings, "utf8").replace(`run/main_scene="res://${main}"`, `run/main_scene="${setting}"`));
    }
    if (name === "plain") {
        // The spawner's scene is set in the level, which the match doesn't have: the build says that, not to set it. In C#
        // the menu, with nothing of the match in it, makes no match at all
        const refused = await run(`${name}: refused by the build, as the level isn't in the match`, 60, project, ["--script", "res://build_game.gd"], "", 1);
        for (const words of [csharp ? "Purr: " : "PGD0063", "res://arena.tscn", "main scene (res://menu.tscn)", csharp ? "GetTree().ChangeSceneToFile" : "get_tree().change_scene_to_file"])
            if (!refused.includes(words)) fail(`the build doesn't say "${words}"\n${refused.slice(-4000)}`);
        if (refused.includes("scene Main")) fail(`the build speaks of its own text's 'scene Main'\n${refused.slice(-4000)}`);
        // ...and a scene preloaded builds, with a warning that nothing in the match has the spawner. In C#, a menu with a node
        // of the match in it and a level of the same, so only the game as it runs can say it
        if (csharp) {
            rmSync(join(project, S.spawner));
            writeFileSync(join(project, "menu.tscn"), scene([S.menu, S.player], node("Menu", "Control", 1) + node("Clock", "Node3D", 2, under)));
            writeFileSync(join(project, "arena.tscn"), scene([S.player], node("Arena", "Node3D") + node("Spawner", "Node3D", 1, under)));
            compile();
        } else {
            writeFileSync(join(project, S.spawner), files[S.spawner].replace("@export var player_scene: PackedScene\n", "").replace("player_scene.", 'preload("res://player.tscn").'));
            writeFileSync(join(project, "arena.tscn"), files["arena.tscn"].replace(/^player_scene = .*\n/m, ""));
        }
    }
    const idle = name === "plain" && !csharp;
    const built = await run(`${name}: built`, 300, project, ["--script", "res://build_game.gd"], "\0", idle ? 1 : 0); // (1 for a warning too)
    if (idle && (!/spawner\.gd:\d+:\d+: warning: this method never runs: no node in a scene of the match has Spawner/.test(built) || / error: /.test(built)))
        fail(`the build doesn't say, as a warning, that the spawner never runs\n${built.slice(-4000)}`);
    if (name === "uid") {
        const { scene: of, levels } = JSON.parse(readFileSync(join(project, ".godot/purr/godot.json"), "utf8"));
        const paths = levels.map((l) => l.path).sort().join(" ");
        if (of !== "res://main.tscn" || paths !== "res://arena.tscn res://main.tscn") fail(`uid: built for ${of}, with the scenes ${paths}`);
    }
    const out = await run(`${name}: played`, 60, project, ["--", name], name === "plain" ? warned : "\0");
    if (!out.includes(`ok: ${name}`)) fail(`${name} didn't end\n${out.slice(-4000)}`);
    if (name !== "plain") continue;
    const says = out.split(/\r?\n/).filter((line) => line.includes(warned));
    if (says.length !== 1) fail(`the change to the level by hand should be said once, and was said ${says.length} times\n${out.slice(-4000)}`);
    for (const words of ["Spawner", "res://menu.tscn", "main scene", "simulated code"])
        if (!says[0].includes(words)) fail(`the warning doesn't say "${words}": ${says[0]}`);
}
console.log(`ok: ${said}`);
