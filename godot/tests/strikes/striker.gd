class_name RigStriker
extends SimulatedIdentity

# Test-only: has fields that its animations set (rig.tscn), goes from one to the other and back, and looks at its fist from above

enum Stance { OPEN, GUARDED, LOW }

var power := 1.0
var combo := 1
var blocking := false
var stance := Stance.OPEN
var aim := Vector3(1, 2, 3)
var spot := Vector2(1, 2)
var tint := Color(0.2, 0.4, 0.6)
var ticks := 0
var top := -1.0   # how high its fist's shape goes, -1 while that's off
@onready var anim: PurrAnimator = $PurrAnimator


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 60:
		anim.play("guard")
	if ticks == 130:
		anim.play("jab")
	var from := global_position + Vector3(2, 8, 0)
	var hit := get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(from, from + Vector3(0, -8.4, 0)))
	top = hit.position.y - global_position.y if hit else -1.0
