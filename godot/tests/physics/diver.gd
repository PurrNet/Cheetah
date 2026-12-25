class_name Diver
extends SimulatedRigidBody3D

# Test-only: a box on rig.tscn's floor that, at tick 30, moves itself to layer 2 and stops meeting layer 1, from code,
# and falls through the floor (layer 1, mask 1); play_physics.gd reads where it went and what it read of its layers.

var ticks := 0
var on_two := false
var meets_one := true
var layer_then := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		collision_layer = 2
		set_collision_mask_value(1, false)
		on_two = get_collision_layer_value(2)
		meets_one = get_collision_mask_value(1)
		layer_then = collision_layer
