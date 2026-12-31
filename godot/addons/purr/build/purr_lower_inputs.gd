## `Input.is_key_pressed` and `Input.is_mouse_button_pressed` in simulated GDScript: a key and a button of the match's
## devices. What those have of Godot's is purr_inputs.txt, which the C# lowering reads too (Lowerer.Godot.InputMap.cs). An
## action isn't theirs: which keys it has is the player's machine's to say (PurrLower.action_field).
@tool
class_name PurrLowerInputs
extends RefCounted

const TABLE := "res://addons/purr/build/purr_inputs.txt"

static var _table := {}   # {key, mouse: {Godot's number: what the devices have}}, and names: {KEY_W: its number}


static func table() -> Dictionary:
	if _table.is_empty():
		var read := {"key": {}, "mouse": {}, "names": {}}
		for line in FileAccess.get_file_as_string(TABLE).split("\n"):
			var row := line.strip_edges().split(" ", false)
			if row.size() < 4 or row[0] == "#":
				continue
			read[row[0]][int(row[2])] = row.slice(3)
			read.names[row[1]] = int(row[2])
		_table = read
	return _table


## `Input.is_key_pressed` of the key a constant names (KEY_W), either side's of one there are two of; "" for one the
## devices haven't
static func key_pressed(constant: String) -> String:
	var parts := Array(table().key.get(table().names.get(constant, 0), PackedStringArray()))
	var held := " || ".join(parts.map(func(part: String) -> String: return "devices.keyboard.%s.pressed" % part))
	return held if parts.size() < 2 else "(%s)" % held


## `Input.is_mouse_button_pressed` of the button a constant names, "" for one the devices haven't
static func mouse_pressed(constant: String) -> String:
	var parts: Array = table().mouse.get(table().names.get(constant, 0), []) if constant.begins_with("MOUSE_BUTTON_") else []
	return "" if parts.is_empty() else "devices.mouse.%s.pressed" % parts[0]
