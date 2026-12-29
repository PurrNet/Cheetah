## Test-only (purr_godot_csharp_readers): both_readers.gd over a game with a field of each kind (Holder.cs), whose
## values are also held to what the match put there, since both readers could be wrong alike. Then the way back: a
## command's values and a worker's, laid out by the web's PurrSchema.encode, against the extension's, and a worker's by
## the C# half (Asked.cs).
extends "res://tests/both_readers.gd"

const RUBY := 200
const JADE := 1
const FAR := 40000

var holder := ""     # each node's "birth:lineage"
var friend := ""
var sent := 0
var takes := []      # each Taken the match sent back: its fields
var works := {}      # work: [the worker's name, its value, how its list is given]
var worked := 0
var tried := 0
var by_csharp: Object   # Asked.cs, once it has asked
var came := false


static func _made(count: int) -> Dictionary:
	return {"Gem": RUBY if count % 2 == 0 else JADE, "Zone": FAR, "Cut": count % 3 == 0, "Count": count, "At": Vector3(count, 0.5, -1)}


# What Holder.Fill and the fields' own values are, of those Change leaves alone
func _stays() -> Dictionary:
	var of := friend.split(":")
	var other := {"birth": int(of[0]), "lineage": int(of[1])}
	return {
		"Large": 5000000000, "Exact": 0.1, "Small": 250, "Sure": true, "Rank": 70000, "Zone": FAR, "Empty": "",
		"Fur": Color(1, 0.5, 0, 1), "Spot": Vector2i(3, -4), "Slab": Vector3i(5, -6, 7), "Broad": Vector4(1, 2.5, 3, 4), "Plot": Rect2(1, 2, 3, 4),
		"Aim": Basis(Vector3(0, 1, 0), Vector3(-1, 0, 0), Vector3(0, 0, 2)), "Coats": PackedColorArray([Color(1, 0, 0, 1), Color(0, 0.5, 0, 1)]),
		"Bones": PackedInt32Array(), "Tags": [],
		"Flat": Vector2(1, 2), "Wide": Vector4(1, 2, 3, 4), "Cell": Vector2i(-1, 2), "Block": Vector3i(1, -2, 3),
		"Turn": Quaternion(0, 0, 0, 1), "Tint": Color(1, 0.5, 0.25, 1), "Other": other, "Friend": other,
		"Parts": PackedFloat32Array([0.5, 1, 1.5]), "Longs": PackedInt64Array([5000000000, 10000000000, 15000000000]),
		"Bytes": PackedByteArray([80, 160, 240]), "Ranks": PackedInt32Array([70000, 0, 70000]),
		"Gems": PackedByteArray([RUBY, JADE, RUBY]), "Zones": [FAR, 0, FAR],
		"Flats": PackedVector2Array([Vector2(1, -1), Vector2(2, -2), Vector2(3, -3)]),
		"Wides": PackedVector4Array([Vector4(1, 0.5, -1, 1), Vector4(2, 0.5, -2, 1), Vector4(3, 0.5, -3, 1)]),
		"Cells": [Vector2i(1, -1), Vector2i(2, -2), Vector2i(3, -3)], "Blocks": [Vector3i(1, 0, -1), Vector3i(2, 0, -2), Vector3i(3, 0, -3)],
		"Turns": [Quaternion(0, 0, 0, 1), Quaternion(0, 0, 0, 1), Quaternion(0, 0, 0, 1)],
		"Tints": PackedColorArray([Color(0.25, 0.5, 1, 1), Color(0.5, 0.5, 1, 1), Color(0.75, 0.5, 1, 1)]),
		"Friends": [other, {"birth": 0, "lineage": 0}], "Stones": [_made(1), _made(2), _made(3)],
		"Heaps": [[_made(1), _made(2)]], "Never": PackedInt32Array(), "Stock": {10: 1, 20: 2, 30: 3}, "Map": {Vector2i(1, -2): other},
		"Area": Rect2(1, 2, 3, 4), "Facing": Basis(Vector3(0, 1, 0), Vector3(-1, 0, 0), Vector3(0, 0, 2)), "Letter": 0x71,
		"Lanes": [11, 22, 33], "Pair": [_made(1), _made(2)], "Areas": [Rect2(1, 0, 0.5, -1), Rect2(2, 0, 0.5, -2), Rect2(3, 0, 0.5, -3)],
		"Letters": [0x71, 0xe9, 0x71], "Paints": {1: Color(0.25, 0.5, 1, 0.5), 2: Color(0.5, 0.5, 1, 0.5), 3: Color(0.75, 0.5, 1, 0.5)},
		"Kits": [{"Name": "first", "Top": _made(4), "Slots": PackedInt32Array([100, 200, 300]), "Stones": [_made(1), _made(2), _made(3)], "Of": {RUBY: 9}},
			{"Name": "bare", "Top": {"Gem": 0, "Zone": 0, "Cut": false, "Count": 0, "At": Vector3.ZERO}, "Slots": PackedInt32Array(), "Stones": [], "Of": {}}],
	}


# ...and those it changes, by `round`, the times it has
func _changes(round: int) -> Dictionary:
	var routes := []
	var seen := [7, 14, 21]
	var piles := {4: [_made(6)]}
	var shared := {1: [RUBY, JADE]}
	var row := []
	for i in range(1, round + 1):
		routes.append(FAR)
		row.append(i)
		if not seen.has(i):
			seen.append(i)
		piles[i] = [_made(i)]
		shared[i] = [JADE]
	var stone := _made(round)
	stone.At = _made(3).At
	var top := _made(round)
	top.At = _made(4).At
	return {
		"Best": {"value": round if round % 2 != 0 else 0, "ok": round % 2 != 0}, "Stone": stone, "Label": "round %d" % round,
		"Kit": {"Name": "first", "Top": top, "Slots": [round, 200, 300], "Stones": [_made(1), _made(2), _made(3)], "Of": {RUBY: 9}},
		"Gem": RUBY if round % 2 == 0 else JADE, "Numbers": PackedInt32Array([-1, round, -3]), "Words": ["word 1", "word 2", "round %d" % round],
		"Flags": [round % 2 == 0, false, true], "Rows": [PackedInt32Array([1, 2]), PackedInt32Array(row), PackedInt32Array([3])], "Found": {RUBY: FAR, JADE: 0, 0: FAR},
		"Titles": {70000: "Captain", 0: "round %d" % round}, "Mines": {FAR: _made(5), 0: _made(round)},
		"Routes": {"north": [FAR, 0], "south": routes}, "Piles": piles, "Seen": seen, "Shared": shared,
	}


func _checked() -> bool:
	if holder == "":
		for key: String in here.fields:
			var beat = here.fields[key].get("Holder.Beat")
			if beat != null and beat > 0:
				holder = key
			elif beat != null:
				friend = key
		if holder == "" or friend == "":
			return true
	for event: Array in there.events:
		if event[0] == "Taken" and event[1] & PurrPacket.HEARD_VERIFIED:
			takes.append(event[6])
	var fields: Dictionary = there.fields[holder]
	var beat: int = fields["Holder.Beat"]
	if beat > 0 and not _holds("Holder", fields, _stays()):
		return false
	@warning_ignore("integer_division")
	var round := beat / 20
	if round > 0:
		var changes := _changes(round)
		var shared: Dictionary = changes.Shared
		changes.erase("Shared")
		if not _holds("Holder", fields, changes) or not _holds("HolderStatics", there.statics, {"Rounds": round, "Shared": shared}):
			return false
	if beat >= 30 and sent < 8:
		return _send()
	return beat < 60 or _work()


func _holds(of: String, fields: Dictionary, expected: Dictionary) -> bool:
	for name: String in expected:
		var key := "%s.%s" % [of, name]
		if not fields.has(key):
			return not fail("neither reader gave %s, of %s" % [key, ", ".join(fields.keys())])
		if var_to_bytes(fields[key]) != var_to_bytes(expected[name]):
			return not fail("both readers gave %s as\n  %s, and it is\n  %s" % [key, var_to_str(fields[key]), var_to_str(expected[name])])
	return true


# The same command from each: what it hands the match, and what each refuses
func _send() -> bool:
	var ids := holder.split(":")
	var by := {"birth": int(friend.get_slice(":", 0)), "lineage": int(friend.get_slice(":", 1))}
	var whole := [70000, RUBY, FAR, _made(6), "café", by, [70000, 0], [RUBY, JADE], [FAR, 0], [_made(1), _made(2)], [5000000000, -1],
		[true, false, true], [Vector3(1, 2, 3)]]
	var bare := [0, 0, 0, _made(0), "", null, [], [], [], [], [], [], []]
	var packed := whole.duplicate()
	packed[6] = PackedInt32Array([70000, 0])
	packed[7] = PackedByteArray([RUBY, JADE])
	packed[8] = PackedInt32Array([FAR, 0])
	packed[10] = PackedInt64Array([5000000000, -1])
	packed[12] = PackedVector3Array([Vector3(1, 2, 3)])
	var cases := [whole, bare, packed]
	if sent < cases.size() * 2:
		@warning_ignore("integer_division")
		var values: Array = cases[sent / 2]
		var by_web := sent % 2 == 1
		var ok: bool = web.send_command("Holder_Take", int(ids[0]), int(ids[1]), values) if by_web \
			else runner.simulation.send_command("Holder_Take", int(ids[0]), int(ids[1]), values)
		if not ok:
			return not fail("the %s refused %s: %s" % ["web" if by_web else "extension", var_to_str(values),
				web.last_error() if by_web else runner.simulation.last_error()])
	elif sent == cases.size() * 2:
		# A value out of its enum's size, and a list where text goes: refused by both, by name
		for wrong: Array in [[1, 256, "Gem"], [2, 65536, "Zone"], [4, [], "Said"], [7, [300], "Gems"], [8, [-1], "Zones"]]:
			var values := whole.duplicate()
			values[wrong[0]] = wrong[1]
			if web.send_command("Holder_Take", int(ids[0]), int(ids[1]), values) or not web.last_error().containsn(wrong[2]):
				return not fail("the web took %s for %s, or said `%s`" % [var_to_str(wrong[1]), wrong[2], web.last_error()])
			if runner.simulation.send_command("Holder_Take", int(ids[0]), int(ids[1]), values):
				return not fail("the extension took %s for %s" % [var_to_str(wrong[1]), wrong[2]])
	sent += 1
	return true


# Each worker gives back what it is handed: the extension's answer against the web's reading of what the web laid out
func _work() -> bool:
	var kit := {"Name": "é", "Top": _made(2), "Slots": [1, 2], "Stones": [_made(1), _made(4)], "Of": {RUBY: 3, 0: 4}}
	var rare := {"Area": Rect2(1, 2, 3, 4), "Facing": Basis(Vector3(0, 1, 0), Vector3(-1, 0, 0), Vector3(0, 0, 2)), "Letter": 0xe9,
		"Lanes": [1, -2, 3], "Pair": [_made(1), _made(2)], "Areas": [Rect2(5, 6, 7, 8)], "Letters": [0x71], "Paints": {4: Color(1, 0.5, 0, 0.25)},
		"Best": 3}
	var bare := {"Area": Rect2(), "Facing": Basis(), "Letter": 0, "Lanes": [0, 0, 0], "Pair": [_made(0), _made(0)], "Areas": [], "Letters": [],
		"Paints": {}, "Best": null}
	var asks := {
		"SameRare": [rare, bare],
		"SameKit": [kit, {"Name": "", "Top": _made(0), "Slots": [], "Stones": [], "Of": {}}], "SameText": ["café", ""], "SameGem": [RUBY],
		"SameNumbers": [[1, -2], PackedInt32Array([3, 4]), []], "SameFlags": [[true, false], []], "SameGems": [[RUBY, JADE], PackedByteArray([RUBY])],
		"SameZones": [[FAR, 0]], "SameWords": [["a", "", "é"], []], "SameRows": [[[1], [], [2, 3]]],
		"SameRoutes": [{"a": [1, 2], "": []}, {}], "SameMines": [{Vector2i(1, -2): _made(3)}], "SameSeen": [[5, 3, 9], []],
	}
	if works.is_empty() and worked == 0:
		for name: String in asks:
			for value in asks[name]:
				for lists: int in ([-1, -2, 0] + ([TYPE_INT] if name in ["SameNumbers", "SameGems", "SameZones"] else [])):
					var place: int = runner.simulation.worker("Holder_" + name)
					var work: int = runner.simulation.work(place, 0, [value]) if place >= 0 else 0
					if work == 0:
						return not fail("the extension didn't start %s with %s: %s" % [name, var_to_str(value), runner.simulation.last_error()])
					works[work] = [place, value, lists]
					tried += 1
	if works.is_empty():   # Last, as the runner takes its answer: the C# half, which gives and is given C#'s own types
		if by_csharp == null:
			by_csharp = load("res://tests/readers/Asked.cs").new()
			by_csharp.call("Start")
		runner._jobs._finish_work()
		if came or not by_csharp.call("Came"):
			return true
		came = true
		var unlike: String = by_csharp.call("Unlike")
		return unlike == "" or not fail("C# was given back another value than it gave a worker: %s" % unlike)
	while true:
		var work: int = runner.simulation.work_next()
		if work == 0:
			return true
		var asked: Array = works[work]
		var answer: Array = runner.simulation.work_result(work, asked[2])
		runner.simulation.work_end(work)
		works.erase(work)
		worked += 1
		var w := schema.worker_at(asked[0])
		var read = _through_the_web(schema.type_at(int(w.inputs)), asked[1], asked[2])
		if read is String and read.begins_with("refused"):
			return not fail("the web %s: %s of %s" % [read, w.name, var_to_str(asked[1])])
		if answer[0] != 2 or var_to_bytes(answer[1]) != var_to_bytes(read):
			return not fail("%s of %s, lists %d:\n  extension: %s\n  web:       %s" % [w.name, var_to_str(asked[1]), asked[2], var_to_str(answer), var_to_str(read)])
	return true


# `value` laid out as a worker's only input is, and read from there as its result would be: the same type's bytes, whose
# entries are a table after the value as a packet's are in its STRINGS
func _through_the_web(t: Dictionary, value, lists: int) -> Variant:
	var laid := schema.encode(t, [value])
	if laid.error != "":
		return "refused: " + laid.error
	var bytes: PackedByteArray = laid.bytes
	var packet := PurrPacket.new()
	packet._bytes = bytes
	packet._strings_count = bytes.decode_u32(int(t.size)) if bytes.size() > int(t.size) else 0
	packet._strings_at = int(t.size) + 4
	packet._strings_end = bytes.size()
	return PurrPacket._result(bytes, int(t.fields[0].offset), t.fields[0], packet, schema, lists)


func _ended() -> bool:
	if sent < 8 or takes.size() < 6 or worked == 0 or not works.is_empty() or not came:
		return shown > frames * 4 and fail("not everything came: %d commands heard, %d of %d workers, C#'s %s" % [takes.size(), worked, tried, came])
	by_csharp.free()
	for i in range(0, 6, 2):
		if var_to_bytes(takes[i]) != var_to_bytes(takes[i + 1]):
			return fail("a command by the extension gave the match\n  %s, and by the web\n  %s" % [var_to_str(takes[i]), var_to_str(takes[i + 1])])
	var by := {"birth": int(friend.get_slice(":", 0)), "lineage": int(friend.get_slice(":", 1))}
	var whole := {"Rank": 70000, "Gem": RUBY, "Zone": FAR, "Stone": _made(6), "Said": "café", "By": by, "Ranks": [70000, 0],
		"Gems": [RUBY, JADE], "Zones": [FAR, 0], "Stones": [_made(1), _made(2)], "Longs": [5000000000, -1],
		"Sure": [true, false, true], "Places": [Vector3(1, 2, 3)]}
	if var_to_bytes(takes[1]) != var_to_bytes(whole):
		return fail("the match was handed\n  %s, and it was sent\n  %s" % [var_to_str(takes[1]), var_to_str(whole)])
	if here.wheels.size() != 4:
		return fail("the parked car has 4 wheels, and %d turned" % here.wheels.size())
	print("commands and workers: %d commands and %d workers' values laid out alike" % [takes.size(), worked])
	return true
