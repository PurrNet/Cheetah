class_name Slider
extends SimulatedCharacterBody3D
# slides_in_line.gd in 3D, where a collision has contacts

var met := 0
var at := Vector3.ZERO


#@simulate
func slide(_delta: float) -> void:
	move_and_slide()
	at = get_slide_collision(0).get_normal()
	met += get_last_slide_collision().get_collision_count()
	for i in get_slide_collision_count():
		for j in get_slide_collision(i).get_collision_count():
			at += get_slide_collision(i).get_normal(j)
			var who := get_slide_collision(i).get_collider(j) as CharacterBody3D
			if who:
				met += 1
