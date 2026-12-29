class_name Tiles
extends SimulatedSystem


#@simulate
static func count(tile: Tile) -> void:
	tile.mine += 1
