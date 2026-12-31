class_name Pocket
extends SimulatedIdentity
# What a dictionary or an array gives where it has none, which is null in Godot, each answer added to `said`.
# none_given.answers has them, and is held to both sides as data.gd's are

var said: Array[int] = []
var bag: Dictionary[int, int] = {}
var names: Dictionary[int, String] = {}
var spots: Dictionary[int, Vector3] = {}
var line: Array[int] = []
var shelves: Array[Shelf] = [Shelf.new(), Shelf.new()]
var turns := 0


func turn() -> int:
	turns += 1
	return turns


func add(yes: bool) -> void:
	said.append(1 if yes else 0)


func held() -> Array[int]:
	return line


func found(key: int) -> int:
	var at = bag.get(key)
	if at == null:
		return -1
	return at * 10


#@simulate
func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	bag[3] = 0
	bag[1] = 7
	names[2] = ""
	spots[4] = Vector3(1, 2, 3)
	# What's there may be 0 or "", which isn't null
	add(bag.get(3) == null)
	add(bag.get(8) == null)
	add(null != bag.get(3))
	add((bag.get(8)) != null)
	add(bag.get(8, null) == null)
	add(names.get(2) == null)
	add(names.get(3) == null)
	add(spots.get(4) != null and spots.get(5) == null)
	# The key is worked out once
	add(bag.get(turn()) == null)
	add(bag.get(turn()) == null)
	said.append(turns)
	said.append(found(1))
	said.append(found(3))
	said.append(found(5))
	# Arrays
	add(line.front() == null)
	add(line.pop_back() == null)
	add(line.max() == null or line.pick_random() != null)
	line.append(0)
	line.append(5)
	line.append(6)
	line.append(9)
	add(line.front() == null)
	add(line.back() != null)
	add(line.min() != null)
	add(line.pop_front() == null)
	add(line.pop_at(-4) == null)
	add(line.pop_at(1) != null)
	add(turns > 5 and line.pop_front() != null)
	said.append(line.size())
	add(line.pop_back() != null)
	# A local that holds one
	line.append(4)
	line.append(2)
	var next = line.pop_front()
	var sum := 0
	while next != null:
		sum = sum * 10 + next
		next = line.pop_front()
	said.append(sum)
	add(next == null)
	next = 3
	next += 4
	said.append(next)
	next = null
	add(next == null)
	var spot = spots.get(4)
	if spot != null:
		spot.y = 8.0
		said.append(int(spot.y + spots[4].y))
	for key in [1, 2]:
		var had = bag.get(key)
		said.append(had if had != null else -5)
	for key in [1, 2]:
		var had = bag.get(key, 40)
		said.append(had)
	while line.pop_back() != null:
		said.append(100)
	# Of the array a function gives, which is the one kept here
	line.append(11)
	add(held().pop_back() != null)
	said.append(line.size())
	add(held().pop_back() == null)
	# In an object of an array, which is found once and after what's handed, and changed where it is
	turns = 0
	add(shelves[turn()].line.pop_back() == null)
	add(shelves[turns - 1].line.pop_at(turn() - 2) != null)
	add(shelves[1].line.pop_front() == null)
	said.append(turns * 10 + shelves[0].line.size())
	# A copy is changed alone
	add(shelves[0].line.duplicate().pop_back() == null)
	said.append(shelves[0].line.size())


class Shelf:
	var line: Array[int] = [7, 8]
