class_name RigTurner
extends SimulatedIdentity

# Test-only: turns itself in another way each tick, its arm by a function, and a bolt it makes, and says the angles each
# has after it (play_angles.gd has Godot do the same)

@export var arm: Node3D
@export var bolt: PackedScene
@export var first := 0
var ticks := 0
var angles := Vector3.ZERO
var arm_angles := Vector3.ZERO
var bolt_angles := Vector3.ZERO
var made: RigBolt


#@simulate
func _step(_delta: float) -> void:
	var v := Vector3(sin(ticks * 1.7 + first) * 3.0, cos(ticks * 2.3) * 7.0, sin(ticks * 0.9) * 4.0)
	@warning_ignore("integer_division")
	match (ticks * 5 + ticks / 17 + first) % 17:
		0: rotation = v
		1: rotation += v
		2: rotation += Vector3(v.x, 0, 0)
		3: rotation -= Vector3(0, v.y, 0)
		4: rotation_degrees += Vector3(0, 0, v.z * 50.0)
		5: rotation_degrees = v * 50.0
		6: rotation = Vector3(v.x, rotation.y, rotation.z)
		7: quaternion = Quaternion.from_euler(v)
		8: quaternion = quaternion
		9: global_rotation = v
		10: global_rotation_degrees = v * 50.0
		11: position += v
		12: global_position += v
		13:
			var turned := rotation
			turned.y += v.y
			rotation = turned
		14: rotation *= 0.5
		15: rotation_degrees /= 2.0
		16: rotation_degrees -= v
	turn(arm, v)
	arm_angles = arm.rotation
	if ticks == 20:
		var one := bolt.instantiate() as RigBolt
		one.rotation = Vector3(2, 7, 0)
		add_child(one)
		made = one
	elif made != null:
		made.rotation += Vector3(0, 0.1, 0)
		bolt_angles = made.rotation
	ticks += 1
	angles = rotation


func turn(what: Node3D, by: Vector3) -> void:
	what.rotation_degrees += by
