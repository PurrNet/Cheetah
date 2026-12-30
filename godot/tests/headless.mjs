// A project set up with no editor, as a developer's CI or an agent does it, held to a clean console: the plugin turned
// on in project.godot and no `Purr` autoload, the game built by a script, a test that adds the main scene itself, a
// run, the editor. Every launch ends with no script error, no leak at exit and no message for a cause that isn't
// there. The project has two simulated scripts ordered against one another, a field made by its initialiser
// (`Label.new()`), and a class_name for each of the addon's inner classes, which don't name each other in a circle. Then a
// copy of the addon unpacked inside the addon is said, with what to delete.
//
//   node godot/tests/headless.mjs --godot <Godot console executable> --addon <the addon> --purr <purr> --work <folder>

import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { parseArgs } from "node:util";
import { run as program } from "../../tools/test_program.mjs";

const { values } = parseArgs({ options: { godot: { type: "string" }, addon: { type: "string" }, work: { type: "string" }, purr: { type: "string" } } });
const said = "godot headless";
function fail(message) {
    console.error(`${said}: FAILED: ${message}`);
    process.exit(1);
}
for (const needed of ["godot", "addon", "work", "purr"]) if (!values[needed]) fail(`--${needed} is needed`);
const work = resolve(values.work), project = join(work, "project"), twice = join(work, "twice");
const addon = resolve(values.addon);

// The inner classes of a script that name each other in a circle, which Godot 4.5.2 crashed on in 5 of 100 runs as it quit
function circle(code) {
    const parts = code.replaceAll("\r", "").replace(/"(?:[^"\\\n]|\\.)*"|#[^\n]*/g, "").split(/^class (\w+)/m), classes = new Map();
    for (let i = 1; i < parts.length; i += 2) classes.set(parts[i], parts[i + 1].split(/^(?=\S)/m)[0]); // (its own lines)
    const names = (name) => [...classes.keys()].filter((other) => other !== name && new RegExp(`(?<![\\w.])${other}\\b`).test(classes.get(name)));
    const from = (at, path) => path.includes(at) ? [...path.slice(path.indexOf(at)), at] : names(at).map((next) => from(next, [...path, at])).find(Boolean);
    return [...classes.keys()].map((name) => from(name, [])).find(Boolean);
}
if (circle("class A:\n\tvar b: B\n\n\nclass B extends C:\n\tpass\n\n\nclass C:\n\tvar a := A.new()\n")?.join() !== "A,B,C,A") fail("a circle isn't found");

// The addon's inner classes, each a name a project may give its own class, but for those the addon gives a class of its
// own (Match): a project's second one is Godot's own error
const inner = new Set(), taken = new Set();
(function look(dir) {
    for (const entry of readdirSync(dir, { withFileTypes: true })) {
        const path = join(dir, entry.name);
        if (entry.isDirectory()) look(path);
        else if (entry.name.endsWith(".gd")) {
            const text = readFileSync(path, "utf8");
            for (const m of text.matchAll(/^\s*class _?([A-Z][A-Za-z0-9]*)/gm)) inner.add(m[1]);
            for (const m of text.matchAll(/^class_name (\w+)/gm)) taken.add(m[1]);
            const round = circle(text);
            if (round) fail(`${path}: its inner classes name each other in a circle: ${round.join(" -> ")}`);
        }
    }
})(addon);
for (const name of taken) inner.delete(name);
if (inner.size < 10) fail(`found only ${inner.size} inner classes in ${addon}`);

rmSync(work, { recursive: true, force: true });
mkdirSync(join(project, "addons"), { recursive: true });
mkdirSync(join(project, "mine"));
cpSync(addon, join(project, "addons", "purr"), { recursive: true });
for (const name of inner) writeFileSync(join(project, "mine", `${name.toLowerCase()}.gd`), `class_name ${name}\nextends RefCounted\n`);
const files = {
    // Spawner already names Ball. Put the ordering edge there too.
    "ball.gd": `class_name Ball
extends SimulatedIdentity2D

var steps := 0


func half(x: int) -> int:
	return x


#@simulate
func _step(_delta: float) -> void:
	steps += half(1)
	position += Vector2(1, 0)
`,
    "spawner.gd": `class_name Spawner
extends SimulatedIdentity2D

@export var ball_scene: PackedScene
var ticks := 0


#@simulate @before(Ball)
func _count(_delta: float) -> void:
	ticks += 1


#@on(Simulated.player_joined)
func _joined(player: int) -> void:
	var made := ball_scene.instantiate() as Ball
	made.give_ownership(player)
	add_child(made)
`,
    // Not simulated: nodes its fields make, which the build's look at the scene makes too
    "hud.gd": `extends CanvasLayer

var _label := Label.new()
var _sounds: Array = [AudioStreamPlayer.new()]


func _ready() -> void:
	add_child(_label)
	for s: Node in _sounds:
		add_child(s)
`,
    "main.tscn": `[gd_scene load_steps=5 format=3]

[ext_resource type="Script" path="res://ball.gd" id="1"]
[ext_resource type="Script" path="res://spawner.gd" id="2"]
[ext_resource type="PackedScene" path="res://ball.tscn" id="3"]
[ext_resource type="Script" path="res://hud.gd" id="4"]

[node name="Main" type="Node2D"]

[node name="Ball" type="Node2D" parent="."]
script = ExtResource("1")

[node name="Spawner" type="Node2D" parent="."]
script = ExtResource("2")
ball_scene = ExtResource("3")

[node name="Hud" type="CanvasLayer" parent="."]
script = ExtResource("4")
`,
    "material.tres": `[gd_resource type="CanvasItemMaterial" format=3]

[resource]
blend_mode = 0
`,
    "ball.tscn": `[gd_scene load_steps=3 format=3]

[ext_resource type="Material" path="res://material.tres" id="2"]

[ext_resource type="Script" path="res://ball.gd" id="1"]

[node name="Ball" type="Node2D"]
material = ExtResource("2")
script = ExtResource("1")
`,
    // No [autoload]: the plugin adds it when the editor opens the project, and the build when it runs
    "project.godot": `config_version=5

[application]

config/name="Headless"
run/main_scene="res://main.tscn"

[editor_plugins]

enabled=PackedStringArray("res://addons/purr/plugin.cfg")
`,
    "build_game.gd": `extends SceneTree


func _initialize() -> void:
	# A mapped warning must not hide an unlocated compiler failure in the headless callback.
	var cs := PurrBuildCSharp.new()
	var said := '{"event":"message","severity":"warning","code":"PCS0001","file":"Ball.cs","line":1,"column":2,"text":"warning only","shown":"Ball.cs(1,2): warning PCS0001: warning only"}'
	if cs._compiler_result(PurrBuild.Said.read(1, said + "\\nfailed to load assembly"), "dotnet") or cs.diagnostics.size() != 2 or cs.diagnostics[1].severity != "error" or not cs.diagnostics[1].message.contains("failed to load assembly"):
		printerr("FAIL: missing compiler error")
		quit(1)
		return
	var lines := PurrDock._headless_lines(false, cs.diagnostics, cs.output)
	if lines.size() != 2 or lines[0] != "Ball.cs:1:2: warning PCS0001: warning only" or not lines[1].contains("failed to load assembly"):
		printerr("FAIL: hidden compiler output")
		quit(1)
		return
	cs.diagnostics.pop_back()
	lines = PurrDock._headless_lines(false, cs.diagnostics, "unmapped failure")
	if lines.size() != 2 or not lines[1].contains("unmapped failure"):
		printerr("FAIL: warning hid the build failure")
		quit(1)
		return
	cs.diagnostics.clear()
	said = '{"event":"message","severity":"error","code":"PCS0523","file":"%s","line":108,"column":24,"text":"cannot copy","shown":"Vault.cs(108,24): error PCS0523: cannot copy"}' % ProjectSettings.globalize_path("res://Vault.cs")
	cs._compiler_result(PurrBuild.Said.read(1, said), "dotnet")
	lines = PurrDock._headless_lines(false, cs.diagnostics, cs.output)
	if lines.size() != 1 or lines[0] != "res://Vault.cs:108:24: error PCS0523: cannot copy":
		printerr("FAIL: missing source location or duplicate compiler error")
		quit(1)
		return
	var build := PurrBuild.new()
	var ok := build.run(true)
	for problem in build.diagnostics:
		printerr(PurrDock.line_of(problem))
	if ok and build.diagnostics.is_empty() and OS.get_cmdline_user_args().has("continue"):
		_continue_after_build()
		return
	if root.has_node("Purr"):
		root.get_node("Purr").tree_exiting.connect(_check_shutdown)
	quit(0 if ok and build.diagnostics.is_empty() else 1)


func _check_shutdown() -> void:
	if root.get_node("Purr").simulation != null:
		push_error("A build that quit in _initialize opened a match")
	else:
		print("ok: no match during shutdown")


func _continue_after_build() -> void:
	for i in 3:
		await process_frame
	var runner := root.get_node("Purr") as PurrRunner
	if runner.simulation == null or not runner.simulation.is_running():
		quit(1)
		return
	print("ok: running after build")
	quit()
`,
    // The page's test recipe: the main scene added under the root, the match waited for
    "test.gd": `extends SceneTree


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var main: Node = (load("res://main.tscn") as PackedScene).instantiate()
	root.add_child(main)
	Session.start()
	var late: String = await preload("res://test_kit.gd").until("thirty ticks", func() -> bool: return Match.tick >= 30)
	var ball: Ball = main.get_node("Ball")
	if ball.steps < 20 or current_scene != main:
		printerr("FAIL: the main scene added by the test isn't in the match: tick %d, steps %d. %s" % [Match.tick, ball.steps, late])
		quit(1)
		return
	print("ok: bound")
	quit()
`,
    // Files changed by another program (git, a text editor) while Godot has what they were, as an editor open meanwhile has:
    // the scene itself, and one it only names
    "outside.gd": `extends SceneTree


func _initialize() -> void:
	var main: PackedScene = load("res://main.tscn")   # ...held, with all it names
	for change: Array in [["main.tscn", "[node name=\\"Spawner\\" type=\\"Node2D\\" parent=\\".\\"]\\n", "position = Vector2(41, 7)\\n", "41.0, 7.0"],
			["ball.tscn", "[node name=\\"Ball\\" type=\\"Node2D\\"]\\n", "scale = Vector2(3, 5)\\n", "3.0, 5.0"]]:
		var path: String = "res://" + change[0]
		var was := FileAccess.get_file_as_string(path)
		_write(path, was.replace(change[1], change[1] + change[2]))
		var built := PurrBuild.new().run(true)
		_write(path, was)
		if not built or not FileAccess.get_file_as_string(PurrBuild.SOURCE + "/game.purr").contains(change[3]):
			printerr("FAIL: the game is built of the %s Godot had, not of the file" % change[0])
			quit(1)
			return
	if not PurrBuild.new().run(true) or main == null:
		quit(1)
		return
	print("ok: built of the files")
	quit()


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()
`,
    // A test that forgets the main scene
    "forgets.gd": `extends SceneTree

var frames := 0


func _process(_delta: float) -> bool:
	frames += 1
	return frames > 200
`,
};
for (const [name, text] of Object.entries(files)) writeFileSync(join(project, name), text);
cpSync(new URL("test_kit.gd", import.meta.url), join(project, "test_kit.gd"));
// Godot 4.7.2's import faults on an extension it finds meanwhile
mkdirSync(join(project, ".godot"));
writeFileSync(join(project, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\n");

const env = { PURR: resolve(values.purr), PURR_TOOLCHAINS: join(work, "toolchains") };
const unclean = [/SCRIPT ERROR: .*/, /ERROR: .*/, /.*leaked at exit.*/, /.*still in use at exit.*/, /WARNING: .*/];

// Runs Godot in `where`; `says` the lines it must print, `allowed` an error or warning it is meant to say
async function run(what, seconds, where, args, { says = [], allowed = [], code = 0 } = {}) {
    const ended = await program(values.godot, ["--headless", "--path", where, ...args], { what, seconds, env }), { out } = ended;
    if (ended.code !== code) fail(`${ended.why ?? `${what} ended with 0, not ${code}`}\n${out.slice(-4000)}`);
    for (const line of out.split(/\r?\n/)) {
        if (allowed.some((a) => line.includes(a))) continue;
        if (/editor_settings-[\d.]+\.tres/.test(line)) continue; // Every editor's one file, as another editor writes it
        for (const bad of unclean) if (bad.test(line)) fail(`${what} said: ${line}\n${out.slice(-4000)}`);
    }
    for (const words of says) if (!out.includes(words)) fail(`${what} didn't say "${words}"\n${out.slice(-4000)}`);
    console.log(`${said}: ${what} (${ended.seconds.toFixed(1)} s)`);
    return out;
}

const noAutoload = "the project has no Purr autoload";
await run("imported", 120, project, ["--import"]);
// The import's editor may turn the plugin on, which adds the autoload, or quit first: the run before a build is
// of the project as it was written
writeFileSync(join(project, "project.godot"), files["project.godot"]);
await run("run before a build: the missing autoload said, not the plugin", 60, project, ["--quit-after", "30"],
    { says: [noAutoload], allowed: [noAutoload, "push_error"] });
await run("built by a script, a field's node freed", 600, project, ["--script", "res://build_game.gd"]);
if (!readFileSync(join(project, "project.godot"), "utf8").includes('Purr="*res://addons/purr/runtime/purr_runner.gd"'))
    fail("the build didn't add the Purr autoload to project.godot");
// Only a subsequent build has the autoload already present. A crash after the marker must still fail the run.
// Nothing changed, so what it lowers is left as it is on disk: purr sees at once that the game is built
const written = () => ["game.purr", "game.purr.map"].map((name) => statSync(join(project, ".godot", "purr", "src", name)).mtimeMs);
const before = written();
await run("rebuild then quit", 600, project, ["--script", "res://build_game.gd"], { says: ["ok: no match during shutdown"] });
if (written().join() !== before.join()) fail("a build of an unchanged project wrote its Purr again");
await run("rebuild then continue", 600, project, ["--script", "res://build_game.gd", "--", "continue"], { says: ["ok: running after build"] });
await run("scenes changed outside Godot", 600, project, ["--script", "res://outside.gd"], { says: ["ok: built of the files"] });
await run("a test that adds the main scene: its nodes are the match's", 60, project, ["--script", "res://test.gd"], { says: ["ok: bound"] });
// The test is ended as it waits for the match. Godot before 4.6 doesn't free what waits then, and says so
const [, minor] = /^4\.(\d+)/.exec(spawnSync(values.godot, ["--version"], { encoding: "utf8", windowsHide: true }).stdout) ?? [];
const waits = Number(minor) < 6 ? ["ObjectDB instances leaked at exit", "resources still in use at exit"] : [];
// A plain test can change independently. Same-size edits to baked inputs must stop the process.
writeFileSync(join(project, "test.gd"), files["test.gd"] + "# another assertion could go here\n");
await run("edited test", 60, project, ["--script", "res://test.gd"], { says: ["ok: bound"] });
for (const [file, edit] of [
    ["material.tres", files["material.tres"].replace("mode = 0", "mode = 1")],
    ["ball.gd", files["ball.gd"].replace("half(1)", "half(0)")],
    ["main.tscn", files["main.tscn"].replace('name="Ball"', 'name="Boll"')],
    ["ball.tscn", files["ball.tscn"].replace('name="Ball"', 'name="Boll"')],
]) {
    const stale = `stale simulation (res://${file})`;
    writeFileSync(join(project, file), edit);
    const output = await run(`edited ${file}`, 60, project, ["--script", "res://test.gd"],
        { code: 1, says: [stale, "Rebuild with tests/build_game.gd"], allowed: [stale, "push_error", ...waits] });
    if (output.includes("ok: bound")) fail("opened a stale match");
    writeFileSync(join(project, file), files[file]);
}
const missing = "isn't in the tree, so none of its simulated nodes are in the match";
await run("a test that forgets the main scene: said, with the fix", 60, project, ["--script", "res://forgets.gd"],
    { says: [missing, 'get_tree().root.add_child(load("res://main.tscn").instantiate())'], allowed: [missing, "push_warning"] });
await run("played", 60, project, ["--quit-after", "120"]);
await run("the editor", 180, project, ["--editor", "--quit-after", "200"]);

// Move the helper by a line and check the diagnostic against the edited file.
const edited = files["ball.gd"].replace("func half", "\nfunc half");
writeFileSync(join(project, "ball.gd"), edited);
await run("reimport after a script edit", 120, project, ["--import"]);
const broken = edited.replace("steps += half(1)", "steps += half(1)\n\thit(self)")
    + "\n\nfunc hit(from: Ball) -> void:\n\tif from.fires():\n\t\tsteps = 0\n\n\nfunc fires() -> bool:\n\treturn Input.is_action_pressed(\"ui_accept\")\n";
writeFileSync(join(project, "ball.gd"), broken);
const bad = await run("a problem purr finds", 600, project, ["--script", "res://build_game.gd"],
    { code: 1, allowed: ["ball.gd:"], says: ["'Ball.fires' uses its player's input", "ok: no match during shutdown"] });
const named = bad.split(/\r?\n/).find((line) => /ball\.gd:\d+/.test(line)) ?? "";
if (!named.startsWith("res://ball.gd:")) fail(`the problem should be at res://ball.gd, and was said as: ${named}`);

// The addon unpacked into itself: what to delete is said
cpSync(project, twice, { recursive: true });
cpSync(addon, join(twice, "addons", "purr", "purr"), { recursive: true });
writeFileSync(join(twice, ".godot", "extension_list.cfg"), "res://addons/purr/purr.gdextension\nres://addons/purr/purr/purr.gdextension\n");
const copies = "Keep res://addons/purr and delete res://addons/purr/purr";
// Godot says its own errors of the second extension: what matters is that the addon says what to delete
const out = await run("the addon twice", 120, twice, ["--editor", "--quit-after", "60"], { allowed: [""] });
if (!out.includes(copies)) fail(`the addon twice didn't say "${copies}"\n${out.slice(-4000)}`);
console.log(`ok: ${said}`);
