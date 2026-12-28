## A simulated script is found however GDScript lets its first lines be written: `class_name` and `extends` on a line each
## or on one, with an annotation before them or not. Run by purr_godot_lower.
extends SceneTree

const SCRIPTS := {
	"enemy.gd": "class_name Enemy extends SimulatedIdentity",
	"ghost.gd": "class_name Ghost\nextends Enemy",
	"boss.gd": "@abstract class_name Boss\nextends Enemy",
	"dragon.gd": "class_name Dragon extends Boss",
	"door.gd": "@icon(\"res://door.svg\")\n@abstract class_name Door extends SimulatedIdentity",
	"gate.gd": "extends \"DIR/door.gd\"",
	"health.gd": "@abstract class_name Health extends SimulatedComponent",
	"armor.gd": "class_name Armor extends Health",
	"weather.gd": "class_name Weather extends SimulatedSystem",
	"crate.gd": "# A crate\n\"\"\"What it is\"\"\"\n@icon(\"res://crate(2).svg\")class_name Crate extends SimulatedIdentity",
	"barrel.gd": "extends Crate\n\nclass_name Barrel",
	"keg.gd": "extends Barrel   # rolls",
	"lamp.gd": "class_name Lamp; extends SimulatedIdentity",
	"torch.gd": "class_name Torch \\\n\textends Lamp",
	"stove.gd": "extends 'DIR/lamp.gd'\r\nclass_name Stove",
	"rack.gd": "class_name Rack extends Crate.Side",
	"shelf.gd": "extends \"DIR/crate.gd\".Side\nclass_name Shelf",
	"plank.gd": "extends Shelf",
	"odd.gd": "extends SimulatedIdentity\nvar a := ?",   # what can't be read is after what says it's simulated
	"torn.gd": "extends Node\nvar text := \"\"\"never closed\nextends SimulatedIdentity",   # plain, and not the search's to refuse
	"size.gd": "class_name Größe\nextends SimulatedIdentity",   # names Godot has and Purr doesn't: found, and refused by name
	"egg.gd": "class_name Éa extends Größe",
	"box.gd": "extends 名前",
	"name.gd": "class_name 名前 extends Éa",
	"stray.gd": "?\nextends SimulatedIdentity",
	"late.gd": "var a := 1\nextends SimulatedIdentity",
	"bare.gd": "class_name\nextends",
	"empty.gd": "",
	"menu.gd": "class_name Menu extends Control",   # plain, as the next are
	"note.gd": "extends Node\n# class_name Note extends SimulatedIdentity",
	"page.gd": "@tool\nextends Node\nconst SHOWN := \"\"\"\nclass_name Example extends SimulatedIdentity2D\n\"\"\"",
	"inner.gd": "extends Node\nclass Inner extends SimulatedIdentity:\n\tpass",
}
const KINDS := {"enemy.gd": true, "ghost.gd": true, "boss.gd": true, "dragon.gd": true, "door.gd": true, "gate.gd": true,
	"crate.gd": true, "barrel.gd": true, "keg.gd": true,
	"lamp.gd": true, "torch.gd": true, "stove.gd": true, "rack.gd": true, "shelf.gd": true, "plank.gd": true, "odd.gd": true,
	"size.gd": true, "egg.gd": true, "box.gd": true, "name.gd": true,
	"health.gd": "component", "armor.gd": "component", "weather.gd": "system"}


func _init() -> void:
	var dir: String = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(dir)
	for file: String in SCRIPTS:
		FileAccess.open(dir.path_join(file), FileAccess.WRITE).store_string(SCRIPTS[file].replace("DIR", dir) + "\n")
	var found := []
	var build := PurrBuild.new()
	build._find_scripts(dir, found)
	var kinds := PurrBuild._simulated_paths(found)
	var wrong := 0
	if not build.diagnostics.is_empty():
		wrong += 1
		printerr("FAIL: the search itself said %s" % [build.diagnostics])
	for file: String in SCRIPTS:
		var kind: Variant = kinds.get(dir.path_join(file))
		if kind != KINDS.get(file):
			wrong += 1
			printerr("FAIL: `%s` is %s, not %s" % [SCRIPTS[file].replace("\n", " / "), kind, KINDS.get(file)])
	# A class that extends one written on one line has its functions: what the base calls is the class's own
	var lower := PurrLower.new()
	lower.lower([{"path": "res://enemy.gd", "text": "class_name Enemy extends SimulatedIdentity\n\nvar hp := 1\n\nfunc _ready() -> void:\n\tSimulated.on(tick, _step)\n\nfunc _step(_delta: float) -> void:\n\thp += 1\n"},
		{"path": "res://ghost.gd", "text": "class_name Ghost extends Enemy\n\nfunc _step(_delta: float) -> void:\n\thp += 2\n"}], [], {}, "Test")
	if not lower.errors.is_empty() or not "enemy.hp += 2" in lower.text:
		wrong += 1
		printerr("FAIL: Ghost's own step isn't what runs for it: %s\n%s" % [lower.errors, lower.text])
	for named: Array in [["class_name Größe\nextends SimulatedIdentity", "Größe", 1, 12], ["class_name Éa extends SimulatedIdentity", "Éa", 1, 12],
			["extends SimulatedIdentity\nvar größe := 1", "größe", 2, 5]]:
		var refused := PurrLower.new()
		refused.lower([{"path": "res://size.gd", "text": named[0] + "\n"}], [], {}, "Test")
		var e: Dictionary = refused.errors[0] if refused.errors.size() == 1 else {}
		if e.get("code") != "PGD0035" or not e.message.begins_with("`%s` can't be a name" % named[1]) or e.line != named[2] or e.col != named[3]:
			wrong += 1
			printerr("FAIL: `%s` isn't refused where it's written: %s" % [named[1], refused.errors])
	for file: String in ["größe.gd", "my thing.gd", "2d.gd", "my-thing.gd"]:   # a script with no class_name is named by its file
		var by_file := PurrLower.new()
		by_file.lower([{"path": "res://" + file, "text": "extends SimulatedIdentity\n"}], [], {}, "Test")
		var said: bool = by_file.errors.size() == 1 and by_file.errors[0].code == "PGD0035" and by_file.errors[0].message.contains("`%s`" % file)
		if not (by_file.errors.is_empty() if file == "my-thing.gd" else said):
			wrong += 1
			printerr("FAIL: a script in `%s` with no class_name: %s" % [file, by_file.errors])
	print("headers: %d scripts, %d wrong" % [SCRIPTS.size(), wrong])
	quit(1 if wrong else 0)
