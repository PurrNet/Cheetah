class_name Slider
extends SimulatedCharacterBody2D
# What a slide met, asked in one line with no local for the collision: Godot has these methods change something, and they don't

var met := 0
var at := Vector2.ZERO
var other: Node2D


#@simulate
func slide(_delta: float) -> void:
	move_and_slide()
	at = get_slide_collision(0).get_normal()
	if get_slide_collision(met).get_collider() == other:
		met += 1
	for i in get_slide_collision_count():
		var wall := get_slide_collision(i).get_collider()
		if wall:
			met += 1
		var layer := get_slide_collision(i).get_collider() as TileMapLayer
		if layer:
			layer.clear()
	if get_last_slide_collision():
		at = get_last_slide_collision().get_position()
	met += int(get_last_slide_collision().get_angle() * 2.0)
	at = move_and_collide(at, true).get_remainder()
