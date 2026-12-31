## Plays the rig whose code reads the project's Resources (rig.tscn, the main scene of purr_godot_resources' copy of the demo):
## the values each file has, one that only another names, one that only a scene has within it, the scene one holds, one found by
## a path worked out as the game runs, and one a command brings. This machine's code is given the project's own Resources. Then
## a file is added and the game built as the match plays: code finds it.
extends SceneTree

const AT := 60
const DATA := "res://tests/resources/data/"

var failures := PackedStringArray()
var step := 0
var until := 0


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _check(what: String, got: Variant, want: Variant) -> void:
	if not is_same(got, want):
		failures.append("%s is %s, and should be %s" % [what, got, want])


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null or runner.packet == null:
		return false
	if runner.error != "":
		failures.append("PurrRunner failed: " + runner.error)
		return _done()
	if runner.packet.tick < AT:
		return false
	var fighter := current_scene.get_node("Fighter")
	match step:
		0:
			var built: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(PurrBuild.OUT.path_join("godot.json")))
			_check("what an export must have for the code's paths", ", ".join(PurrExport.loaded_in(built)),
				"%sknife.tres, %smore/axe.tres, %ssaber.tres, %ssword.tres" % [DATA, DATA, DATA, DATA])
			_check("the sword's damage and its upgrade", _of(fighter, "first"), 9)
			_check("what the shop is worth", _of(fighter, "worth"), 8)
			_check("the heat of the scene the sword holds", _of(fighter, "heat"), 8)
			_check("the weapon, after the sword's next", _of(fighter, "weapon"), load(DATA + "knife.tres"))
			_check("the one loaded by its path", _of(fighter, "sharp"), load(DATA + "sword.tres"))
			_check("whether its icon is there for this machine", _of(_of(fighter, "sharp"), "icon") is GradientTexture2D, true)
			_check("whether a path with none is null", _of(fighter, "none"), true)
			_check("the damage of one found by its path", _of(fighter, "found"), 9)
			var shop: Array = _of(fighter, "shop")
			_check("the shop's titles", ", ".join(shop.map(func(b: Resource) -> String: return _of(b, "title") if b != null else "-")), "Knife, -, Twig")
			_check("what a class of its own makes of one", _of(fighter, "strong"), 46)
			_check("...and the class it extends", _of(fighter, "plain"), 5)
			_check("a field of its own", _of(fighter, "keen"), 6)
			_check("whether another is of its class", _of(fighter, "other"), false)
			_check("the one found by its path, as its class", _of(fighter, "saber"), load(DATA + "saber.tres"))
			_check("nothing asked yet", _of(fighter, "asked"), null)
			fighter.call(_name("ask"), DATA + "more/axe.tres")
			step = 1
			until = Time.get_ticks_msec() + 5000
		1:
			if _of(fighter, "asked") == null and Time.get_ticks_msec() < until:
				return false
			_check("the one the command brought", _of(fighter, "asked"), load(DATA + "more/axe.tres"))
			_check("the one the event brought", fighter.get("Heard" if _csharp() else "_heard"), load(DATA + "more/axe.tres"))
			fighter.call(_name("ask"), "")
			step = 2
			until = Time.get_ticks_msec() + 5000
		2:
			if _of(fighter, "asked") != null and Time.get_ticks_msec() < until:
				return false
			_check("none, as the command brought it", _of(fighter, "asked"), null)
			if not failures.is_empty():
				return _done()
			var file := FileAccess.open(DATA + "added.tres", FileAccess.WRITE)
			file.store_string(FileAccess.get_file_as_string(DATA + "more/axe.tres").replace("amage = 9", "amage = 11"))
			file.close()
			var build := PurrBuild.new()
			if not build.run(true):
				failures.append("the build while the game ran failed: %s\n%s" % [build.diagnostics, build.output])
				return _done()
			step = 3
			until = Time.get_ticks_msec() + 30000
		3:
			if _of(fighter, "extra") == 0 and Time.get_ticks_msec() < until:
				return false
			_check("the added one's damage", _of(fighter, "extra"), 11)
			_check("the weapon, in the new build", _of(fighter, "weapon"), load(DATA + "knife.tres"))
			return _done()
	return false


func _csharp() -> bool:
	return not ResourceLoader.exists("res://tests/resources/fighter.gd")


func _name(member: String) -> String:
	return member.to_pascal_case() if _csharp() else member


# A node's or a Resource's field, in either language's spelling
func _of(its: Object, field: String) -> Variant:
	return its.get(_name(field))


func _done() -> bool:
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   simulated code reads the project's Resources")
	quit(1 if not failures.is_empty() else 0)
	return true
