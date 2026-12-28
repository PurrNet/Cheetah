@icon("res://addons/purr/icons/PurrAnimator.svg")
class_name PurrAnimator
extends Node

## The match's animator, the same on every machine.
## Add it as a child of a simulated node and read it with `@onready var anim: PurrAnimator = $PurrAnimator`,
## or take an `anim: PurrAnimator` parameter in a `SimulatedSystem` function.
## Simulated code drives it. This machine's own code (`_process`, view lambdas) reads what the match shows this frame.
## What it would change (`set_float`, `play`, `speed`) stays as the match has it, with an error that says so.

## The `AnimationTree` to use. It needs an `AnimationNodeStateMachine`.
## Leave it empty to use a child or sibling `AnimationTree`.
@export var animation_tree: NodePath
@export var apply_root_motion := false:
	get:
		var shown := _shown()
		return shown.root_motion(self, apply_root_motion) if shown else apply_root_motion
	set(value):
		if not _kept("set apply_root_motion"):
			apply_root_motion = value
@export var speed := 1.0:
	get:
		var shown := _shown()
		return shown.speed(self, speed) if shown else speed
	set(value):
		if not _kept("set speed"):
			speed = value
## Parameters to treat as triggers, which reset when a transition uses them.
## Parameters passed to `set_trigger("...")` in simulated code are added automatically.
@export var triggers: PackedStringArray = []
## Maps BlendSpace1D/2D state names to parameter names, e.g. `{"Move": "Speed"}`. A 2D one has two, across then up:
## `{"Strafe": "x,y"}`.
@export var blend_parameters: Dictionary = {}

var layer_count: int:
	get:
		var shown := _shown()
		return shown.layers(self) if shown else 0
var parameter_count: int:
	get:
		var shown := _shown()
		return shown.parameters(self) if shown else 0
## Whether the match shows this node, with its animator
var is_initialized: bool:
	get:
		var shown := _shown()
		return shown != null and shown.shows(self)


const _Shown = preload("res://addons/purr/runtime/animator_shown.gd")


# What the match shows, which the runner reads: null with no runner, or outside the tree
func _shown() -> _Shown:
	var runner: Node = get_tree().root.get_node_or_null("Purr") if is_inside_tree() else null
	return runner.get(&"_animators") if runner else null


# Whether the match has this animator, so that a change by this machine's code is left undone, and said
func _kept(change: String, instead := "Change it in simulated code (a function given to Simulated.on or "
		+ "Simulated.command), and send a command to ask for it from here.") -> bool:
	var shown := _shown()
	return shown != null and shown.kept(self, change, instead)


const OWN_IK := "Set it every tick in simulated code (a function given to Simulated.on(tick, ...)). For IK that only this machine shows, " \
	+ "add a skeleton modifier, like LookAtModifier3D, under the Skeleton3D."


static func _hash_of(name_or_hash: Variant) -> int:
	return name_or_hash if name_or_hash is int else _StateInfo._hash(str(name_or_hash))


func _param_value(param: Variant) -> float:
	var shown := _shown()
	return shown.value(self, _hash_of(param)) if shown else 0.0


const StateInfo = _StateInfo
# (the class itself is _StateInfo: Godot refuses an inner class named like a game's own class_name)
class _StateInfo extends RefCounted:
	var short_name_hash: int = 0
	var full_path_hash: int = 0
	var normalized_time: float = 0.0
	var length: float = 0.0
	var speed: float = 1.0
	var speed_multiplier: float = 1.0
	var tag_hash: int = 0
	var loop: bool = false

	# string_to_hash's work, here as the info classes can't name PurrAnimator: a class named inside its own script (an
	# inner class naming its outer one too) ties the script to itself, and leaks it at exit
	static func _hash(name: String) -> int:
		var crc: int = 0xFFFFFFFF
		for b in name.to_utf8_buffer():
			crc ^= b
			for _k in 8:
				crc = ((crc >> 1) ^ 0xEDB88320) if (crc & 1) != 0 else (crc >> 1)
		var u: int = (~crc) & 0xFFFFFFFF
		return u - 0x100000000 if u >= 0x80000000 else u

	func is_name(state_name: String) -> bool:
		var h := _hash(state_name)
		return short_name_hash == h or full_path_hash == h

	func is_tag(tag: String) -> bool:
		return tag_hash == _hash(tag)

	# From animator.purr's StateInfo as the match shows it, {} for none
	func _take(s: Dictionary) -> void:
		if s.is_empty():
			return
		short_name_hash = s.shortNameHash
		full_path_hash = s.fullPathHash
		normalized_time = s.normalizedTime
		length = s.length
		speed = s.speed
		speed_multiplier = s.speedMultiplier
		tag_hash = s.tagHash
		loop = s.loop


const TransitionInfo = _TransitionInfo
# (the class itself is _TransitionInfo: Godot refuses an inner class named like a game's own class_name)
class _TransitionInfo extends RefCounted:
	var name_hash: int = 0
	var user_name_hash: int = 0
	var normalized_time: float = 0.0
	var duration: float = 0.0
	var any_state: bool = false

	func is_user_name(tr_name: String) -> bool:
		var h := _StateInfo._hash(tr_name)
		return name_hash == h or user_name_hash == h

	func _take(t: Dictionary) -> void:
		if t.is_empty():
			return
		name_hash = t.nameHash
		user_name_hash = t.nameHash
		normalized_time = t.normalizedTime
		duration = t.duration
		any_state = t.anyState


static func string_to_hash(name: String) -> int:
	return _StateInfo._hash(name)


func set_float(_param: Variant, _value: float, _damp_time := 0.0, _delta_time := 0.0) -> void:
	_kept("call set_float")


func set_bool(_param: Variant, _value: bool) -> void:
	_kept("call set_bool")


func set_integer(_param: Variant, _value: int) -> void:
	_kept("call set_integer")


func set_trigger(_param: Variant) -> void:
	_kept("call set_trigger")


func reset_trigger(_param: Variant) -> void:
	_kept("call reset_trigger")


func get_float(param: Variant) -> float:
	return _param_value(param)


func get_bool(param: Variant) -> bool:
	return _param_value(param) != 0.0


func get_integer(param: Variant) -> int:
	return int(_param_value(param))


func get_layer_weight(layer: int) -> float:
	var shown := _shown()
	return shown.weight(self, layer) if shown else 0.0


func set_layer_weight(_layer: int, _weight: float) -> void:
	_kept("call set_layer_weight")


func get_layer_index(layer_name: String) -> int:
	var shown := _shown()
	return shown.layer_index(self, layer_name) if shown else -1


func get_layer_name(layer: int) -> String:
	var shown := _shown()
	return shown.layer_name(self, layer) if shown else ""


func get_current_state_info(layer := 0) -> _StateInfo:
	var info := _StateInfo.new()
	var shown := _shown()
	info._take(shown.state(self, layer) if shown else {})
	return info


func get_next_state_info(layer := 0) -> _StateInfo:
	var info := _StateInfo.new()
	var shown := _shown()
	info._take(shown.state(self, layer, true) if shown else {})
	return info


func get_transition_info(layer := 0) -> _TransitionInfo:
	var info := _TransitionInfo.new()
	var shown := _shown()
	info._take(shown.transition(self, layer) if shown else {})
	return info


func is_in_transition(layer := 0) -> bool:
	var shown := _shown()
	return shown != null and not shown.state(self, layer, true).is_empty()


func has_state(layer: int, state: Variant) -> bool:
	var shown := _shown()
	return shown != null and shown.has_state(self, layer, _hash_of(state))


func play(_state: Variant, _layer := -1, _normalized_time := NAN) -> void:
	_kept("call play")


func cross_fade(_state: Variant, _duration: float, _layer := -1, _normalized_offset := NAN) -> void:
	_kept("call cross_fade")


func cross_fade_in_fixed_time(_state: Variant, _duration: float, _layer := -1, _normalized_offset := NAN) -> void:
	_kept("call cross_fade_in_fixed_time")


func rebind() -> void:
	_kept("call rebind")


# The match's IK, for this tick: set it every tick it should hold. A skeleton modifier under the Skeleton3D is the way for
# IK that only this machine shows

## Has the match put a bone at a place in the world, by turning it and the two bones above it: a hand or a foot, by its
## name in the `Skeleton3D`. Give it a weight too, with `set_ik_position_weight`.
func set_ik_position(_bone: String, _position: Vector3) -> void:
	_kept("call set_ik_position", OWN_IK)


## How far the bone goes to its place, from 0 (where the animation has it) to 1.
func set_ik_position_weight(_bone: String, _weight: float) -> void:
	_kept("call set_ik_position_weight", OWN_IK)


## Turns the bone to a rotation in the world. Give it a weight too, with `set_ik_rotation_weight`.
func set_ik_rotation(_bone: String, _rotation: Quaternion) -> void:
	_kept("call set_ik_rotation", OWN_IK)


## How far the bone turns to its rotation, from 0 (as the animation has it) to 1.
func set_ik_rotation_weight(_bone: String, _weight: float) -> void:
	_kept("call set_ik_rotation_weight", OWN_IK)


## Where in the world the limb's elbow or knee points. `bone` is the limb's end, as in `set_ik_position`.
func set_ik_hint_position(_bone: String, _position: Vector3) -> void:
	_kept("call set_ik_hint_position", OWN_IK)


## How far the elbow or knee turns to its hint, from 0 to 1.
func set_ik_hint_position_weight(_bone: String, _weight: float) -> void:
	_kept("call set_ik_hint_position_weight", OWN_IK)


## Has the head look at a place in the world. Give it a weight too, with `set_look_at_weight`.
func set_look_at_position(_position: Vector3) -> void:
	_kept("call set_look_at_position", OWN_IK)


## How far the head turns to look, and how much of it the body, the head and the eyes take, each from 0 to 1.
## `clamp_weight` is how much of a half turn it never makes.
func set_look_at_weight(_weight: float, _body_weight := 0.0, _head_weight := 1.0, _eyes_weight := 0.0, _clamp_weight := 0.5) -> void:
	_kept("call set_look_at_weight", OWN_IK)


## The bone that looks, on a skeleton whose head isn't named `Head`. It looks along its skeleton's +Z.
func set_look_at_head(_bone: String) -> void:
	_kept("call set_look_at_head", OWN_IK)
