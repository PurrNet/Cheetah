## A signal connected in Godot's editor to code that changes the match (purr_wired.gd), in the demo's project: an error at
## its scene, with what to do; for GDScript by a whole lowering of the project, and for C# by what purr-cs lists.
##   godot --headless --path <project> --script res://tests/wired_cases.gd
extends SceneTree

const VENDOR := """extends SimulatedIdentity

var hp := 3

#@simulate
func step(_delta: float) -> void:
	if hp < 0:
		refill()

#@command @sender
func buy(_sender: int) -> void:
	hp += 1

func refill() -> void:
	hp = 10

func ask() -> void:
	Simulated.send_command(buy, [])

func seen(_body: Node) -> void:
	hp -= 1
"""
const HUD := """[gd_scene format=3]

[ext_resource type="PackedScene" path="res://wired/vendor.tscn" id="1"]

[node name="Shop" type="Control"]

[node name="Row" type="Control" parent="."]

[node name="Buy" type="Button" parent="Row"]

[node name="Player" parent="." instance=ExtResource("1")]

"""

var _failed := 0


func _initialize() -> void:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path("res://wired"))
	_gdscript()
	_csharp()
	quit(1 if _failed > 0 else 0)


func _check(what: String, held: bool, why := "") -> void:
	if held:
		print("ok: " + what)
	else:
		_failed += 1
		printerr("FAIL: %s: %s" % [what, why])


func _put(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _connection(sig: String, from: String, to: String, method: String) -> String:
	return "[connection signal=\"%s\" from=\"%s\" to=\"%s\" method=\"%s\"]\n" % [sig, from, to, method]


# What a lowering of the project says
func _lowered() -> Array:
	var build := PurrBuild.new()
	var lower := build.lower_project()
	var errors := build.diagnostics.filter(func(d: Dictionary) -> bool: return d.severity == "error")
	_check("a project with an error isn't lowered, and one with none is", (lower == null) == (not errors.is_empty()), str(errors))
	return errors


func _gdscript() -> void:
	_put("res://wired/vendor.gd", VENDOR)
	var scene := "[gd_scene format=3]\n\n[ext_resource type=\"Script\" path=\"res://wired/vendor.gd\" id=\"1\"]\n\n" \
		+ "[node name=\"Vendor\" type=\"Node3D\"]\nscript = ExtResource(\"1\")\n\n[node name=\"Area\" type=\"Area3D\" parent=\".\"]\n"
	_put("res://wired/vendor.tscn", scene)
	# Wired to a function that sends a command, and to one of Godot's own: nothing is wrong
	_put("res://wired/shop.tscn", HUD + _connection("pressed", "Row/Buy", "Player", "ask") + _connection("pressed", "Row/Buy", "Row", "hide"))
	var said := _lowered()
	_check("a function that sends a command, and Godot's own: nothing is said", said.is_empty(), str(said))
	# (Another file: a scene the engine has loaded is kept)
	_put("res://wired/till.tscn", HUD + _connection("pressed", "Row/Buy", "Player", "refill") + _connection("pressed", "Row/Buy", "Player", "ask")
		+ _connection("pressed", "Row/Buy", "Player", "buy"))
	said = _lowered()
	_check("a helper that changes the match, and a command's own function, on an instance's script: one error each, at the scene",
		said.size() == 2 and said.all(func(d: Dictionary) -> bool: return d.file == "res://wired/till.tscn" and d.code == "PGD0099"), str(said))
	if said.size() == 2:
		_check("...what it changes, where, and what to connect", said[0].message.begins_with("Row/Buy's signal `pressed` is connected in the editor to `refill`, which ")
			and said[0].message.ends_with("(vendor.gd line 15), and it calls it on this machine only. Connect a function that sends a command, and call `refill` in the command."), said[0].message)
		_check("...a command is sent", said[1].message.contains("`buy`, which ") and said[1].message.ends_with("Connect a function that sends it: `Simulated.send_command(buy, [...])`."), said[1].message)
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://wired/till.tscn"))
	# An area's own signal, which the match hears with #@on
	_put("res://wired/pad.tscn", scene.replace("type=\"Node3D\"", "type=\"Area3D\"") + "\n" + _connection("body_entered", ".", ".", "seen"))
	said = _lowered()
	_check("a node's own touches: #@on", said.size() == 1 and said[0].message.begins_with("Vendor's signal `body_entered` ")
		and said[0].message.ends_with("Disconnect it there, and write `#@on(body_entered)` on the line above it."), str(said))
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://wired/pad.tscn"))
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://wired/shop.tscn"))


# A C# game's: the scripts here stand for C# ones, found by their paths
func _csharp() -> void:
	_put("res://wired/kiosk.tscn", HUD + _connection("pressed", "Row/Buy", "Player", "Refill") + _connection("pressed", "Row/Buy", "Player", "Spend")
		+ _connection("pressed", "Row/Buy", "Player", "Buy") + _connection("pressed", "Row/Buy", "Player", "Ask") + _connection("pressed", "Row/Buy", "Row", "Refill"))
	# ...and a scene that inherits it, whose connection is to a node only the other lists
	_put("res://wired/kiosk2.tscn", "[gd_scene format=3]\n\n[ext_resource type=\"PackedScene\" path=\"res://wired/kiosk.tscn\" id=\"1\"]\n\n"
		+ "[node name=\"Stand\" instance=ExtResource(\"1\")]\n\n" + _connection("pressed", "Row/Buy", "Player", "Refill"))
	var changes := [{"class": "Game.Player", "method": "Refill", "file": "Player.cs", "line": 12, "command": true},
		{"class": "Game.Player", "method": "Spend", "file": "Player.cs", "line": 20}, {"class": "Game.Player", "method": "Buy", "file": "Player.cs", "line": 30, "sent": true},
		{"class": "Game.Other", "method": "Ask", "file": "Other.cs", "line": 3}]
	var by_path := {"res://wired/vendor.gd": {"name": "Player", "class": "Game.Player"}}
	var said := PurrBuildCSharp.wired_problems(changes, by_path)
	var to := "Row/Buy's signal `pressed` is connected in the editor to "
	var wanted := [["res://wired/kiosk.tscn", to + "`Refill` (Player.cs line 12), which changes simulation state, and it calls it on this machine only. Make `Refill` a [Command], and connect a method that calls it."],
		["res://wired/kiosk.tscn", to + "`Spend` (Player.cs line 20), which changes simulation state, and it calls it on this machine only. Connect a method that calls a [Command], and call `Spend` in the command."],
		["res://wired/kiosk.tscn", to + "`Buy` (Player.cs line 30), a [Command], which Godot then calls on this machine without sending it. Connect a method that calls `Buy(...)`: that sends it."],
		["res://wired/kiosk2.tscn", to + "`Refill` (Player.cs line 12), which changes simulation state, and it calls it on this machine only. Make `Refill` a [Command], and connect a method that calls it."]]
	_check("C#: each method the match owns, in the scene and in one that inherits it", said.map(func(d: Dictionary) -> Array: return [d.file, d.message]) == wanted
		and said.all(func(d: Dictionary) -> bool: return d.code == "PCS0506" and d.severity == "error"), "\n".join(said.map(func(d: Dictionary) -> String: return d.file + " " + d.message)))
	_check("C#: nothing listed, nothing said", PurrBuildCSharp.wired_problems([], by_path).is_empty())
