class_name Everyday
extends SimulatedIdentity
# GDScript as it is written every day, each answer added to `said`. everyday.answers has them, and is held to both sides:
# lower_cases.gd runs this file in Godot, and purrc_e2e_godot_everyday runs its lowered Purr

enum { WALK = 1 << 0, RUN = 1 << 1, BOTH = (1 << 0) | (1 << 1), NEITHER = -1 }
enum Mode { IDLE, CHASE, FLEE = 7 }

var said: Array[int] = []
var hp := 3
var mode := Mode.CHASE
var tags: Array[int] = []
var names: Dictionary[int, int] = {}
var living: bool:
	get:
		return hp > 0
var half: int: get = half_hp


#@simulate
func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	loops()
	branches()
	calls()
	values()
	nulls()
	deeper()


func loops() -> void:
	for i in 3:
		said.append(i)
	for i in range(8, 0, -3):
		said.append(i)
	for i in range(2, 9, half):
		said.append(i)
	tags = [1, 2]
	for i in range(tags.size()):   # the count as the loop began
		tags.append(i)
	for i in tags.size():
		tags[i] += 10
	for t in tags:
		said.append(t)
	for i in range(4):   # `i` set in the body: the next turn has its own
		i *= 2
		said.append(i)
	for t in tags:
		t += 1
		said.append(t)
	for n in [5, 6]:
		said.append(n)
	for letter in "a-b-":
		if letter == "-":
			said.append(100)
			continue
		said.append(letter.length())
	var turns := 0; var left := 10
	while left > 0 and turns < 50: left -= 3; turns += 1
	said.append(turns)
	while grown([1, 2]) + turns < 9:   # what the test needs is made each time
		turns += 1
	said.append(turns)


func branches() -> void:
	for n in 5:
		match n:
			0:
				said.append(200)
			1, 2:
				said.append(201)
			var other when other > 3:
				said.append(other)
			var other:
				said.append(other * 100)
	for n in 4:
		match [n, tags.size()]:
			[0, _]:
				said.append(300)
			[1, 4], [2, 5]:
				said.append(301)
			[var a, var b] when a == 2:
				said.append(a * 10 + b)
			[_, ..]:
				said.append(303)
	for size in 4:
		var list: Array[int] = []
		for i in size:
			list.append(i + 1)
		match list:
			[]:
				said.append(400)
			[1]:
				said.append(401)
			[1, var second]:
				said.append(400 + second)
			[1, ..]:
				said.append(409)
	if hp > 5:
		said.append(1)
	elif grown([1]) == 2:
		said.append(410)
	else:
		said.append(2)
	if hp > 5 and grown(tags) > 0:   # the left side is false, so `tags` stays
		said.append(3)
	if hp == 3 or grown(tags) > 0:
		said.append(411)
	said.append(tags.size())
	said.append(grown(tags) if hp == 3 else grown(tags) + grown(tags))
	said.append(int(not tags.is_empty()))
	said.append(int(3 not in tags))


func calls() -> void:
	said.append(sum())
	said.append(sum(4))
	said.append(sum(4, 5))
	said.append(sum(4, 5, Mode.FLEE))
	said.append(Everyday.twice(21))
	said.append(countdown(5))
	fill(tags, 2)
	fill_both(tags, names)
	for t in tags:
		said.append(t)
	said.append(names[8])
	said.append(changed_copy(tags))
	said.append(tags.size())
	said.append(int(living) + half)
	said.append(int(self.living))


func values() -> void:
	const TOP := 6
	const STEP: int = TOP * 2
	said.append(STEP)
	said.append(WALK + RUN * 10 + BOTH * 100)
	said.append(NEITHER)
	said.append(2 ** 10)
	var power := 3
	power **= 3
	said.append(power)
	said.append((-2) ** 3)
	said.append(int(2.0 ** 3 / 3.0))
	var joined := tags + [70, 71]
	joined += [72]
	said.append(joined.size())
	said.append(joined[-1 + joined.size()])
	var row: Array[int] = [40, 41, 42, 43, 44, 45, 46, 47]
	said.append(row[Mode.FLEE])
	said.append(&"name".length())
	said.append(str(^"Hud//Score/").length())
	var lines := """two
lines"""
	said.append(lines.length())


static func twice(n: int) -> int:
	return n * 2


func half_hp() -> int:
	return hp / 2 + 1


func sum(a: int = 1, b := 2, m: Mode = Mode.CHASE) -> int:
	return a * 100 + b * 10 + int(m)


func countdown(from: int) -> int:
	var steps := 0
	while from > 0:
		from -= 2
		steps += 1
	return steps * 10 + from


# What a function does to the array it is handed, the caller's array has
func grown(list: Array[int]) -> int:
	list.append(9)
	return list.size()


func fill(list: Array[int], count: int) -> void:
	list.clear()
	for i in count:
		list.append(i)


func fill_both(list: Array[int], into: Dictionary[int, int]) -> void:
	fill(list, 3)
	list[0] = 50
	into[8] = list.size()


func changed_copy(list: Array[int]) -> int:
	list = list.duplicate()
	list.append(1)
	return list.size()


# null is false in a condition, on either side of an `if else`
func nulls() -> void:
	var some := 5
	var word := "five"
	said.append(1 if (some if living else null) else 2)
	said.append(1 if (null if living else some) else 2)
	said.append(1 if not (some if not living else null) else 2)
	said.append(1 if living and (word if some > 4 or hp == 0 else null) else 2)
	if tags if not living else null:
		some += 1
	elif (tags.pop_back() if living else null):
		some += 10
	while some - 12 if living else null:
		some -= 1
	said.append(some)
	said.append(tags.size())


# ...and so it is further down, in a guard, in a lambda and in a `while`. What a function gives is worked out in its turn
func deeper() -> void:
	var some := 5
	var word := "five"
	for many in [1, 3]:
		for k in 2:
			hp = k
			said.append(1 if ((some if living else null) if many > 2 else many) else 0)
			said.append(1 if (many if many > 2 else (some if living else null)) else 0)
			said.append(1 if not ((word if living else null) if many > 2 else (null if living else word)) else 0)
	tags = [0, 1, 2, 3]
	said.append(tags.filter(func(i: int): return i if living else null).size())
	said.append(1 if tags.any(func(i: int): return word if i > 2 else null) else 0)
	said.append(1 if tags.all(func(i: int): return null if i > 2 else word) else 0)
	while (some > 3 if living else null):
		some -= 1
	match some:
		var n when n - 3:
			said.append(500)
		3 when (word if living else null):
			said.append(501)
	for k in 2:
		hp = k
		said.append(told(1) * 10 + (grown([told(2)]) if living else told(9)))
		said.append(told(3) - int(grown([1]) > 1 and living) - told(4))
	hp = 3
	said.append(hp * 2 + grown([healed()]))
	said.append(hp + grown([1, healed()]) * hp)


func told(n: int) -> int:
	said.append(n)
	return n


func healed() -> int:
	hp += 1
	return hp
