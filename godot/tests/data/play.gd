## What a script's own frame code sees of its data classes: real objects of them, with the match's values, in a list, a
## dictionary, a variable that holds none at times, and another data class; and a view handed one. And what a view block can have
## in it.
##   godot --headless --fixed-fps 120 --path <project> --script res://tests/data/play.gd -- [rows]
## `rows`: the runner's GDScript writes the fields, as it does on the web.
extends SceneTree

const WORKED := "size 2, heights [1.0, 2.0, 3.0, 4.0], tiles [4.0, 5.0, 6.0, 7.0], marks [3], by_id [0, 1, 2, 3], best 0.5, top 6.0, none <null>, raised [9.0, 10.0, 11.0, 12.0], down 15, around [P: (0.0, 0.0, 0.0), S: (4.0, 5.0, 6.0)]"

var runner: PurrRunner
var kept: Object    # the slot a view might hold on to
var empty := 0
var full := 0
var glided := 0     # the frames that showed the slot worn between two ticks
var frames := 0
var claimed := false


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	if OS.get_cmdline_user_args().has("rows"):
		_rows.call_deferred()


func _rows() -> void:
	runner = root.get_node("Purr") as PurrRunner
	runner._shown_here = runner.simulation._show_here(false)


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		return _fail("the match stopped: " + runner.error)
	if runner.packet == null or runner.packet.tick < 5:
		return false
	frames += 1
	if frames > 600:
		return _fail("only %d frames had a slot in the hand, %d none, and %d one between two ticks" % [full, empty, glided])
	var pack: DataPack = current_scene.get_node("Pack")
	var t := pack.ticks
	if pack.slots.size() != (3 if t < 30 else 2) or pack.slots.any(func(s): return not s is DataPack.Slot):
		return _fail("tick %d: slots holds %s" % [t, pack.slots])
	var slot := pack.slots[1]
	if slot.item != (1 if t < 30 else 2) or slot.kind != DataPack.Kind.TOOL or slot.reward.gold != t or slot.holder != pack or slot.at.y <= 0.0 or slot.marks.size() > 3:
		return _fail("tick %d: a slot is %s" % [t, inst_to_dict(slot)])
	if slot.worth() != slot.count * t or slot.bonus != null:
		return _fail("tick %d: a slot's worth is %d" % [t, slot.worth()])
	if pack.first.item != 7 or pack.first.count != t or DataPack.shared.gold != t:
		return _fail("tick %d: first is %s, and shared has %d" % [t, inst_to_dict(pack.first), DataPack.shared.gold])
	if pack.by_id.keys() != [4] or pack.by_id[4].count != 40 or pack.by_id[4].reward.names != ["a", "b"]:
		return _fail("tick %d: by_id is %s" % [t, pack.by_id])
	if pack.paid != 24 + t or pack.stock != {"axe": 2} or DataPack.PRICES != {"apple": 3, "axe": 12}:
		return _fail("tick %d: paid is %d, stock %s and PRICES %s" % [t, pack.paid, pack.stock, DataPack.PRICES])
	if (pack.held == null) != (t / 20 % 2 == 0):
		return _fail("tick %d: held is %s" % [t, pack.held])
	if pack.held == null:
		empty += 1
	else:
		full += 1
		if pack.held.item != t or pack.held.count != 3 or pack.held.bonus.gold != t:
			return _fail("tick %d: held is %s" % [t, inst_to_dict(pack.held)])
	# The same object from frame to frame, so what holds it goes on showing it, and nothing is made each frame
	if kept == null:
		kept = pack.first
	if pack.first != kept:
		return _fail("tick %d: first is another object" % t)
	var said := pack._said.split(" ")
	if said.size() != 3 or int(said[1]) != int(said[0]) * t or int(said[2]) != pack.slots.size():
		return _fail("tick %d: the view was handed \"%s\"" % [t, pack._said])
	var room := AABB(Vector3(t, 1, 2), Vector3(3, 4, 5))
	# A field's numbers glide from one tick to the next, as every float's do
	if pack.zone.position.x < t - 1 or pack.zone.position.x > t or pack.zone.size != Vector2(3, 4) or pack.cells != Rect2i(1, 2, 3, t):
		return _fail("tick %d: zone is %s, and cells %s" % [t, pack.zone, pack.cells])
	# ...and those of a data class that a field holds, from what the field showed the tick before: at tick 30 that's
	# another one's
	var high := t if t < 30 else t - 29
	var was := t - 1 if t <= 30 else t - 30
	for one: DataPack.Slot in [pack.worn, pack.pouch.best]:
		if one.item != slot.item or one.at.y < mini(was, high) or one.at.y > maxi(was, high) or not _between(one.room, AABB(Vector3(t - 1, 1, 2), room.size), room):
			return _fail("tick %d: the slot worn is %s" % [t, inst_to_dict(one)])
	glided += 1 if absf(pack.worn.at.y - roundf(pack.worn.at.y)) > 0.1 and absf(pack.pouch.best.at.y - roundf(pack.pouch.best.at.y)) > 0.1 else 0
	# In an array each number is the last tick's, however deep, though it's the same slot. So it is in a field that can be
	# null
	for one: DataPack.Slot in [slot, pack.bags[0].best, pack.maybe]:
		if one.item != slot.item or one.at.y != high or one.room != room:
			return _fail("tick %d: a slot in an array, or in a field that can be null, is %s" % [t, inst_to_dict(one)])
	if pack.rooms != [room] or pack.plots != {"home": Rect2(t - 1, 1, 5, 6)}:
		return _fail("tick %d: rooms is %s, and plots %s" % [t, pack.rooms, pack.plots])
	if pack._seen != "%s %s" % [room, Vector2(t + 3, 6)]:
		return _fail("tick %d: the view was handed \"%s\"" % [t, pack._seen])
	if not claimed:
		claimed = Simulated.send_command(pack.claim, [Rect2(1.5, 2, 3, 4), Rect2i(5, 6, 7, 8), AABB(Vector3(9, 0, 10), Vector3(11, 0, 12)), [Rect2(13, 14, 15, 16)] as Array[Rect2]])
		if not claimed:
			return _fail("a command with rectangles was refused: the errors above say why")
	if pack.claimed.is_empty():
		return false
	if pack.claimed != [Rect2(1.5, 2, 3, 4), Rect2(5, 6, 7, 8), Rect2(9, 10, 11, 12), Rect2(13, 14, 15, 16)]:
		return _fail("tick %d: the command was given %s" % [t, pack.claimed])
	var land: DataLand = current_scene.get_node("Land")
	var wrong := _nobody(current_scene.get_node("Nobody"))
	if wrong != "":
		return _fail("tick %d: %s" % [t, wrong])
	if empty < 30 or full < 30 or glided < 10 or t < 45 or land._said == "" or not told:
		return false
	if land._said != WORKED:
		return _fail("the workers' data classes came back as\n  %s\nand not\n  %s" % [land._said, WORKED])
	var got: Dictionary = current_scene.get_node("Blocks")._got
	if got != BLOCKS:
		return _fail("the view blocks got\n  %s\nand not\n  %s" % [got, BLOCKS])
	if current_scene.get_node("Blocks/Part")._got != "Part of Blocks":
		return _fail("a component's view block got `%s` and not `Part of Blocks`" % current_scene.get_node("Blocks/Part")._got)
	# In a project with GDScript's warnings as errors too, which its parser knows a frame later
	strict += 1
	if strict == 1:
		ProjectSettings.set_setting("debug/gdscript/warnings/untyped_declaration", 2)
	if strict < 3:
		return false
	if not _others_shown():
		return _fail("a view that can't be compiled took the others with it")
	print("data classes shown: %d ticks, by %s" % [t, "the extension" if runner._shown_here else "GDScript"])
	quit(0)
	return true


var told := false   # each kind of this machine's code was handed a player and nobody


var strict := 0   # the frames since warnings are errors


# What blocks.gd's view blocks get
const BLOCKS := {"nodes": ["3 left", false, false], "values": [2, 3, 0.5, 7.5, 0.5, 4, 0.25], "mood": "CHASE, was REST", "bound": 6, "lambdas": [[3, 6], 21, 9, -1, 3], "small": 3,
	"parameters": [[-3, 1, 2], [8, -8], [9, 3, 6]], "size": 5, "most": [4, 2], "loud": [0.25, 0.0, ["not what `log(1.0)` calls"], "6"], "says": ["two\n\tlines", ["3", "1", "2"], &"root", Node.PROCESS_MODE_ALWAYS], "tween": Vector3.UP}


# Whether a view still shows beside one that can't be compiled. The game has none of its own after it
func _others_shown() -> bool:
	Engine.print_error_messages = false
	runner._load_views({"Bad": {"fn": "v0", "params": [], "body": "var n: _None = 1"}, "Good": {"fn": "v1", "params": ["a0"], "body": "Engine.set_meta(&\"shown\", a0)"}})
	Engine.print_error_messages = true
	runner._run_view("Bad", {}, true, false)
	runner._run_view("Good", {"a0": 7}, true, false)
	return Engine.get_meta(&"shown", 0) == 7


# Each number of `one` from `was` to `now`
func _between(one: AABB, was: AABB, now: AABB) -> bool:
	var low := AABB(was.position.min(now.position), was.size.min(now.size))
	var high := AABB(was.position.max(now.position), was.size.max(now.size))
	return one.position.clamp(low.position, high.position) == one.position and one.size.clamp(low.size, high.size) == one.size


# What this machine's code reads where the match has nobody: the number the script has for it. What's wrong, "" for nothing
func _nobody(n: DataNobody) -> String:
	if n.ticks < 20 or n.someone < 1 or n.holder != 0:
		return "someone is %d, and holder %d" % [n.someone, n.holder] if n.ticks > 60 else ""
	var one := n.someone
	if not n.seeker in [one, -1] or n.seats != ([-1, n.seeker] as Array[int]) or DataNobody.last != n.seeker:
		return "seeker is %d, seats %s, last %d" % [n.seeker, n.seats, DataNobody.last]
	var chair := n.chairs[0]
	if chair.who != n.seeker or chair.sat() != (n.seeker != -1) or chair.last != 0:
		return "seeker is %d, and the chair %s" % [n.seeker, inst_to_dict(chair)]
	var had := one if n.seeker == -1 else -1
	if n.ticks >= 30 and n.after != ({one: -1, -1: one} as Dictionary[int, int]):
		return "after is %s" % n.after
	if n.wrote != "%d %d" % [n.seeker, one]:
		return "the match wrote \"%s\" for %d and %d" % [n.wrote, n.seeker, one]
	if n._said.size() >= 4 and (n._said.view != [n.seeker, had, n.seats, n.seeker == -1] or n._said.call != [n.seeker, n.seeker == -1] \
			or n._said.passed != [n.seeker, had, n.seeker == -1] or n._said.changed != [had, n.seeker, n.seeker == -1]):
		return "seeker is %d, and this machine's code was handed %s" % [n.seeker, n._said]
	if n.told > 0 and n.asked != -1 or n.told == 0 and n.ticks > 200:
		return "a command handed nobody ran %d times, with %d" % [n.told, n.asked]
	told = n.told > 0 and n._said.size() == 6 and n._said.worker == one and n._said.empty == 1
	return "" if told or n.ticks < 200 else "this machine's code was handed only %s" % n._said


func _fail(why: String) -> bool:
	printerr("FAIL: " + why)
	quit(1)
	return true
