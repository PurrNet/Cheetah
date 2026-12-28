// The shooter of docs/pages/shooter.md in a project of its own, taken through the commands of docs/pages/testing.md: imported,
// built, tested by that page's test (ARENA PASS) and one that shoots a second player three times for a point, and played for 60
// frames, each run from an empty cache. Godot 4.7.2 can crash on Windows as it unloads scripts that name each other's types, after
// all it was asked is done, so every exit code counts, and the page's scripts may not name each other in a circle.
//
//   node godot/tests/docs_shooter.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder> [--runs 3]

import { cpSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { parseArgs } from "node:util";
import { run as program } from "../../tools/test_program.mjs";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, purr: { type: "string" },
    runs: { type: "string", default: "3" }, "keep-going": { type: "boolean" } } });
let failed = 0;
function fail(message) {
    console.error(`godot docs shooter: FAILED: ${message}`);
    failed++;
    if (!values["keep-going"]) process.exit(1); // --keep-going: how often it fails, over many runs
}
for (const needed of ["godot", "addon", "work", "purr"]) if (!values[needed]) { fail(`--${needed} is needed`); process.exit(1); }

const page = (slug) => readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", "..", "docs", "pages", `${slug}.md`), "utf8").replaceAll("\r\n", "\n");
/** The page's Godot files: its scripts as it shows them, and the scenes tools/docs.mjs builds them with. */
const files = Object.fromEntries([...page("shooter").matchAll(/^```(?:gdscript|tscn) godot (?:support )?file=(\S+)[^\n]*\n([^]*?)^```$/gm)].map((m) => [m[1], m[2]]));
const scripts = Object.keys(files).filter((name) => name.endsWith(".gd"));
if (!files["main.tscn"] || scripts.length < 4) { fail(`docs/pages/shooter.md has only ${Object.keys(files).join(", ")}`); process.exit(1); }
// The HUD, which the page's reader adds to the scene
files["main.tscn"] = files["main.tscn"].replace("\n[node name=\"Main\"", "[ext_resource type=\"Script\" path=\"res://hud.gd\" id=\"hud\"]\n\n[node name=\"Main\"")
    + `\n[node name="Hud" type="CanvasLayer" parent="." node_paths=PackedStringArray("scores", "health")]
script = ExtResource("hud")
scores = NodePath("Scores")
health = NodePath("Health")

[node name="Scores" type="Label" parent="Hud"]

[node name="Health" type="Label" parent="Hud"]

[node name="Other" parent="." instance=ExtResource("2")]
transform = Transform3D(1, 0, 0, 0, 1, 0, 0, 0, 1, -6, 1, -10)
`; // ...and a second player, in front of the first one's place
const duel = `extends SceneTree

const Kit := preload("test_kit.gd")


func _initialize() -> void:
	change_scene_to_file("res://main.tscn")
	Session.start()   # The start flags are for the game, not for a test
	_run.call_deferred()


func _wait(what: String, ready: Callable) -> void:
	var late: String = await Kit.until(what, ready, 120.0)
	if late != "":
		printerr("FAIL: " + late)
		quit(1)
		while true:   # (the program ends with this frame)
			await process_frame


func _me() -> Array:
	return Simulated.find_all(load("res://player.gd")).filter(func(p: Node) -> bool: return p.get("is_owner"))


func _press(down: bool) -> void:
	var event := InputEventKey.new()
	event.physical_keycode = KEY_SPACE
	event.pressed = down
	Input.parse_input_event(event)
	# Now, not with the next frame: this one may still run ticks (a stalled one several), and a key let go and pressed again
	# with no tick between is one press to the match
	Input.flush_buffered_events()


func _run() -> void:
	await _wait("the player", func() -> bool: return current_scene != null and Match.tick > 5 and _me().size() == 1)
	var other := current_scene.get_node("Other")
	for left: int in [2, 1, 3]:     # the third hit brings it back with 3
		_press(true)
		await _wait("a hit that leaves %d" % left, func() -> bool: return other.get("health") == left)
		_press(false)
		var up := Match.tick + 3
		await _wait("a tick with the key up", func() -> bool: return Match.tick > up)
	await _wait("a point for the shooter", func() -> bool: return _me()[0].get("score") == 1)
	print("DUEL PASS")
	quit()
`;
const tests = Object.fromEntries([...page("testing").matchAll(/^```gdscript\n# tests\/(build_game|test_arena)\.gd\n([^]*?)^```$/gm)].map((m) => [`${m[1]}.gd`, m[2]]));
if (Object.keys(tests).length !== 2) { fail("docs/pages/testing.md shows no build_game.gd and test_arena.gd"); process.exit(1); }

// Which scripts each one names, past its comments and texts: by class_name
const classes = new Map(scripts.map((name) => [/^class_name (\w+)/m.exec(files[name])?.[1], name]).filter(([name]) => name));
const names = new Map(scripts.map((name) => {
    const code = files[name].replace(/"(?:[^"\\\n]|\\.)*"|#[^\n]*/g, "");
    return [name, [...classes].filter(([type, file]) => file !== name && new RegExp(`\\b${type}\\b`).test(code)).map(([, file]) => file)];
}));
const circle = (at, path) => path.includes(at) ? [...path.slice(path.indexOf(at)), at] : names.get(at).map((next) => circle(next, [...path, at])).find((found) => found);
const round = scripts.map((name) => circle(name, [])).find((found) => found);
if (round) fail(`the page's scripts name each other in a circle: ${round.join(" -> ")}`);
else console.log("ok: none of the page's scripts name each other in a circle");

const work = resolve(values.work), project = join(work, "shooter");
const env = { PURR: resolve(values.purr), PURR_TOOLCHAINS: join(work, "toolchains") };
/** Runs Godot in the project, and says how it ended if that isn't well. */
async function run(what, seconds, args, wants = "") {
    const { out, why, seconds: took } = await program(values.godot, ["--headless", "--path", project, ...args], { what, seconds, env });
    const bad = out.split(/\r?\n/).find((line) => /(ERROR|WARNING): /.test(line) && !line.includes("Cannot instantiate C# script")
        && !line.includes("Unable to start the timer because it's not inside the scene tree") // a Godot .NET's own (menu_scene.mjs)
        && !/editor_settings-[\d.]+\.tres/.test(line)); // every editor's one file of settings, as another editor writes it
    const wrong = why ?? (bad ? `${what} said: ${bad}` : !out.includes(wants) ? `${what} didn't say ${wants}` : "");
    if (wrong) fail(`${wrong}\n${out.slice(-3000)}`);
    else console.log(`ok: ${what} (${took.toFixed(1)} s)`);
}

rmSync(project, { recursive: true, force: true });
mkdirSync(join(project, "tests"), { recursive: true });
cpSync(resolve(values.addon), join(project, "addons", "purr"), { recursive: true });
for (const [file, text] of Object.entries(files)) writeFileSync(join(project, file), text);
for (const [file, text] of Object.entries({ ...tests, "duel.gd": duel })) writeFileSync(join(project, "tests", file), text);
cpSync(new URL("test_kit.gd", import.meta.url), join(project, "tests", "test_kit.gd"));
const key = (name, code) => `${name}={
"deadzone": 0.5,
"events": [Object(InputEventKey,"resource_local_to_scene":false,"resource_name":"","device":-1,"window_id":0,"alt_pressed":false,"shift_pressed":false,"ctrl_pressed":false,"meta_pressed":false,"pressed":false,"keycode":0,"physical_keycode":${code},"key_label":0,"unicode":0,"location":0,"echo":false,"script":null)
]
}
`;
writeFileSync(join(project, "project.godot"), `config_version=5

[application]

config/name="Shooter"
run/main_scene="res://main.tscn"

[autoload]

Purr="*res://addons/purr/runtime/purr_runner.gd"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg")

[input]

${key("move_left", 65)}${key("move_right", 68)}${key("move_forward", 87)}${key("move_back", 83)}${key("fire", 32)}`);
const runs = Number(values.runs);
for (let i = 1; i <= runs; i++) {
    // As on a CI machine with an empty cache; the page's own first step
    rmSync(join(project, ".godot"), { recursive: true, force: true });
    mkdirSync(join(project, ".godot"), { recursive: true });
    writeFileSync(join(project, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");
    await run(`${i} of ${runs}: imported`, 900, ["--import"]);
    await run(`${i} of ${runs}: built`, 900, ["--script", "res://tests/build_game.gd"]);
    await run(`${i} of ${runs}: tested`, 900, ["--script", "res://tests/test_arena.gd"], "ARENA PASS");
    await run(`${i} of ${runs}: three hits and a point`, 900, ["--script", "res://tests/duel.gd"], "DUEL PASS");
    await run(`${i} of ${runs}: played`, 900, ["--quit-after", "60"]);
}
if (failed) process.exit(1);
console.log("ok: godot docs shooter");
