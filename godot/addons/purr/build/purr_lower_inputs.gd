## Godot's Input Map in simulated GDScript: an action the code reads is functions of the devices, and
## `Input.is_key_pressed` a key of them. What the devices have of Godot's events is purr_inputs.txt, which the C# lowering
## reads too, and what an action's functions are is what C#'s are (Lowerer.Godot.InputMap.cs).
@tool
class_name PurrLowerInputs
extends RefCounted

const TABLE := "res://addons/purr/build/purr_inputs.txt"

static var _table := {}   # {key, mouse, button, axis: {Godot's number: what the devices have}}, and names: {KEY_W: its number}


static func table() -> Dictionary:
	if _table.is_empty():
		var read := {"key": {}, "mouse": {}, "button": {}, "axis": {}, "names": {}}
		for line in FileAccess.get_file_as_string(TABLE).split("\n"):
			var row := line.strip_edges().split(" ", false)
			if row.size() < 4 or row[0] == "#":
				continue
			read[row[0]][int(row[2])] = row.slice(3)
			read.names[row[1]] = int(row[2])
		_table = read
	return _table


## What a key named by its constant is, `side` one of a KeyLocation: either side's where it says none; [] for a key the
## devices haven't
static func key_parts(key: int, side := KEY_LOCATION_UNSPECIFIED) -> Array:
	var parts := Array(table().key.get(key, PackedStringArray())).map(func(part: String) -> String: return "devices.keyboard." + part)
	return [parts[side - 1]] if side != KEY_LOCATION_UNSPECIFIED and parts.size() == 2 else parts


## `Input.is_key_pressed` of the key a constant names (KEY_W), "" for one the devices haven't
static func key_pressed(constant: String) -> String:
	var parts := key_parts(table().names.get(constant, 0))
	var held := " || ".join(parts.map(func(part: String) -> String: return part + ".pressed"))
	return held if parts.size() < 2 else "(%s)" % held


## `Input.is_mouse_button_pressed` of the button a constant names, "" for one the devices haven't
static func mouse_pressed(constant: String) -> String:
	var parts: Array = table().mouse.get(table().names.get(constant, 0), []) if constant.begins_with("MOUSE_BUTTON_") else []
	return "" if parts.is_empty() else "devices.mouse.%s.pressed" % parts[0]


## An action's bindings ({deadzone, events}, as Project Settings keeps one, or its events alone) as the devices have them:
## {bound (events it has), buttons, axes (a stick's or a trigger's way, 0 to 1), deadzone}
static func read(action) -> Dictionary:
	var events: Array = action.get("events", []) if action is Dictionary else action
	var out := {"bound": events.size(), "buttons": [], "axes": [], "deadzone": deadzone(action)}
	for event in events:
		var parts := []
		var into: Array = out.buttons
		if event is InputEventKey:
			var key: int = event.physical_keycode
			if key == KEY_NONE:
				key = event.keycode if event.keycode != KEY_NONE else event.key_label
			parts = key_parts(key, event.location)
		elif event is InputEventMouseButton:
			parts = Array(table().mouse.get(event.button_index, [])).map(func(part: String) -> String: return "devices.mouse." + part)
		elif event is InputEventJoypadButton:
			parts = Array(table().button.get(event.button_index, [])).map(func(part: String) -> String: return "devices.gamepad." + part)
		elif event is InputEventJoypadMotion and event.axis_value != 0.0:
			var ways: Array = table().axis.get(event.axis, [])
			var way := 0 if event.axis_value > 0.0 else 1
			into = out.axes
			if way < ways.size():
				parts = ["-devices.gamepad." + ways[way].substr(1) if ways[way].begins_with("-") else "devices.gamepad." + ways[way]]
		for part in parts:
			if not into.has(part):
				into.append(part)
	return out


## An action's deadzone as the Input Map has it: Godot's, 0.5, for one that says none
static func deadzone(action) -> float:
	return float(action.get("deadzone", 0.5)) if action is Dictionary else 0.5


## Why the simulation can't read an action as `what` (`Input.is_action_pressed`) reads it, "" where it can. `edge`: what is
## asked is the tick it goes down or up
static func problem(name: String, action, what: String, edge: bool) -> String:
	var has := read(action)
	if has.bound > 0 and has.buttons.is_empty() and has.axes.is_empty():
		return "\"%s\" isn't bound to an input the match can read. In Project Settings > Input Map, bind it to a key, a mouse button (not the wheel), or a gamepad button, stick or trigger." % name
	if edge and has.buttons.is_empty() and not has.axes.is_empty():
		return "`%s` needs a button, but \"%s\" is only bound to a stick or trigger. Bind a button, or compare: `var held := Input.is_action_pressed(\"%s\")`, `if held and not was_held: ...`, `was_held = held`." % [what, name, name]
	return ""


## An action's functions, as Purr: Godot.Actions.<ident(name)>.Held, .Down, .Up, .Strength and .Raw
static func code(name: String, action) -> String:
	var has := read(action)
	var dead := number(minf(has.deadzone, 0.99))
	var any := func(edge: String) -> String:
		return "false" if has.buttons.is_empty() else " || ".join(has.buttons.map(func(b: String) -> String: return b + edge))
	var raw: String = "0.0" if has.buttons.is_empty() else any.call(".pressed") + " ? 1.0 : 0.0"   # No deadzone, for get_vector's own
	var strength := "Held(devices) ? 1.0 : 0.0" if has.axes.is_empty() else raw
	var held: Array = has.buttons.map(func(b: String) -> String: return b + ".pressed")
	for axis: String in has.axes:
		held.append("Godot.AxisHeld(%s, %s)" % [axis, dead])
		strength = "Math.Max(%s, Godot.Axis(%s, %s))" % [strength, axis, dead]
		raw = "Math.Max(%s, Math.Clamp(%s, 0.0, 1.0))" % [raw, axis]
	return """
// The project's InputMap action "%s", as Godot's Input reads it
namespace Godot.Actions.%s
{
    bool Held(Devices devices) { return %s; }
    bool Down(Devices devices) { return %s; }
    bool Up(Devices devices) { return %s; }
    float Strength(Devices devices) { return %s; }
    float Raw(Devices devices) { return %s; }
}""".replace("\r", "") % [_plain(name), ident(name), "false" if held.is_empty() else " || ".join(held), any.call(".down"), any.call(".up"), strength, raw]


## The name an action's functions go by: what an identifier can't hold is its number
static func ident(name: String) -> String:
	var out := ""
	for ch in name:
		out += ch if (ch >= "a" and ch <= "z") or (ch >= "A" and ch <= "Z") or (ch >= "0" and ch <= "9") or ch == "_" \
			else "__%04X" % ch.unicode_at(0)
	return out if out != "" and not (out[0] >= "0" and out[0] <= "9") else "_" + out


static func _plain(name: String) -> String:
	var out := ""
	for ch in name:
		out += ch if ch.unicode_at(0) >= 32 else " "
	return out


## A number an action says, to four places
static func number(v: float) -> String:
	var s := str(snappedf(v, 0.0001))
	return s if "." in s else s + ".0"
