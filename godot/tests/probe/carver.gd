class_name Carver
extends SimulatedIdentity

# Test-only, in purr_godot_demo's arena (run.cmake): once the match has it, its _process awaits two workers of the
# built game, then starts more by their handles. A terrain sample takes the heights,
# a list of cells and a map of offsets together. Editing those containers after starting must leave the sample alone.

var _asked := false                 # `_`: this machine's
var _heights: PackedFloat32Array
var _label := ""
var _asked_frame := -1              # Engine.get_process_frames() when the first worker was started
var _heights_frame := -1            # ...and when its heights came back
var _urgent: SimulatedTask          # a start by its handle, hurried
var _own_priority := -1             # ...the priority it had before that: the worker's own, which _ready set
var _peak := 0.0                    # ...and what its `done` gave
var _started_frame := -1            # the frame the handles were started in
var _peak_frame := -1               # ...and the one `done` was emitted in
var _stopped: SimulatedTask         # one cancelled as it was started
var _stopped_heard := false
var _unawaited: SimulatedTask       # one nothing awaits: its `finished` and `value` say what it made
var _sample: SimulatedTask
var _sample_started := false


func _ready() -> void:
	Simulated.worker_priority(peak, Simulated.BACKGROUND)


func _process(_delta: float) -> void:
	if _asked or not alive:
		return
	_asked = true
	_asked_frame = Engine.get_process_frames()
	_heights = await Simulated.worker(build_heights, 7, 8)
	_heights_frame = Engine.get_process_frames()
	_label = await Simulated.worker(Carver.label, "Hills", 7)
	_started_frame = Engine.get_process_frames()
	_urgent = Simulated.start_worker(peak, 7, 8)
	_own_priority = _urgent.priority
	_urgent.priority = Simulated.URGENT
	var heights := _heights.duplicate()
	var cells: Array[int] = [63, 0, 27]
	var offsets: Dictionary[int, float] = {63: 1.5, 27: -0.5}
	_sample = Simulated.start_worker(sample_heights, heights, cells, offsets)
	_stopped = Simulated.start_worker(sample_heights, heights, cells, offsets)
	_sample_started = _sample._work != 0 and _stopped._work != 0
	_stopped.done.connect(func(_made: Variant) -> void: _stopped_heard = true)
	_stopped.cancel()
	heights[63] = -100.0
	cells[1] = 9
	offsets.clear()
	_unawaited = Simulated.start_worker(Carver.label, "Peaks", 9)
	_peak = await _urgent.done
	_peak_frame = Engine.get_process_frames()


# Whole numbers and halves: the game's 32-bit floats and GDScript's make the same values
func build_heights(salt: int, size: int) -> PackedFloat32Array:
	var heights: PackedFloat32Array = []
	heights.resize(size * size)
	for z in range(size):
		for x in range(size):
			heights[z * size + x] = height_at(x, z, salt)
	return heights


func height_at(x: int, z: int, salt: int) -> float:
	return float(x * z + salt) * 0.5


func sample_heights(heights: PackedFloat32Array, cells: Array[int], offsets: Dictionary[int, float]) -> PackedFloat32Array:
	var samples: PackedFloat32Array = []
	for cell in cells:
		samples.append(heights[cell] + offsets.get(cell, 0.0))
	return samples


# The highest of them, which is the last: the worker only `Simulated.start_worker` names
func peak(salt: int, size: int) -> float:
	return height_at(size - 1, size - 1, salt)


static func label(title: String, salt: int) -> String:
	return str(title, " ", salt)


# Lists as long as a terrain's, which native.gd takes back and times
static func ramp(count: int) -> PackedFloat32Array:
	var made: PackedFloat32Array = []
	made.resize(count)
	for i in range(count):
		made[i] = float(i) * 0.5
	return made


static func points(count: int) -> PackedVector3Array:
	var made: PackedVector3Array = []
	made.resize(count)
	for i in range(count):
		made[i] = Vector3(float(i), 2.0, -1.0)
	return made


static func numbers(count: int) -> Array[int]:
	var made: Array[int] = []
	for i in range(count):
		made.append(i * 3)
	return made


static func scale(xs: PackedFloat32Array) -> void:
	for i in range(xs.size()):
		xs[i] = xs[i] * 2.0


static func touch(xs: PackedInt32Array, ys: PackedInt32Array) -> int:
	xs[0] = 17
	return ys[0]
