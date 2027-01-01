## Tiles of a TileMapLayer with a Linear Velocity: painted, and laid by code
extends "res://harness/cases_2d.gd"

const SPEEDS := [Vector2.ZERO, Vector2(100, 0), Vector2(-100, 0), Vector2(0, -300)]   # of the tile at 0, 1, 2 and 3 in the atlas
const NEAR := {"place": {"within": 10.0, "ticks": 2}}


# A row of tiles, their top at y = 0: each kind's cells, by x
func _tiles(kinds: Dictionary, name := "Tiles") -> TileMapLayer:
	var set := TileSet.new()
	set.tile_size = Vector2i(64, 64)
	set.add_physics_layer()
	var atlas := TileSetAtlasSource.new()
	atlas.texture = PlaceholderTexture2D.new()
	atlas.texture.size = Vector2(256, 64)
	atlas.texture_region_size = Vector2i(64, 64)
	set.add_source(atlas, 0)
	for i in SPEEDS.size():
		atlas.create_tile(Vector2i(i, 0))
		var tile := atlas.get_tile_data(Vector2i(i, 0), 0)
		tile.add_collision_polygon(0)
		tile.set_collision_polygon_points(0, 0, [Vector2(-32, -32), Vector2(32, -32), Vector2(32, 32), Vector2(-32, 32)])
		tile.set_constant_linear_velocity(0, SPEEDS[i])
	var layer := add(TileMapLayer.new(), name) as TileMapLayer
	layer.tile_set = set
	for kind: int in kinds:
		for x: int in kinds[kind]:
			layer.set_cell(Vector2i(x, 0), 0, Vector2i(kind, 0))
	return layer


func _crate(at: Vector2, values := {}) -> RigidBody2D:
	var crate := body(RigidBody2D.new(), "Crate", box(Vector2(50, 50)), at) as RigidBody2D
	for name: String in values:
		crate.set(name, values[name])
	return crate


func cases() -> void:
	var slippery := PhysicsMaterial.new()   # (one that rubs harder tips over)
	slippery.friction = 0.3
	for laid: bool in [false, true]:
		var by_code := "_of_the_match" if laid else ""
		var row := func(kinds: Dictionary) -> void:
			var tiles := _tiles(kinds)
			if laid:
				script(add(Node2D.new(), "Painter"), "painter", {"tiles": tiles})
		scenario("crate_on_tiles_that_carry" + by_code, 2.0, "A crate lies on tiles with a Linear Velocity.", NEAR)
		row.call({1: range(-10, 10)})
		watch(_crate(Vector2(0, -25)), "place")
		scenario("crate_on_two_speeds" + by_code, 2.5, "A crate is carried from tiles that go one way to those that go back.", NEAR)
		row.call({1: range(-10, 3), 2: range(3, 12)})
		watch(_crate(Vector2(0, -25), {"physics_material_override": slippery}), "place")
		scenario("crate_slides_onto_tiles_that_carry" + by_code, 2.5, "A crate slides from plain tiles onto those that go back.", NEAR)
		row.call({0: range(-10, 3), 2: range(3, 40)})
		watch(_crate(Vector2(0, -25.5), {"linear_velocity": Vector2(500, 0), "physics_material_override": slippery}), "place")
		scenario("crate_on_tiles_that_throw" + by_code, 0.9, "A crate falls on tiles whose Linear Velocity is up.", NEAR)
		row.call({3: range(-10, 10)})
		watch(_crate(Vector2(0, -75)), "place")
		scenario("character_on_tiles_that_carry" + by_code, 3.0, "A character is carried from tiles that go one way to plain ones.")
		row.call({1: range(-10, 3), 0: range(3, 12)})
		watch(walker(Vector2(0, -3)), "place floor")
		scenario("character_walks_onto_tiles_that_carry" + by_code, 2.5, "A character walks from plain tiles onto those that go back.")
		row.call({0: range(-10, 3), 2: range(3, 40)})
		watch(walker(Vector2(0, -3), {"run": 200.0}), "place floor")
	scenario("crate_over_tiles_that_are_off", 1.0, "A crate falls past the tiles of a layer that's off, onto those of one that's on.", NEAR)
	_tiles({0: range(-10, 10)}, "Off").enabled = false
	_tiles({0: range(-10, 10)}).position.y = 100.0
	watch(_crate(Vector2(0, -75)), "place")
	scenario("character_on_tiles_laid_under_it", 2.0, "Code puts tiles that carry in the place of plain ones, under a character.", {"place": {"within": 5.0, "ticks": 2}})
	script(add(Node2D.new(), "Painter"), "painter", {"tiles": _tiles({0: range(-10, 12)}), "at": 30, "to": 1})
	watch(walker(Vector2(0, -3)), "place floor")
