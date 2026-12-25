class_name Slides3D
extends SimulatedCharacterBody3D

# What a CharacterBody3D's moves met, read as Godot's KinematicCollision3D: move_and_slide's, each and the last, and
# move_and_collide's, which is null for none. Each is of one touch, Godot's index 0

var hits := 0
var steep := 0.0
var fell := Vector3.ZERO
var seen: Node3D


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	move_and_slide()
	for i in get_slide_collision_count():
		var c := get_slide_collision(i)
		if c.get_collider() is Slides3D:
			hits += c.get_collision_count()
		steep = maxf(steep, c.get_angle())
	for i in 2:
		hits += i
	var last := get_last_slide_collision()
	if last and get_real_velocity().length() < 0.1:
		fell = last.get_remainder() + get_last_motion()
	var hit: KinematicCollision3D = move_and_collide(velocity * delta)
	if hit != null:
		seen = hit.get_collider(0)
		velocity = velocity.bounce(hit.get_normal(0))
		fell = hit.get_travel() + hit.get_position()
		steep = hit.get_angle(0, Vector3.RIGHT)
	if not move_and_collide(Vector3.DOWN * delta):
		hits = 0
