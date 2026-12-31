class_name RigSpinner2D
extends SimulatedIdentity2D

# Test-only: turns two TileMapLayers by the angle each has, the tiles of one solid, by one name of it and then the other

@export var ground: TileMapLayer
@export var plants: TileMapLayer
var ticks := 0
var ground_angles := 0.0
var plants_angles := 0.0


#@simulate
func _spin(_delta: float) -> void:
	if ticks % 3 == 0:
		ground.rotation += 0.4
		plants.rotation -= 0.4
	else:
		ground.rotation_degrees += 20.0
		plants.rotation_degrees -= 20.0
	ticks += 1
	ground_angles = ground.rotation
	plants_angles = plants.rotation
