class_name EverydayLists
extends SimulatedIdentity
# Arrays, dictionaries, enums and colors as GDScript has them, each answer added to `said`. everyday_lists.answers has
# them, and is held to both sides: lower_cases.gd runs this file in Godot, and purrc_e2e_godot_everyday_lists runs its
# lowered Purr. What Godot picks at random is asked only what holds of any pick

enum Mode { IDLE, CHASE, FLEE = 7 }

const STEPS: Array[int] = [3, 5, 8]
const SPEEDS := [1.5, 2.0]
const CELLS: Array[Vector2i] = [Vector2i(1, 2), Vector2i(3, 4)]
const PALETTE := [Color.RED, Color(0.0, 0.5, 1.0)]

var said: Array[int] = []
var mode := Mode.CHASE
var tags: Array[int] = []
var speeds: Array[float] = []
var names: Dictionary[int, int] = {}
var asked := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	changes()
	searches()
	parts()
	functions()
	chance()
	maps()
	enums()
	constants()
	colors()


func changes() -> void:
	tags = [4, 1, 3]
	tags.append_array([7, 1])
	said.append_array(tags)
	said.append(tags.pop_front())
	said.append(tags.pop_at(1))
	said.append(tags.pop_at(-1))
	said.append(tags.size())
	tags.resize(4)
	tags.fill(6)
	said.append_array(tags)
	tags.assign([9, 2])
	tags[-1] = 5
	said.append(tags[-1] * 10 + tags[-2])
	said.append(made()[-1])
	said.append(asked)


func searches() -> void:
	tags = [5, 2, 5, 9, 2]
	said.append(tags.count(5))
	said.append(tags.count(4))
	said.append(tags.find(5, 1))
	said.append(tags.find(5, 3))
	said.append(tags.rfind(2))
	said.append(tags.rfind(2, 3))
	said.append(tags.rfind(5, -4))
	said.append(tags.rfind(8))
	said.append(tags.max())
	said.append(tags.min())
	speeds = [0.5, 2.5, -1.5]
	said.append(int(speeds.max() * 2.0))
	said.append(int(speeds.min() * 2.0))
	tags = [1, 3, 3, 6]
	said.append(tags.bsearch(3))
	said.append(tags.bsearch(3, false))
	said.append(tags.bsearch(4))
	said.append(tags.bsearch(9))


func parts() -> void:
	tags = [0, 1, 2, 3, 4, 5]
	said.append_array(tags.slice(2))
	said.append_array(tags.slice(1, 3))
	said.append_array(tags.slice(-2))
	said.append_array(tags.slice(0, -4))
	said.append_array(tags.slice(0, 6, 2))
	said.append_array(tags.slice(4, 1, -1))
	said.append_array(tags.slice(5, -10, -2))
	said.append(tags.slice(9).size())
	said.append(tags.slice(3, 3).size())


func functions() -> void:
	tags = [4, 1, 3, 2]
	var least := 2
	said.append_array(tags.filter(func(t: int) -> bool: return t > least))
	said.append_array(tags.map(func(t: int) -> int: return t * t))
	said.append_array(tags.filter(even).map(doubled))
	said.append(tags.reduce(func(sum: int, t: int) -> int: return sum + t))
	said.append(tags.reduce(func(sum: int, t: int) -> int: return sum * t, 2))
	said.append(made().reduce(func(sum: int, t: int) -> int: return sum + t, 0))
	said.append(asked)
	said.append(1 if tags.any(func(t: int) -> bool: return t == 3) else 0)
	said.append(1 if tags.any(func(t: int) -> bool: return t == 8) else 0)
	said.append(1 if tags.all(func(t: int) -> bool: return t > 0) else 0)
	said.append(1 if tags.all(even) else 0)
	said.append(tags.find_custom(func(t: int) -> bool: return t < 3))
	said.append(tags.find_custom(even, 1))
	said.append(tags.find_custom(func(t: int) -> bool: return t > 8))
	tags.sort_custom(func(a: int, b: int) -> bool: return a > b)
	said.append_array(tags)
	tags.sort_custom(func(a: int, b: int) -> bool: return a < b)
	said.append_array(tags)
	if tags.size() > 9 and tags.all(counted):   # the right side isn't asked
		said.append(-1)
	said.append(asked)
	tags.clear()
	said.append(1 if tags.all(even) else 0)
	said.append(1 if tags.any(even) else 0)


func chance() -> void:
	tags = [2, 4, 6]
	said.append(1 if tags.has(tags.pick_random()) else 0)
	tags.shuffle()
	said.append(tags.size())
	said.append(tags[0] + tags[1] + tags[2])


func maps() -> void:
	names = {1: 10, 2: 20}
	names.merge({2: 99, 3: 30})
	said.append(names[2])
	said.append(names[3])
	names.merge({2: 99}, true)
	said.append(names[2])
	var both := names.merged({4: 40})
	said.append(both.size() * 10 + names.size())
	said.append(names.get_or_add(5, 50))
	said.append(names.get_or_add(5, 51))
	said.append(1 if names.has_all([1, 5]) else 0)
	said.append(1 if names.has_all([1, 6]) else 0)
	names.assign({8: 80})
	said.append(names.size() * 100 + names[8])


func enums() -> void:
	said.append(Mode.size())
	said.append(Mode.values()[2])
	said.append(Mode.keys()[1].length())
	said.append(1 if Mode.find_key(mode) == "CHASE" else 0)
	for each in Mode.values():
		said.append(each)
	assert(said.size() > 0, "nothing said")


func constants() -> void:
	said.append(STEPS[1])
	said.append(STEPS.size())
	said.append(STEPS[-1])
	for step in STEPS:
		said.append(step)
	said.append(STEPS.max())
	said.append(1 if STEPS.has(8) else 0)
	said.append(int(SPEEDS[0] * 2.0))
	said.append(CELLS[1].x * 10 + CELLS[1][1])
	tags.assign(STEPS)
	tags.append(1)
	said.append(tags.size() * 10 + STEPS.size())


func colors() -> void:
	var tint := PALETTE[0]
	said.append(int(tint.r * 100.0) + int(tint.g * 10.0))
	tint = tint.lerp(PALETTE[1], 0.5)
	said.append(int(tint.r * 100.0))
	said.append(int(tint.g * 100.0))
	tint.a = 0.25
	said.append(int(tint.a * 100.0))


func made() -> Array[int]:
	asked += 1
	return [6, 7, asked]


func even(n: int) -> bool:
	return n % 2 == 0


func doubled(n: int) -> int:
	return n * 2


func counted(n: int) -> bool:
	asked += 1
	return n > 0
