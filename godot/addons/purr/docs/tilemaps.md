<!-- Written by the framework's docs tool from its shared page tilemaps.md: edit that page and write it again, not this file. -->

# Tilemaps

Simulated code can change a tilemap's tiles: dig a tunnel, build a wall, open a door. Every machine has the same tiles, and
the colliders follow them. A rollback puts back a tile that was dug too early, and a player who joins late sees what was dug.

Set and read tiles as you do in a single-player game:

```gdscript
class_name Miner
extends SimulatedIdentity2D

@export var ground: TileMapLayer

var gold := 0

#@command @with_ownership
func dig(cell: Vector2i) -> void:
	var tile := ground.get_cell_tile_data(cell)
	if tile == null or ground.to_global(ground.map_to_local(cell)).distance_to(global_position) > 100.0:
		return
	gold += tile.get_custom_data("gold")
	ground.erase_cell(cell)
	_crumble()

#@view_call
func _crumble() -> void:
	(get_node("Crack") as AudioStreamPlayer2D).play()
```

There's nothing to add to the layer. Its TileSet's physics layer says how its tiles collide, as always.

## What a tile is

A tile is what your TileSet says it is. Simulated code reads its custom data layers (a bool, a number, a string, a vector or
a color), its terrain and its probability by the cell it's in.

The match has each TileSet as the project does, so simulated code can't change one. To change a cell, give it another tile, or
another alternative of the same tile.

## Colliders

- **Tiles that touch are one surface**, slopes too, in a square, an isometric or a hexagonal TileSet. Nothing catches where two of
  them meet.
- **Ask a little inside a tile.** The outermost sixteenth of a cell stops what moves, but a point query finds nothing there. Two
  tiles that share only part of a side leave a gap inside the surface, an eighth of a cell at most. Ask near a cell's middle, or
  with a small circle.
- **What a character's slide met** is the layer: `hit.get_collider() as TileMapLayer`. The cell it met is a little inside: `ground.local_to_map(ground.to_local(hit.get_position() - hit.get_normal()))`.
- To take a whole layer out of play, set its `enabled` to `false` in simulated code. `collision_enabled` takes away its colliders
  alone.

## What only shows

`visible`, `modulate` and `z_index` are how a layer looks on this machine. Set them in a `_process`.

## Not in the match

- **Terrains painted by code** (`set_cells_terrain_connect`, `set_cells_terrain_path`). Set each cell's tile yourself, those beside it too. Terrains you paint in the editor
  are ordinary tiles, and work.
- **A tile that's a scene.** Make the scene in simulated code where the tile is.
- **Patterns** (`get_pattern`, `set_pattern`). Keep the cells in a list of your own, and set each.
- **A layer made by code** (`TileMapLayer.new()`). Put it in a scene, and make that.
- **Another TileSet given by code.** Put the tiles a layer needs in one TileSet, or use a layer for each.
