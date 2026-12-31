class_name RigTurner2D
extends SimulatedIdentity2D

# Test-only: turns itself in another way each tick, its arm by a function, and a bolt it makes, and says the angles each
# has after it (play_angles.gd has Godot do the same)

@export var arm: Node2D
@export var bolt: PackedScene
@export var first := 0
var ticks := 0
var angles := 0.0
var arm_angles := 0.0
var bolt_angles := 0.0
var made: RigBolt2D


#@simulate
func _step(_delta: float) -> void:
	var v := cos(ticks * 2.3 + first) * 7.0
	match (ticks * 5 + first) % 11:
		0: rotation = v
		1: rotation += v
		2: rotation_degrees += v * 50.0
		3: rotation_degrees = v * 50.0
		4: global_rotation = v
		5: global_rotation_degrees = v * 50.0
		6: position += Vector2(v, v)
		7: rotation *= 0.5
		8: rotation_degrees /= 2.0
		9: rotation -= v
		10: global_position += Vector2(v, v)
	turn(arm, v)
	arm_angles = arm.rotation
	if ticks == 20:
		var one := bolt.instantiate() as RigBolt2D
		one.rotation = 7.0
		add_child(one)
		made = one
	elif made != null:
		made.rotation += 0.1
		bolt_angles = made.rotation
	ticks += 1
	angles = rotation


func turn(what: Node2D, by: float) -> void:
	what.rotation_degrees += by
