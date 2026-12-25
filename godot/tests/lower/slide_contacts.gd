class_name SlideContacts
extends SimulatedCharacterBody3D

# Every shape a CharacterBody3D's slide touches, by Godot's collision index, and how many move_and_collide keeps

var touched: Array[Node3D] = []
var most := 3
var steep := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	move_and_slide()
	touched.clear()
	for i in get_slide_collision_count():
		var c := get_slide_collision(i)
		for j in c.get_collision_count():
			if c.get_normal(j).y < 0.5:
				touched.append(c.get_collider(j))
			steep = maxf(steep, c.get_angle(j, Vector3.UP))
	var hit := move_and_collide(velocity * delta, false, 0.001, false, 4)
	if hit and hit.get_collision_count() > 1:
		velocity = velocity.slide(hit.get_normal()).slide(hit.get_normal(1))
	var fewer := move_and_collide(velocity * delta, false, 0.001, false, most - 1)
	if fewer:
		global_position = fewer.get_position(fewer.get_collision_count() - 1)
