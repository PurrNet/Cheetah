class_name DataLand
extends SimulatedIdentity

# Test-only: workers that take data classes and return them, and one that changes what it's passed, which is its own.
# play.gd waits for `_said`

class Order:
	var first := 0
	var size := 4
	func _init(from: int, wide: int) -> void:
		first = from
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
var _asked := false
var _said := ""


#@simulate
func _step(_delta: float) -> void:
	n += 1


func _process(_delta: float) -> void:
	if _asked:
		return
	_asked = true
	var from := Order.new(1, 2)
	var piece: Piece = await Simulated.worker(build, from)
	var top: Tile = await Simulated.worker(highest, piece.tiles)
	var none: Tile = await Simulated.worker(highest, [] as Array[Tile])
	var raised: Array[Tile] = await Simulated.worker(DataLand.raised, piece.tiles, top)
	var down: int = await Simulated.worker(count_down, 5)
	var all: AABB = await Simulated.worker(around, [AABB(Vector3.ZERO, Vector3.ONE), AABB(Vector3(3, 4, 5), Vector3.ONE)] as Array[AABB])
	piece.raise(1.0)   # an object of this script's, with its functions
	_said = "size %d, heights %s, tiles %s, marks %s, by_id %s, best %s, top %s, none %s, raised %s, down %d, around %s" % [from.size,
		piece.heights, piece.tiles.map(func(t: Tile) -> float: return t.height), piece.tiles[3].marks,
		piece.by_id.keys(), piece.best.height, top.height, none, raised.map(func(t: Tile) -> float: return t.height), down, all]


func build(from: Order) -> Piece:
	var made := Piece.new()
	from.size *= 1
	for i in from.size * from.size:
		var t := Tile.new()
		t.height = i + from.first
		t.marks.append(i)
		made.heights.append(t.height)
		made.tiles.append(t)
		made.by_id[i] = Tile.new()
	made.raise(2.0)
	made.best = Tile.new()
	made.best.height = 0.5
	from.size = 100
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


func around(boxes: Array[AABB]) -> AABB:
	var all := boxes[0]
	for box in boxes:
		all = all.merge(box)
	return all


func count_down(times: int) -> int:
	var sum := 0
	while times > 0:
		sum += times
		times -= 1
	return sum
