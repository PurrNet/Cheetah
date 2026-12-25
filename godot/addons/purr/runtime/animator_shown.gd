## What the match shows of its animators, for this machine's own code that asks one: a PurrAnimator's reads, in GDScript
## (purr_animator.gd) and C# (csharp/Api/PurrAnimator.cs) alike, which the runner's one of these answers. A field is read
## from the frame's view where it's first asked, and kept until the next frame.
extends RefCounted

const TYPE := "Animator.Animated"

var _runner: Node   # Without its type: the runner names this script
var _read := {}     # an animator's instance id: {field: value}, of this frame
var _said := {}     # What this game was told it can't change


func _init(runner: Node) -> void:
	_runner = runner


## A frame of the match was shown: what was read is the one's before
func next_frame() -> void:
	if not _read.is_empty():
		_read.clear()


## A game opened: it is told again what it can't change
func next_game() -> void:
	_read.clear()
	_said.clear()


# A field of the match's Animated of the node `animator` is a child of, null where the match shows none
func _field(animator: Node, field: String) -> Variant:
	var id := animator.get_instance_id()
	var read: Dictionary = _read.get(id, {})
	if read.has(field):
		return read[field]
	var value = null
	var key := _entity_of(animator)
	if key != "" and _runner.simulation != null and _runner.schema != null:
		var ids := key.split(":")
		var got: Array = _runner.simulation._shown_field(int(ids[0]), int(ids[1]), _runner.schema.type_named(TYPE), field)
		if not got.is_empty():
			value = got[0]
	read[field] = value
	_read[id] = read
	return value


# Its node's entity, by the key the runner's _by_entity has it by: looked for once, and kept on the animator
func _entity_of(animator: Node) -> String:
	var node := animator.get_parent()
	if node == null:
		return ""
	var key: String = animator.get_meta(&"purr_entity", "")
	if key == "" or not is_same(_runner._by_entity.get(key), node):
		var found = _runner._by_entity.find_key(node)
		key = found if found != null else ""
		animator.set_meta(&"purr_entity", key)
	return key


## Whether the match shows the node `animator` is a child of, with its animator
func shows(animator: Node) -> bool:
	return _field(animator, "speed") != null


func speed(animator: Node, own: float) -> float:
	var now = _field(animator, "speed")
	return now if now != null else own


func root_motion(animator: Node, own: bool) -> bool:
	var now = _field(animator, "applyRootMotion")
	return now if now != null else own


func parameters(animator: Node) -> int:
	var values = _field(animator, "values")
	return values.size() if values != null else 0


## A parameter's value by its name's hash, 0 for one the animator hasn't
func value(animator: Node, id: int) -> float:
	var hashes = _field(animator, "parameterHashes")
	var at: int = hashes.find(id) if hashes != null else -1
	var values = _field(animator, "values") if at >= 0 else null
	return values[at] if values != null and at < values.size() else 0.0


func layers(animator: Node) -> int:
	var names = _field(animator, "layerNames")
	return names.size() if names != null else 0


func layer_name(animator: Node, layer: int) -> String:
	return _field(animator, "layerNames")[layer] if layer >= 0 and layer < layers(animator) else ""


func layer_index(animator: Node, called: String) -> int:
	var names = _field(animator, "layerNames")
	return names.find(called) if names != null else -1


func weight(animator: Node, layer: int) -> float:
	if layer == 0:
		return 1.0
	var weights = _field(animator, "weights")
	return weights[layer] if weights != null and layer > 0 and layer < weights.size() else 0.0


## A layer's state, or the one it is in transition to: animator.purr's StateInfo, {} for none
func state(animator: Node, layer: int, next := false) -> Dictionary:
	var states = _field(animator, "shownStates")   # A layer each, then a layer each of the next ones
	var count: int = states.size() / 2 if states != null else 0
	if layer < 0 or layer >= count:
		return {}
	var now: Dictionary = states[layer + count if next else layer]
	return now if now.state >= 0 else {}


## A layer's transition: animator.purr's TransitionInfo, {} while it has none
func transition(animator: Node, layer: int) -> Dictionary:
	if state(animator, layer, true).is_empty():
		return {}
	var transitions = _field(animator, "shownTransitions")
	return transitions[layer] if transitions != null and layer < transitions.size() else {}


func has_state(animator: Node, layer: int, id: int) -> bool:
	var states = _field(animator, "states")
	if states != null:
		for one: Dictionary in states:
			if one.layer == layer and (one.hash == id or one.pathHash == id):
				return true
	return false


## Whether the match has `animator`, whose `member` this machine's code would change ("call set_float", "set speed"): it
## is the same on every machine, so the change is left undone and said, once each member a game, with what to write
func kept(animator: Node, change: String, instead: String) -> bool:
	if not shows(animator):
		return false
	if not _said.has(change):
		_said[change] = true
		push_error("Purr: this machine's code can't %s on %s's PurrAnimator, which the match's animator plays. %s" \
			% [change, animator.get_parent().name, instead])
	return true
