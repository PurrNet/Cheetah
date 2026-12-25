class_name Terrain
extends SimulatedIdentity

# Workers: a function `await Simulated.worker(fn, ...)` or `Simulated.start_worker(fn, ...)`
# starts on a worker thread of this machine. The call is in code the lowering doesn't read (`_process`, hud.gd), and it
# is what makes the function an `[Embed] local worker`, under the name a helper of the class has.

var cells := 0
var _heights: PackedFloat32Array   # `_`: this machine's, where what the worker made is kept
var _tallest := 0.0
var _building := false


func _ready() -> void:
	# A worker's priority is this machine's, and no binding: it may stand among them
	Simulated.worker_priority(build_heights, Simulated.BACKGROUND)
	Simulated.command(built).with_sender()
	# ...and of a function a child class writes again and starts, here unstarted (big_terrain.gd)
	Simulated.worker_priority(roughness, Simulated.URGENT)


# What the worker made goes to the match as a command's values
func built(_sender: int, count: int) -> void:
	cells = count


# Godot calls _process every frame, also while one awaits: `_building` keeps it to one worker at a time
func _process(_delta: float) -> void:
	if _building or not _heights.is_empty():
		return
	_building = true
	_heights = await Simulated.worker(build_heights, 7, 32)
	# A handle, to hurry the work or stop it: `done` gives what it made on a later frame
	var task := Simulated.start_worker(tallest, 32, 7)
	task.priority = Simulated.URGENT
	_tallest = await task.done
	_building = false
	Simulated.send_command(built, [_heights.size()])


# A worker: it has what it is passed, and the helpers it calls
func build_heights(world_seed: int, size: int) -> PackedFloat32Array:
	var heights: PackedFloat32Array = []
	heights.resize(size * size)
	for z in range(size):
		for x in range(size):
			heights[z * size + x] = height_at(x, z, world_seed)
	return heights


# A helper, which a worker calls as other code does
func height_at(x: int, z: int, world_seed: int) -> float:
	return float(x * z + world_seed) * 0.5


# A worker that only `Simulated.start_worker` names (`_process`)
func tallest(size: int, world_seed: int) -> float:
	return float(size * size + world_seed) * 0.5


# No worker here: nothing starts Terrain's own. A BigTerrain writes it again and starts that
func roughness(world_seed: int) -> float:
	return float(world_seed) * 0.5


# A `static func` is started by its class's name from any script (hud.gd)
static func label(title: String, world_seed: int) -> String:
	return str(title, " ", world_seed)


# ...and this one only by `Simulated.start_worker` there
static func caption(title: String, count: int) -> String:
	return str(title, " ", count)
