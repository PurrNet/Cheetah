class_name RigTile2D
extends SimulatedIdentity2D

# Test-only: moves and turns a TileMapLayer with nothing to collide with, which stands on a plain node, puts a tile in one that has
# (rig2d.tscn), and says where they are

@export var ground: TileMapLayer
@export var wall: TileMapLayer
var ticks := 0
var at := Vector2.ZERO
var turn := 0.0
var cell_at := Vector2.ZERO
var wall_at := Vector2.ZERO
var wall_cell := Vector2i.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 20:
		ground.position += Vector2(1, 0.5)
	if ticks == 5:
		ground.rotation = 0.4
	if ticks == 8:
		wall.set_cell(Vector2i(2, 1), 0, Vector2i(0, 0))
	at = ground.position
	turn = ground.rotation
	cell_at = ground.to_global(ground.map_to_local(Vector2i(2, 1)))
	wall_at = wall.to_global(wall.map_to_local(Vector2i(2, 1)))
	wall_cell = wall.local_to_map(wall.to_local(wall_at))
