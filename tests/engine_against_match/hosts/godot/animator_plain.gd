class_name PurrAnimator
extends Node

# Stands in for the addon's PurrAnimator where Godot plays alone: what a plain game's script does to its AnimationTree is
# done here for the same calls. An advance expression reads the script's own variables, as the tree's base node is it

@export var animation_tree: NodePath
@export var apply_root_motion := false
@export var speed := 1.0
@export var triggers: PackedStringArray = []
@export var blend_parameters: Dictionary = {}

var values := {}
var tree: AnimationTree


func _ready() -> void:
	tree = get_node(animation_tree) if animation_tree else get_node("../AnimationTree")
	tree.active = true


func _process(_delta: float) -> void:   # As the tree itself, which is before it
	if apply_root_motion:
		var node := get_parent() as Node3D
		node.position += node.quaternion * tree.get_root_motion_position()


func set_float(name: String, value: float) -> void:
	values[name] = value
	for state: String in blend_parameters:
		var names := (blend_parameters[state] as String).split(",")
		if name in names:
			tree["parameters/%s/blend_position" % state] = value if names.size() == 1 else Vector2(values.get(names[0], 0.0), values.get(names[1], 0.0))


func set_bool(name: String, value: bool) -> void:
	if ("parameters/conditions/" + name) in tree:
		tree["parameters/conditions/" + name] = value


func play(state: String) -> void:
	(tree["parameters/playback"] as AnimationNodeStateMachinePlayback).start(state)
