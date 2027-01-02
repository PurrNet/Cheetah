class_name RigStriker2D
extends SimulatedIdentity2D

# Test-only: has fields that its animations set (rig2d.tscn), goes from one to the other and back, and looks at its fist from above

enum Stance { OPEN, GUARDED, LOW }

var power := 1.0
var combo := 1
var blocking := false
var stance := Stance.OPEN
var aim := Vector3(1, 2, 3)
var spot := Vector2(1, 2)
var tint := Color(0.2, 0.4, 0.6)
var ticks := 0
var top := 100.0   # where its fist's shape is highest, 100 while that's off
@onready var anim: PurrAnimator = $PurrAnimator


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 60:
		anim.play("guard")
	if ticks == 130:
		anim.play("jab")
	var from := global_position + Vector2(100, -400)
	var hit := get_world_2d().direct_space_state.intersect_ray(PhysicsRayQueryParameters2D.create(from, from + Vector2(0, 420)))
	top = hit.position.y - global_position.y if hit else 100.0
