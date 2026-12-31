extends SimulatedCharacterBody2D

# Walks into a wall of tiles and takes out each it meets

var taken := 0
var on_floor := 0


#@simulate
func _step(delta: float) -> void:
	velocity = Vector2(80.0, velocity.y + 980.0 * delta)
	move_and_slide()
	if is_on_floor():
		on_floor += 1
	for i in get_slide_collision_count():
		var hit := get_slide_collision(i)
		var layer := hit.get_collider() as TileMapLayer
		if layer and hit.get_normal().x < -0.5:
			var cell := layer.local_to_map(layer.to_local(hit.get_position() - hit.get_normal() * 4.0))
			if layer.get_cell_source_id(cell) != -1:
				layer.erase_cell(cell)
				taken += 1
