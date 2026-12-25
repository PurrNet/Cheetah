class_name WallSlider
extends SimulatedCharacterBody3D

# Test-only: a character in purr_godot_physics (rig.tscn) that walks on a floor into a Post, and reads what it slid along.

var met := 0
var posts := 0
var steep := 0.0
var walked := 0.0
var real := 9.0
var last := 9.0
var none_before := true


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	if get_last_slide_collision() != null and met == 0:
		none_before = false
	velocity = Vector3(6, -3, 0)
	move_and_slide()
	met = maxi(met, get_slide_collision_count())
	for i in range(get_slide_collision_count()):
		var c := get_slide_collision(i)
		if c.get_collider() is Post:
			posts += 1
			steep = c.get_angle()
	var end := get_last_slide_collision()
	if end and end.get_normal().x < -0.9:
		real = get_real_velocity().x
		last = get_last_motion().x
	else:
		walked = maxf(walked, get_real_velocity().x)
