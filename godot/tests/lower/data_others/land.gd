class_name Land
extends SimulatedIdentity

class Order:
	var seed_from := 0
	var size := 4
	func _init(from: int, wide: int) -> void:
		seed_from = from
		size = wide

class Tile:
	var height := 0.0
	var marks: Array[int] = []

class Piece:
	var heights: PackedFloat32Array = []
	var tiles: Array[Tile] = []
	var by_id: Dictionary[int, Tile] = {}
	var best: Tile
	func raise(by: float) -> void:
		for t in tiles:
			t.height += by

var n := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	n += 1


func _process(_delta: float) -> void:
	var some: Array[int] = []
	var p: Piece = await Simulated.worker(build, Order.new(1, 2), some)
	var q: Tile = await Simulated.worker(highest, p.tiles)
	var _r: Array[Tile] = await Simulated.worker(Land.raised, p.tiles, q)


func build(from: Order, _some: Array[int]) -> Piece:
	var made := Piece.new()
	for i in from.size * from.size:
		var t := Tile.new()
		t.height = i + from.seed_from
		t.marks.append(i)
		made.tiles.append(t)
		made.heights.append(made.tiles[-1].height)
		made.by_id[i] = Tile.new()
	made.raise(2.0)
	made.best = Tile.new()
	from.size += 1
	return made


func highest(tiles: Array[Tile]) -> Tile:
	if tiles.is_empty():
		return null
	var at := 0
	for i in tiles.size():
		if tiles[i].height > tiles[at].height:
			at = i
	return tiles.pop_at(at)


static func raised(tiles: Array[Tile], by: Tile) -> Array[Tile]:
	for t in tiles:
		t.height += by.height
	return tiles
