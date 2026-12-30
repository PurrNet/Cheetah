## The web reads what changed as the page's program tells it, one block of bytes (runtime/purr_web_simulation.gd),
## and the extension reads the match's packets. Here both read each packet of the project's built
## game, in one process and no browser, the program's part by the extension, and what they give the runner is compared
## (`view_step`): every node, place, wheel, bone, owner and parent, every value of every field and
## static, by type and by bytes, and every event. A value given again though it did not change fails it too. What each
## reader took of a frame is printed, held to no number (members/pages.gd: of a crowd's).
##   godot --headless --path <project> --script res://tests/both_readers.gd -- <frames>
extends SceneTree

const STEP := 1.0 / 60.0


## The web's reader over this process's game: the page's part is the extension's
class Web extends PurrWebSimulation:
	var here: Object   # the extension's PurrSimulation
	var raw := PackedByteArray()

	func _init(simulation: Object, game: PurrSchema) -> void:
		here = simulation
		_schema = game
		_running = true

	func view() -> PackedByteArray:
		return raw

	func _shown_follow(reads: PackedByteArray) -> int:
		return 1 if here._page_follow(here.schema(), reads) else 0

	func _shown_let_go(slot: int) -> void:
		here._page_let_go(slot)

	func _shown_step() -> PackedByteArray:
		return here._page_step(raw)

	func status() -> Dictionary:
		return here.status()

	func command(type_id: int, birth: int, lineage: int, value: PackedByteArray) -> bool:
		return here.command(type_id, birth, lineage, value)


## What a reader has said so far, by entity, as each numbers its slots by itself
class Shown:
	var keys := {}         # slot: "birth:lineage"
	var nodes := {}        # key: [source, scene, part, part's root, owner]
	var parents := {}
	var places := {}       # key: [which of the step's kinds of places, its numbers]
	var wheels := {}
	var poses := {}
	var fields := {}       # key: {"component.field": value}
	var statics := {}      # "singleton.field": value
	var events := []
	var again := []        # what was given again as it was
	var given := 0

	func take(step: Array) -> void:
		for slot: int in _list(step[8]):
			for of in [nodes, parents, places, wheels, poses, fields]:
				of.erase(keys[slot])
		var spawned := _list(step[9])
		for i in range(0, spawned.size(), 8):
			var slot: int = spawned[i]
			var key := "%d:%d" % [spawned[i + 1], spawned[i + 2]] if slot >= 0 else "level %d" % spawned[i + 3]
			if slot >= 0:
				keys[slot] = key
				fields[key] = {}
			nodes[key] = [spawned[i + 3], spawned[i + 4], spawned[i + 5], _key(spawned[i + 6]), spawned[i + 7]]
		var under := _list(step[22])
		var moved_under := {}  # Those of another parent, whose place is given with it
		for i in range(0, under.size(), 2):
			moved_under[_key(under[i])] = true
		for kind: Array in [[10, 7], [12, 3], [14, 10]]:
			var slots := _list(step[kind[0]])
			for i in slots.size():
				var key := _key(slots[i])
				var stands := [kind[0], step[kind[0] + 1].slice(i * kind[1], (i + 1) * kind[1])]
				if places.get(key) == stands and not moved_under.has(key):
					again.append("the place of %s" % key)
				places[key] = stands
		var turned := _list(step[25])
		for i in turned.size():
			var stands: PackedFloat32Array = step[26].slice(i * 7, (i + 1) * 7)
			if wheels.get(_key(turned[i])) == stands:
				again.append("wheel %s" % _key(turned[i]))
			wheels[_key(turned[i])] = stands
		var owners := _list(step[16])
		for i in range(0, owners.size(), 2):
			nodes[_key(owners[i])][4] = owners[i + 1]
		for i in range(0, under.size(), 2):
			parents[_key(under[i])] = _key(under[i + 1])
		var posed := _list(step[21])
		for i in range(0, posed.size(), 3):
			poses[_key(posed[i])] = [Array(posed[i + 1]), posed[i + 2]]
		var changed := _list(step[17])
		for i in range(0, changed.size(), 4):
			_put(fields[_key(changed[i])], "%s.%s" % [changed[i + 1], changed[i + 2]], changed[i + 3])
		var said := _list(step[20])
		for i in range(0, said.size(), 3):
			_put(statics, "%s.%s" % [said[i], said[i + 1]], said[i + 2])
		events = []
		var heard := _list(step[18])
		for i in range(0, heard.size(), 7):
			events.append([str(heard[i])] + heard.slice(i + 1, i + 5) + [_key(heard[i + 5]), heard[i + 6]])

	func _put(into: Dictionary, name: String, value) -> void:
		given += 1
		if into.has(name) and var_to_bytes(into[name]) == var_to_bytes(value):
			again.append("%s, %s" % [name, var_to_str(value)])
		into[name] = value

	func _key(slot: int) -> String:
		return keys.get(slot, "none") if slot >= 0 else "none"

	static func _list(what) -> Array:
		return [] if what == null else Array(what)


var runner: PurrRunner
var schema: PurrSchema
var web: Web
var frames := 240
var shown := 0
var took: Array[PackedInt64Array] = [PackedInt64Array(), PackedInt64Array()] # Each frame after the first, by either reader
var here := Shown.new()
var there := Shown.new()
var kinds := {}         # what kinds of values were compared: "Dictionary" and how many times
var failed := false


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if not args.is_empty():
		frames = int(args[0])
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	_take_over.call_deferred()


# The game is loaded, and no frame of it has run: from here its frames are this script's, and so is the match's start,
# once the scene is there. A script of it that hears an event as it's ready has the runner ask for what the game wants
# alone, which is to come before _want
func _take_over() -> void:
	runner = root.get_node_or_null("Purr") as PurrRunner
	if runner == null or runner.simulation == null or runner.schema == null or not runner._slot_node.is_empty():
		fail("the match isn't open, or has shown a frame already: %s" % (runner.error if runner != null else "no runner"))
		return
	runner.set_process(false)
	while current_scene == null:
		await process_frame
	schema = runner.schema
	web = Web.new(runner.simulation, schema)
	runner.simulation._show_here(false)
	Session.start()
	_want(true)


# What the runner asks a packet for, of both readers: every component's values, and every type or those alone
func _want(all: bool) -> void:
	var wanted := PackedStringArray(PurrRunner.CORE_WANTED)
	var watched := PackedStringArray()
	for t: Dictionary in schema.types:
		if t.kind == "component" and not PurrRunner.CORE_WANTED.has(t.name) and not t.name.begins_with("Box") and t.name != "Animator.Animated":
			watched.append(t.name)
		if t.kind == "event":
			wanted.append(t.name)
	if schema.type_named("Animator.Animated") >= 0:
		wanted.append("Animator.Animated")
	runner.simulation.configure_view(wanted, watched, all)
	web.configure_view(wanted, watched, all)


func _process(_delta: float) -> bool:
	if web == null or failed:
		return failed
	var simulation: Object = runner.simulation
	simulation.frame(STEP, 1152.0, 648.0)
	web.raw = simulation.view()
	var began := Time.get_ticks_usec()
	var step: Array = simulation.view_step()
	var between := Time.get_ticks_usec()
	if shown > 0:
		took[0].append(between - began)
	if not step[0]:
		return fail(simulation.last_error())
	here.take(step)
	if not _brings_all(step):
		return true
	began = Time.get_ticks_usec()
	step = web.view_step()
	if shown > 0:
		took[1].append(Time.get_ticks_usec() - began)
	if not step[0]:
		return fail(web.last_error())
	there.take(step)
	if not _same():
		return true
	shown += 1
	@warning_ignore("integer_division")
	if shown == frames / 2 and not _same_wants():
		return true
	if not _checked():
		return true
	if shown < frames or not _ended() or failed:
		return failed
	var seen := []
	for kind: String in kinds:
		seen.append("%d %s" % [kinds[kind], kind])
	print("both readers: %d frames of %d nodes, %d wheels and %d statics the same, %d changes by the extension and %d by the web's (%s)" % [
		shown, here.nodes.size(), here.wheels.size(), here.statics.size(), here.given, there.given, ", ".join(seen)])
	_say_times("a frame")
	web.free()
	quit(0)
	return true


# With any change of its row the extension gives each text of it and each value that holds others, and with any static of
# a class all of them: what a script of this machine did to those is put right by that. The web
# gives what changed alone
func _brings_all(step: Array) -> bool:
	var given := {}   # what a type's row belongs to, and the type: its fields given
	var changed := Shown._list(step[17])
	for i in range(0, changed.size(), 4):
		_give(given, changed[i], str(changed[i + 1]), str(changed[i + 2]))
	var said := Shown._list(step[20])
	for i in range(0, said.size(), 3):
		_give(given, null, str(said[i]), str(said[i + 1]))
	for of: Array in given:
		for f: Dictionary in schema.type_at(of[1]).fields:
			if not given[of].has(str(f.name)) and (of[0] == null or f.kind in ["text", "list", "map", "grid", "struct"]):
				return not fail("the extension gave %s of %s and not %s, which a script may have changed" % [given[of].keys(), schema.type_at(of[1]).name, f.name])
	return true


func _give(given: Dictionary, to: Variant, cls: String, field: String) -> void:
	var type := schema.type_named(cls)
	if not schema.type_at(type).fields.any(func(f: Dictionary) -> bool: return str(f.name) == field):
		type = int(schema.type_at(type).local)
	given.get_or_add([to, type], {})[field] = true


# What either reader took of each frame since the last time this was asked
func _say_times(what: String) -> void:
	for which in 2:
		var times := took[which]
		if not times.is_empty():
			times.sort()
			@warning_ignore("integer_division")
			print("[measured] %s, read by %s: %d us, p95 %d" % [what, "the web's reader" if which else "the extension",
				times[times.size() / 2], times[times.size() * 95 / 100]])
		took[which] = PackedInt64Array()


# A test of one game's own (readers/play.gd): what else each frame has, and whether that is over
func _checked() -> bool:
	return true


func _ended() -> bool:
	return true


func _same() -> bool:
	for part: String in ["nodes", "parents", "places", "wheels", "poses", "fields", "statics"]:
		if not _equal(part, here.get(part), there.get(part)):
			return false
	if not _equal("events", here.events, there.events):
		return false
	if not there.again.is_empty():
		return not fail("the web's reader gave again what did not change: %s" % there.again[0])
	return true


# The same keys and values, each of the same type and bytes. The order of a Dictionary's keys is the readers' own here,
# and is compared where it is a value's, a map of the match
func _equal(what: String, a, b) -> bool:
	if a is Dictionary and b is Dictionary and what.count("[") < (2 if what.begins_with("fields") else 1):
		for key in a:
			if not b.has(key):
				return not fail("%s[%s] is only the extension's: %s" % [what, key, var_to_str(a[key])])
			if not _equal("%s[%s]" % [what, key], a[key], b[key]):
				return false
		for key in b:
			if not a.has(key):
				return not fail("%s[%s] is only the web's: %s" % [what, key, var_to_str(b[key])])
		return true
	if what.begins_with("fields") or what.begins_with("statics"):
		var kind := type_string(typeof(a))
		kinds[kind] = kinds.get(kind, 0) + 1
	if var_to_bytes(a) == var_to_bytes(b):
		return true
	return not fail("%s differs in frame %d:\n  extension: %s %s\n  web:       %s %s" % [
		what, shown, type_string(typeof(a)), var_to_str(a), type_string(typeof(b)), var_to_str(b)])


# With each asking for what the runner wants and no more, the packet has the same in it
func _same_wants() -> bool:
	_want(false)
	var asked := _sections(runner.simulation.view())
	runner.simulation.view_want(web._wanted_bits())
	return _equal("wants", asked, _sections(runner.simulation.view()))


func _sections(packet: PackedByteArray) -> Array:
	var said := []
	var at := PurrPacket._align8(PurrPacket.HEADER + packet.decode_u32(36) * PurrPacket.ENTITY)
	for i in packet.decode_u32(40):
		var kind := packet.decode_u32(at)
		if kind >= PurrPacket.COMPONENT and kind <= PurrPacket.SINGLETON_LOCAL:
			said.append("%s (%d, %d rows)" % [schema.type_at(packet.decode_u32(at + 4)).name, kind, packet.decode_u32(at + 8)])
		at = PurrPacket._align8(at + PurrPacket.SECTION + packet.decode_u32(at + 16))
	return said


func fail(reason: String) -> bool:
	printerr("FAIL: " + reason)
	failed = true
	quit(1)
	return true
