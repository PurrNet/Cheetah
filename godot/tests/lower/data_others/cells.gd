class_name Cells
extends SimulatedIdentity
class Cell:
	var n := 0
	var at := Vector2i.ZERO
	func full() -> bool:
		return n >= 4
var grid: Dictionary[Vector2i, Cell] = {}
var a := Cell.new()
var b := Cell.new()
func _ready() -> void:
	Simulated.on(tick, _step)
func _step(_delta: float) -> void:
	grid[Vector2i(1, 2)] = Cell.new()
	var c := grid.get(Vector2i(1, 2))
	if c != null:
		c.n += 1
	for k in grid:
		grid[k].n += 1
	for v in grid.values():
		v.n += 1
	if grid.has(Vector2i(1, 2)):
		grid[Vector2i(1, 2)].at.x += 1
	var x := a.n if a.n > b.n else b.n
	var y := x
	a.n += y
	match grid[Vector2i(1, 2)].n:
		1: a.n = 2
		_: b.n = 3
	grid.erase(Vector2i(1, 2))
