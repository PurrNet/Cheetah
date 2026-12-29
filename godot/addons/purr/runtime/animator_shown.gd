## What the match shows of its animators, for this machine's own code that asks one: a PurrAnimator's reads, in GDScript
## (purr_animator.gd) and C# (csharp/Api/PurrAnimator.cs) alike.
extends "res://addons/purr/runtime/part_shown.gd"


func _init(runner: Node) -> void:
	super(runner, "Animator.Animated")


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


func _whose() -> String:
	return "PurrAnimator, which the match's animator plays"
