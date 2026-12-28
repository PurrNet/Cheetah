// The first game of the addon's docs (docs/getting-started.md), made as the page says and played: its scripts are read out
// of the page, its scenes are made as its steps say, the game is built by a script in a fresh project, and the cube moves
// when the right arrow is held. Then two Godots play it together on this machine: one opens the match, the other joins.
// The testing page's scripts (docs/testing.md, each block that starts `# tests/<name>.gd`) build it, and test the game
// that page plays, the arena shooter (docs/shooter.md), made of that page's examples (tools/docs.mjs --snippets): its
// test without a window, and its two machines.
//
//   node godot/tests/first_game.mjs --godot <Godot console executable> --addon <the addon> --work <folder> [--purr <purr>]
//       [--online]
//
// --online: then two more play it by a room's code through PurrNet's shared test relay, with the menu's own buttons.
// With no --purr the addon fetches its own, as a developer's does: give a released addon then. It is kept in <work>.

import { execFileSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { start as program } from "../../tools/test_program.mjs";
import { firstGame } from "./first_project.mjs";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, purr: { type: "string" }, online: { type: "boolean" } } });
const said = "godot first game";
function fail(message) {
    console.error(`${said}: FAILED: ${message}`);
    process.exit(1);
}
for (const needed of ["godot", "addon", "work"]) if (!values[needed]) fail(`--${needed} is needed`);
const here = dirname(fileURLToPath(import.meta.url));
const work = resolve(values.work), project = join(work, "project"), arena = join(work, "arena");
firstGame(project, resolve(values.addon), fail);

// The arena shooter the testing page plays: the shooter page's examples, as tools/docs.mjs writes each page's, and the
// Input Map its steps say (A, D, W, S and Space)
const snippets = join(work, "snippets");
rmSync(snippets, { recursive: true, force: true });
rmSync(arena, { recursive: true, force: true });
execFileSync(process.execPath, [join(here, "../../tools/docs.mjs"), "--snippets", "godot", snippets], { stdio: "inherit" });
if (!existsSync(join(snippets, "shooter--page", "main.tscn"))) fail("docs/shooter.md's examples have no main.tscn");
cpSync(join(snippets, "shooter--page"), arena, { recursive: true, filter: (from) => !from.endsWith("origins.json") });
cpSync(values.addon, join(arena, "addons", "purr"), { recursive: true });
const action = (name, key) => `${name}={\n"deadzone": 0.2,\n"events": [Object(InputEventKey,"physical_keycode":${key})]\n}`;
writeFileSync(join(arena, "project.godot"), `config_version=5

[application]

config/name="Arena"
run/main_scene="res://main.tscn"

[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg")

[input]

${[["move_left", 65], ["move_right", 68], ["move_forward", 87], ["move_back", 83], ["fire", 32]].map(([n, k]) => action(n, k)).join("\n")}
`);
mkdirSync(join(arena, ".godot"));
writeFileSync(join(arena, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
// The testing page's scripts, as a developer copies them
const testing = readFileSync(join(here, "../addons/purr/docs/testing.md"), "utf8").replaceAll("\r\n", "\n");
const tests = [];
for (const block of testing.matchAll(/```gdscript[^\n]*\n([\s\S]*?)\n```/g)) {
    const name = /^# (tests\/\S+\.gd)/.exec(block[1])?.[1];
    if (!name) continue;
    for (const into of [project, arena]) {
        mkdirSync(join(into, "tests"), { recursive: true });
        writeFileSync(join(into, name), block[1] + "\n");
    }
    tests.push(name);
}
for (const name of ["tests/build_game.gd", "tests/test_arena.gd", "tests/host.gd", "tests/client.gd"])
    if (!tests.includes(name)) fail(`testing.md has no script that starts \`# ${name}\``);
// "alone": holds the right arrow. "host" and "join": the menu's own buttons, on this machine's UDP
cpSync(join(here, "test_kit.gd"), join(project, "test_kit.gd"));
writeFileSync(join(project, "play.gd"), `extends SceneTree

const Kit := preload("res://test_kit.gd")
const PORT := 47641
var _until := 0


func _initialize() -> void:
	_run.call_deferred()


func _cubes() -> Array:
	return current_scene.get_children().filter(func(n: Node) -> bool: return n is Mover) if current_scene else []


func _wait(what: String, done: Callable) -> bool:
	var late: String = await Kit.until(what, done, (_until - Time.get_ticks_msec()) / 1000.0)
	if late != "":
		printerr("FAIL: ", late, "; status ", root.get_node("Purr").status, " ", root.get_node("Purr").error)
		quit(1)
	return late == ""


func _run() -> void:
	var how := OS.get_cmdline_user_args()[0]
	var purr := root.get_node("Purr")
	_until = Time.get_ticks_msec() + 45000
	var online := how.ends_with("-online")
	if how != "alone":
		purr.godot_network = not online
		purr.bind_address = "127.0.0.1"
	change_scene_to_file("res://main.tscn")
	Session.start()
	if not await _wait("no cube came", func() -> bool: return _cubes().size() == 1):
		return
	if how == "alone":
		var cube: Node3D = _cubes()[0]
		var from := cube.position.x
		var key := InputEventKey.new()
		key.physical_keycode = KEY_RIGHT
		key.keycode = KEY_RIGHT
		key.pressed = true
		Input.parse_input_event(key)
		if not await _wait("the cube didn't move", func() -> bool: return cube.position.x > from + 1.0):
			return
		print("ok: moved")
		quit()
		return
	if online:
		# The page's menu, pressed as a player does
		var menu := current_scene.get_node("Menu")
		var button := func(text: String) -> Button: return menu.find_children("*", "Button", true, false).filter(func(b: Button) -> bool: return b.text == text)[0]
		if how == "host-online":
			button.call("Host").pressed.emit()
			if not await _wait("no room's code", func() -> bool: return Session.room != "" and not Session.room.contains(":")):
				return
			print("ok: room ", Session.room, ".")
		else:
			menu.find_children("*", "LineEdit", true, false)[0].text = OS.get_cmdline_user_args()[1]
			button.call("Join").pressed.emit()
	elif how == "host":
		Session.open(PORT)
		if not await _wait("no room", func() -> bool: return Session.room != ""):
			return
		print("ok: open")
	else:
		Session.join("127.0.0.1:%d" % PORT)
	if not await _wait("the other player's cube didn't come", func() -> bool: return _cubes().size() == 2):
		return
	var line: Label = current_scene.get_node("Menu").find_children("*", "Label", true, false)[0]
	if not await _wait("the menu didn't show the room", func() -> bool: return Session.room != "" and line.text == "Room: " + Session.room):
		return
	print("ok: two")
	# Each stays until the other has seen both too
	var leave := Time.get_ticks_msec() + 3000
	while Time.get_ticks_msec() < leave:
		await process_frame
	quit()
`);

const env = { PURR: values.purr ? resolve(values.purr) : "", PURR_TOOLCHAINS: join(work, "toolchains") };
function start(what, seconds, args, dir = project) {
    const ran = program(values.godot, ["--headless", "--path", dir, ...args], { what, seconds, env });
    ran.ended = ran.ended.then(({ why, out, seconds: took }) => {
        const erred = out.match(/SCRIPT ERROR: .*/)?.[0];
        if (why || erred) fail(`${why ?? `${what} had a script error`}${erred ? ` (${erred})` : ""}\n${out.slice(-4000)}`);
        console.log(`${said}: ${what} (${took.toFixed(1)} s)`);
    });
    return ran;
}

await start("imported", 120, ["--import"]).ended;
await start(values.purr ? "built" : "purr fetched, and the game built", 600, ["--script", "res://tests/build_game.gd"]).ended;
const dll = { win32: "purr_embed.dll", darwin: "libpurr_embed.dylib", linux: "libpurr_embed.so" }[process.platform];
if (!existsSync(join(project, ".godot", "purr", dll))) fail(`the build left no ${dll}`);
await start("played alone: the cube moves", 60, ["--script", "res://play.gd", "--", "alone"]).ended;
const host = start("the host sees two cubes", 90, ["--script", "res://play.gd", "--", "host"]);
await host.says("ok: open").catch((error) => fail(error.message));
const joiner = start("the one who joined sees two cubes", 90, ["--script", "res://play.gd", "--", "join"]);
await Promise.all([host.ended, joiner.ended]);
await start("the arena imported", 120, ["--import"], arena).ended;
await start("the arena built", 600, ["--script", "res://tests/build_game.gd"], arena).ended;
const tested = start("testing.md's test passed", 90, ["--script", "res://tests/test_arena.gd"], arena);
await tested.ended;
if (tested.out.includes("FAIL")) fail(`testing.md's test failed\n${tested.out.slice(-4000)}`);
await start("testing.md's two machines played", 150, ["--script", "res://tests/host.gd"], arena).ended;
if (values.online) {
    const open = start("online, the host sees two cubes", 90, ["--script", "res://play.gd", "--", "host-online"]);
    await open.says(/ok: room \S+\./).catch((error) => fail(`no room opened on the relay: ${error.message}`));
    const code = open.out.match(/ok: room (\S+)\./)[1];
    const friend = start("online, the one who joined by its code sees two cubes", 90, ["--script", "res://play.gd", "--", "join-online", code]);
    await Promise.all([open.ended, friend.ended]);
}
console.log(`ok: ${said}`);
