## The match's values in the editor's Inspector while it plays (Remote, in the Scene dock), the game's side: a value
## changed there goes into the match, and the editor is told which of a node's values are the match's, and why they can't
## be changed while they can't. The editor's side is build/purr_remote_values.gd.
class_name PurrInspected
extends Node

## The name its messages go under, both ways ("purr_inspected:changed")
const NAME := "purr_inspected"
## In a message, a node of the game's: {OBJECT: its instance id}
const OBJECT := "purr_object"
const LOOK := 0.1   # seconds between two looks at what the Inspector shows
const HELD := 0.5   # A player who joins a room is in no editor until their machine says so: no reason is told before that
const SETTLES := 1.0   # ...and a change is in a room's match well before this: the node then has what the match has

## Who is told what the Inspector's node has of the match: the editor
var tell := func(path: String, fields: PackedStringArray, why: String) -> void: EngineDebugger.send_message(NAME + ":shown", [path, fields, why])
## ...and that a change wasn't made
var refuse := func(why: String) -> void: EngineDebugger.send_message(NAME + ":refused", [why])
var _heard := PurrFromEditor.new()
var _runner: Node   # the PurrRunner: not named, as the runner names this class, and a cycle of names leaks both at exit
var _path := ""      # The node the Inspector shows, "" for none
var _told := []      # ...and what was told of it last
var _since := 0.0
var _fixed := 0.0    # How long the match can't have been changed for
var _changed := {}   # [a node's instance id, a variable of it]: seconds until it's given what the match has


func follow(runner: Node) -> void:
	_runner = runner
	runner.add_child(self)


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	process_priority = -1   # A change is in the match before the runner's frame, which gives the nodes what the match has
	if EngineDebugger.is_active() and not EngineDebugger.has_capture(NAME):
		EngineDebugger.register_message_capture(NAME, hear)
		EngineDebugger.send_message(NAME + ":ready", [])


func _exit_tree() -> void:
	if EngineDebugger.has_capture(NAME):
		EngineDebugger.unregister_message_capture(NAME)


func _process(delta: float) -> void:
	_heard.each(_do)
	for one: Array in _changed.keys():
		_changed[one] -= delta
		if _changed[one] <= 0.0:
			_changed.erase(one)
			_runner._show_again(instance_from_id(one[0]) as Node, one[1])
	_since += delta
	if _path == "" or _since < LOOK:
		return
	var why: String = _runner.simulation._match_fixed()
	_fixed = _fixed + _since if why != "" else 0.0
	_since = 0.0
	var node := get_node_or_null(_path)
	var its: Dictionary = _runner._game_fields(node) if node != null else {}
	var fields := PackedStringArray(its.keys().filter(func(field: StringName) -> bool: return its[field][2]))
	var said := [_path, fields, why if _fixed >= HELD else ""]
	if said != _told:
		_told = said
		tell.callv(said)


## What the editor says: "look" and the path of the node its Inspector shows, or "changed", a property, what each of the
## nodes was given by its instance id, and what of the property was changed ("x"), "" for all of it
func hear(what: String, data: Array) -> bool:
	if what == "changed" and data[2] != "":
		# Godot has given the nodes the value with that part changed. What the match has can take its place before this is done
		for id: int in data[1]:
			var node := _node(id)
			if node != null:
				data[1][id] = node.get(_field(data[0]))
	return _heard.hear(what, data)


func _do(what: String, data: Array) -> void:
	match what:
		"look":
			_path = data[0]
			_told = []
			_fixed = HELD   # What is so as a node is first looked at is no news to wait for
		"changed":
			for id: int in data[1]:
				_change(_node(id), _field(data[0]), _with_nodes(data[1][id]))


static func _node(id: int) -> Node:
	return instance_from_id(id) as Node if is_instance_id_valid(id) else null


static func _field(property: String) -> StringName:
	return StringName(property.trim_prefix("Members/"))


# A value the editor sent, with its nodes
static func _with_nodes(v: Variant) -> Variant:
	if v is Array:
		return v.map(_with_nodes)
	if v is Dictionary:
		if v.size() == 1 and v.has(OBJECT):
			return instance_from_id(v[OBJECT]) if is_instance_id_valid(v[OBJECT]) else null
		var out := {}
		for k in v:
			out[_with_nodes(k)] = _with_nodes(v[k])
		return out
	return v


# Godot has given the node the value already
func _change(node: Node, field: StringName, v: Variant) -> void:
	if node == null or not _runner._game_fields(node).has(field):
		return   # A plain variable or property, which Godot alone has
	var why: String = _runner._change_field(node, field, v)
	if why == "":
		_changed[[node.get_instance_id(), field]] = SETTLES
		return
	_changed.erase([node.get_instance_id(), field])
	_runner._show_again(node, field)
	refuse.call("Can't change %s of %s: %s" % [field, node.name, why])
