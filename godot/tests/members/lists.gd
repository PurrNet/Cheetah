class_name Lists
extends SimulatedIdentity

# Test-only: workers that each return a kind of list, as long as asked (play.gd: what taking one costs the frame it
# comes in, and that it is what the function makes, of the type it says)

# This machine's: the build has to read which function each start names
static func _start(what: String, count: int) -> SimulatedTask:
	match what:
		"floats": return Simulated.start_worker(floats, count)
		"places": return Simulated.start_worker(places, count)
		"flat": return Simulated.start_worker(flat, count)
		"numbers": return Simulated.start_worker(numbers, count)
		"colors": return Simulated.start_worker(colors, count)
		"typed": return Simulated.start_worker(typed, count)
		_: return Simulated.start_worker(signs, count)


static func floats(count: int) -> PackedFloat32Array:
	var made: PackedFloat32Array = []
	made.resize(count)
	for i in range(count):
		made[i] = i * 0.5
	return made


static func places(count: int) -> PackedVector3Array:
	var made: PackedVector3Array = []
	made.resize(count)
	for i in range(count):
		made[i] = Vector3(i, i * 0.5, -i)
	return made


static func flat(count: int) -> PackedVector2Array:
	var made: PackedVector2Array = []
	made.resize(count)
	for i in range(count):
		made[i] = Vector2(i, -i)
	return made


static func numbers(count: int) -> PackedInt32Array:
	var made: PackedInt32Array = []
	made.resize(count)
	for i in range(count):
		made[i] = i - 3
	return made


static func colors(count: int) -> PackedColorArray:
	var made: PackedColorArray = []
	made.resize(count)
	for i in range(count):
		made[i] = Color(i * 0.25, 0.5, 1.0, 1.0)
	return made


static func typed(count: int) -> Array[float]:
	var made: Array[float] = []
	for i in range(count):
		made.append(i * 0.5)
	return made


static func signs(count: int) -> Array[bool]:
	var made: Array[bool] = []
	for i in range(count):
		made.append(i % 3 == 0)
	return made
