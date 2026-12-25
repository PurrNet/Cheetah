class_name Sinker
extends SimulatedRigidBody3D

# Layers and masks code sets that the build can't work out: a layer held in a field, a mask cleared bit by bit with
# `&=`, a layer's number that isn't written there, and a layer past 32.

var layer := 2


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	collision_layer = layer
	collision_mask &= 2
	set_collision_layer_value(layer, true)
	set_collision_mask_value(33, false)
