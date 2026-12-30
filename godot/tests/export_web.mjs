// Getting started's game exported by Godot for the web and played in a headless browser from a server on this computer:
// what GDScript asks of the page's program (purr_web_simulation.gd) before it has loaded and after, by time travel, and a
// component's rows (Purr.find_all), one nothing had asked for before among them, and packets, given back as another
// player's. Last, what it hears when the program stops.
// Exported for release and for debug, whose program alone times its systems for the debugger's Cheetah tab.
//
//   node godot/tests/export_web.mjs --godot <console executable> --addon <the built addon> --purr <purr command>
//       --templates <folder of the same Godot's export templates> --work <folder> [--browser <chrome or edge>]
import { existsSync, mkdirSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { parseArgs } from "node:util";
import { folder, run, serve } from "../../tools/test_program.mjs";
import { resolveBrowser } from "../../web/tests/browser.mjs";
import { openPage } from "../../web/tests/live_page.mjs";
import { firstGame, webPreset } from "./first_project.mjs";

const { values } = parseArgs({ options: Object.fromEntries(["godot", "addon", "templates", "work", "purr", "browser"].map((name) => [name, { type: "string" }])) });
function fail(message) {
    console.error(`godot web export: FAILED: ${message}`);
    process.exit(1);
}
for (const needed of ["godot", "addon", "templates", "work", "purr"]) if (!values[needed]) fail(`--${needed} is needed`);
const work = resolve(values.work), project = join(work, "project"), out = join(work, "web");
firstGame(project, resolve(values.addon), fail);
webPreset(project, resolve(values.templates));
const settings = join(project, "project.godot");
writeFileSync(settings, `${readFileSync(settings, "utf8").replace("[autoload]\n", '[autoload]\n\nWebTravel="*res://web_travel.gd"\n')}
[cheetah]

hosting_mode=0
`);
writeFileSync(join(project, "web_wave.gd"), `class_name WebWave
extends MatchPacket

var number: int
var words: String
var data: PackedByteArray
`);
writeFileSync(join(project, "web_travel.gd"), `extends Node

var _waves := []
var _step := 0
var _timing := false


# A match of the page's own: its start flags would join one
func _enter_tree() -> void:
	get_tree().node_added.connect(func(node: Node) -> void:
		if node is PurrRunner:
			node.arguments = PackedStringArray(["--start"]))


func _process(_delta: float) -> void:
	var runner := get_node_or_null("/root/Purr") as PurrRunner
	if runner == null or runner.simulation == null:
		return
	if runner.error != "" and _step >= 4:
		return _say("played" if runner.error.begins_with("Purr: ") and "memory" in runner.error else "stopped, and it says: " + runner.error)
	if runner.error != "":
		return _say("the match didn't run: " + runner.error)
	var travel := runner.travel()
	if _step == 0:
		# The page's program is still loading: what's said now is kept for it
		if not travel.is_empty():
			return _say("the program was there on the match's first frame, so nothing was said before it")
		runner.set_time_travel(20.0)
		_step = 1
	elif _step == 1 and not travel.is_empty() and not _timing:
		if not runner.simulation.profile_window(0.0).is_empty():
			return _say("something was timed before anything asked for it")
		runner.simulation.profile(true)
		_timing = true
	elif _step == 1 and int(travel.get("last", 0)) >= 60:
		var wrong := _times(runner)
		if wrong != "":
			return _say(wrong)
		# Nothing asks for the players' class, until find_all does in the middle of this frame
		runner._watched_set.erase("Mover")
		runner._sync_view_want()
		_step = 2
	elif _step == 2:
		if not runner.simulation.component_bytes(runner.schema.type_named("Mover"), 0).is_empty():
			return _say("the players' class is in the packet before anything asks for it")
		var wrong := _rows(runner)
		if wrong == "":
			wrong = _sends()
		if wrong != "":
			return _say(wrong)
		_step = 3
	elif _step == 3:
		var wrong := _rows(runner)
		if wrong != "":
			return _say("a frame later, " + wrong)
		if _waves != [[2, 7, "h\u00eby", PackedByteArray([1, 2, 0, 255])]]:
			return _say("one packet was sent, and what was heard is %s" % [_waves])
		if not runner.pause() or not runner.show_tick(30):
			return _say("tick 30 isn't shown: %s" % travel)
		travel = runner.travel()
		if travel.shown != 30 or not travel.paused or travel.hash == "0000000000000000":
			return _say("shown tick 30, and travel() says %s" % travel)
		if not runner.resume() or runner.travel().paused:
			return _say("the match doesn't resume: %s" % runner.travel())
		# A fault in the game's program: a call that reads past its memory
		JavaScriptBridge.eval("window.Purr.host.ask('replay', 0x7ffffff0, 4096)", true)
		_step = 4
	elif _step >= 4:
		_step += 1
		if _step == 10:
			_say("the page's program stopped, and nothing says so")


# Where the match's time went, which a debug export's program says, and a release's has nothing of
func _times(runner: PurrRunner) -> String:
	var all := PurrProfile.read(runner.simulation.profile_window(0.0))
	if JavaScriptBridge.eval("location.search") != "?debug":
		return "a release export's page has times: %s" % all if not all.is_empty() else ""
	if all.is_empty() or all.ticks < 20 or all.systems.is_empty():
		return "a debug export's page has no times of its match: %s" % all
	if not all.systems.any(func(row: Dictionary) -> bool: return row.name == "Mover._move" and row.file.ends_with("mover.gd")) \\
			or not all.summary.contains("a tick"):
		return "no method of mover.gd is timed: %s" % all
	runner.simulation.profile(false)
	runner.simulation.profile_clear()
	all = PurrProfile.read(runner.simulation.profile_window(0.0))
	return "after Clear there are %d ticks" % all.ticks if not all.is_empty() and all.ticks > 0 else ""


# What Purr.find_all gives of the one player there is, by column and whole
func _rows(runner: PurrRunner) -> String:
	var speeds := PackedFloat32Array()
	var places := PackedVector3Array()
	var bits := PackedByteArray()
	var movers := runner.find_all("Mover")
	if movers.copy_to(speeds, "speed") != 1 or speeds != PackedFloat32Array([5.0]):
		return "the players' speeds are %s, not [5]" % speeds
	if movers.copy_to(bits, "speed") != 1 or bits != speeds.to_byte_array():
		return "a speed's bytes are %s" % bits
	var stands := runner.find_all("Transform")
	var count := stands.copy_to(places, "localPosition")
	if count < 1 or places.size() != count:
		return "%d places of %d Transforms" % [places.size(), count]
	var read := []
	stands.read(func(bytes: PackedByteArray, stride: int) -> void: read.append_array([bytes.size(), stride, bytes]))
	if read[0] != count * read[1] or runner.schema.type_at(runner.schema.type_named("Transform")).size != read[1]:
		return "%d bytes of %d Transforms of %d each" % [read[0], count, read[1]]
	var at := int(stands._layout.get_slice("localPosition:float3@", 1).get_slice(",", 0))
	for i in count:
		if places[i] != Vector3(read[2].decode_float(i * read[1] + at), read[2].decode_float(i * read[1] + at + 4), read[2].decode_float(i * read[1] + at + 8)):
			return "place %d by itself and in its row" % i
	return ""


# A page plays alone, so what it sends comes back as player 2's
func _sends() -> String:
	JavaScriptBridge.eval("""(() => {
		const host = window.Purr.host, send = host.sendPacket, next = host.packetNext, came = [];
		host.sendPacket = (type, players, bytes) => {
			const sent = send(type, players, bytes);
			if (sent && !players) came.push([type, bytes.slice()]);
			return sent;
		};
		host.packetNext = () => {
			if (!came.length) return next();
			const [type, bytes] = came.shift(), out = new Uint8Array(8 + bytes.length);
			new Uint32Array(out.buffer, 0, 2).set([2, type]);
			out.set(bytes, 8);
			return out;
		};
	})()""", true)
	Session.subscribe(WebWave, _heard)
	var wave := WebWave.new()
	wave.number = 7
	wave.words = "h\u00eby"
	wave.data = PackedByteArray([1, 2, 0, 255])
	if not Session.send_packet(wave):
		return "a packet wasn't sent"
	if not Session.send_packet(wave, []) or not Session.send_packet(wave, [2]):
		return "a packet to nobody, or to one player, wasn't taken"
	wave.words = "x".repeat(600)
	return "a packet of over 600 bytes was sent" if Session.send_packet(wave) else ""


func _heard(sender: int, wave: WebWave) -> void:
	_waves.append([sender, wave.number, wave.words, wave.data])


func _say(what: String) -> void:
	JavaScriptBridge.eval("window.webTravel = %s" % JSON.stringify(what), true)
	set_process(false)
`);
async function godot(...args) {
    const { why, out: said } = await run(values.godot, ["--headless", "--path", project, ...args], { what: args[0], seconds: 300, env: { PURR: resolve(values.purr) } });
    if (why) fail(`${why}:\n${said.slice(-5000)}`);
}
await godot("--import");
for (const kind of ["release", "debug"]) {
    rmSync(out, { recursive: true, force: true });
    mkdirSync(out, { recursive: true });
    await godot(`--export-${kind}`, "Web");
    if (!existsSync(join(out, "index.html"))) fail(`the ${kind} export left no index.html`);
    const server = await serve(folder(out));
    const page = await openPage(resolveBrowser(values.browser), work, `web-export-${kind}`);
    try {
        await page.go(`${server.url}?${kind}`);
        const said = await page.until("the game plays and its travel is checked", "window.webTravel", 60);
        if (said !== "played") throw new Error(said);
        console.log(`godot web export, ${kind}: played, its rows and its times read, packets sent and heard, paused, shown at tick 30 and resumed, and stopped for a fault that is said`);
    } catch (error) {
        await page.shot(join(work, "failed.png")).catch(() => {});
        console.error(`godot web export, ${kind}: FAILED: ${error.message}\n${page.said.join("\n")}`);
        process.exitCode = 1;
    } finally {
        await page.close();
        await server.close();
    }
}
