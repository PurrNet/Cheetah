class_name Bouncer
extends SimulatedCharacterBody3D

# Test-only: a character in purr_godot_physics (rig.tscn) that goes by move_and_collide between two walls, 4 m to go.

var speed := Vector3(6, 0, 0)
var bounces := 0
var facing := 0.0
var whole := 0.0
var met_x := 0.0
var off_posts := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var hit := move_and_collide(speed * delta)
	if not hit:
		return
	bounces += 1
	facing = hit.get_normal().x
	whole = (hit.get_travel() + hit.get_remainder()).x
	met_x = hit.get_position().x
	if hit.get_collider() is Post:
		off_posts += 1
	speed = speed.bounce(hit.get_normal())
