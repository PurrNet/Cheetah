## What a script's own frame code sees of its data classes: real objects of them, with the match's values, in a list, a
## dictionary, a variable that holds none at times, and another data class; and a view handed one.
##   godot --headless --fixed-fps 120 --path <project> --script res://tests/data/play.gd -- [rows]
## `rows`: the runner's GDScript writes the fields, as it does on the web.
extends SceneTree

const WORKED := "size 2, heights [1.0, 2.0, 3.0, 4.0], tiles [4.0, 5.0, 6.0, 7.0], marks [3], by_id [0, 1, 2, 3], best 0.5, top 6.0, none <null>, raised [9.0, 10.0, 11.0, 12.0], down 15"

var runner: PurrRunner
var kept: Object    # the slot a view might hold on to
var empty := 0
var full := 0
var frames := 0


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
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
		return _fail("only %d frames had a slot in the hand, and %d none" % [full, empty])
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
	var land: DataLand = current_scene.get_node("Land")
	if empty < 30 or full < 30 or t < 45 or land._said == "":
		return false
	if land._said != WORKED:
		return _fail("the workers' data classes came back as\n  %s\nand not\n  %s" % [land._said, WORKED])
	print("data classes shown: %d ticks, by %s" % [t, "the extension" if runner._shown_here else "GDScript"])
	quit(0)
	return true


func _fail(why: String) -> bool:
	printerr("FAIL: " + why)
	quit(1)
	return true
