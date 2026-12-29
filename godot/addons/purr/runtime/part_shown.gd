## What the match shows of a node that is a part of the one above it, for this machine's own code that asks it: a
## PurrAnimator's reads (animator_shown.gd) and a PurrNavigationAgent3D's (agent_shown.gd), in GDScript and C# alike, which
## the runner's one of each answers. A field is read from the frame's view where it's first asked, and kept until the next
## frame.
extends RefCounted

var _type := ""     # The match's component that it is
var _runner: Node   # Without its type: the runner names this script
var _read := {}     # a part's instance id: {field: value}, of this frame
var _said := {}     # What this game was told it can't change


func _init(runner: Node, type: String) -> void:
	_runner = runner
	_type = type


## A frame of the match was shown: what was read is the one's before
func next_frame() -> void:
	if not _read.is_empty():
		_read.clear()


## A game opened: it is told again what it can't change
func next_game() -> void:
	_read.clear()
	_said.clear()


# A field of the component of the node that `part` is a child of, null where the match shows none
func _field(part: Node, field: String) -> Variant:
	var id := part.get_instance_id()
	var read: Dictionary = _read.get(id, {})
	if read.has(field):
		return read[field]
	var value = null
	var key := _entity_of(part)
	if key != "" and _runner.simulation != null and _runner.schema != null:
		var ids := key.split(":")
		var got: Array = _runner.simulation._shown_field(int(ids[0]), int(ids[1]), _runner.schema.type_named(_type), field)
		if not got.is_empty():
			value = got[0]
	read[field] = value
	_read[id] = read
	return value


# Its node's entity, by the key the runner's _by_entity has it by: looked for once, and kept on the part
func _entity_of(part: Node) -> String:
	var node := part.get_parent()
	if node == null:
		return ""
	var key: String = part.get_meta(&"purr_entity", "")
	if key == "" or not is_same(_runner._by_entity.get(key), node):
		var found = _runner._by_entity.find_key(node)
		key = found if found != null else ""
		part.set_meta(&"purr_entity", key)
	return key


## Whether the match shows the node `part` is a child of, with it
func shows(_part: Node) -> bool:
	return false


# What the match does with it, as what's said of it goes on: "PurrAnimator, which the match's animator plays"
func _whose() -> String:
	return ""


## Whether the match has `part`, whose `member` this machine's code would change ("call set_float", "set speed"): it
## is the same on every machine, so the change is left undone and said, once each member a game, with what to write
func kept(part: Node, change: String, instead: String) -> bool:
	if not shows(part):
		return false
	if not _said.has(change):
		_said[change] = true
		push_error("Purr: this machine's code can't %s on %s's %s. %s" % [change, part.get_parent().name, _whose(), instead])
	return true
