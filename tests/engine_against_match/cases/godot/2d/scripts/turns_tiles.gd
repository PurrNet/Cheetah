class_name TurnsTiles
extends SimulatedIdentity2D

# Turns a TileMapLayer by its angle, by both names it has, and says what it reads back

@export var tiles: TileMapLayer
@export var by := 0.0
var angle := 0.0
var degrees := 0.0
var heading := 0.0


#@simulate
func _step(delta: float) -> void:
	tiles.rotation += by * delta
	angle = tiles.rotation
	tiles.rotation_degrees += 90.0 * delta
	degrees = deg_to_rad(tiles.rotation_degrees)
	heading = tiles.global_rotation
