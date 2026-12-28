class_name Bench
extends SimulatedIdentity
# Functions kept in locals, each answer added to `said`. kept.answers has them, and is held to both sides as data.gd's are

class Tool:
	var uses := 3
	var weight := 2.5


	func worn(limit: int) -> bool:
		var under := func(n: int) -> bool: return n < limit
		return under.call(uses)


var said: Array[int] = []
var count := 0
var tools: Array[Tool] = []
var tags: Array[int] = [4, 9, 1, 7, 2]


func twice(n: int) -> int:
	return n * 2


static func half(n: float) -> float:
	var part := func(by: float) -> float: return n / by
	return part.call(2.0)


#@simulate
func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	# On its line, and on lines of its own
	var add := func(a: int, b: int) -> int: return a + b
	said.append(add.call(2, 3))
	var grade := func(points: int) -> int:
		if points > 10:
			return 2
		elif points > 5:
			return 1
		return 0
	said.append(grade.call(12) * 100 + grade.call(7) * 10 + grade.call(1))
	# What it reads of the function around it is as it was
	var by := 3
	var scaled := func(n: int) -> int: return n * by
	by = 100
	said.append(scaled.call(5) + by)
	# ...and an array is the one it is
	var seen: Array[int] = [1]
	var note := func(n: int) -> void:
		seen.append(n)
		count += n
	note.call(5)
	seen.append(7)
	note.call(6)
	said.append(seen.size() * 1000 + seen[1] * 100 + seen[3] * 10 + count)
	# What it sets of its own copy is gone when it ends
	var left := 5
	var spend := func(n: int) -> int:
		left -= n
		return left
	said.append(spend.call(2) * 100 + spend.call(1) * 10 + left)
	# One that calls another
	var both := func(n: int) -> int: return scaled.call(n) + add.call(n, 1)
	said.append(both.call(4))
	# Given to an array's methods
	var big := func(n: int) -> bool: return n > by - 97
	var kept := tags.filter(big)
	said.append(kept.size() * 100 + kept[0] * 10 + kept[1])
	said.append(1 if tags.any(big) else 0)
	var falling := func(a: int, b: int) -> bool: return a > b
	var sorted := tags.duplicate()
	sorted.sort_custom(falling)
	said.append(sorted[0] * 100 + sorted[1] * 10 + sorted[4])
	said.append(tags.map(scaled)[1])
	said.append(tags.reduce(add, 0))
	# A function of the script by its name
	var step := twice
	said.append(step.call(21) + int(half(9.0) * 10.0))
	said.append(tags.map(step)[0])
	# In a loop, each time round its own
	var total := 0
	for i in 3:
		var shift := func(n: int) -> int: return n * 10 + i
		total += shift.call(i)
	said.append(total)
	# With a value it can be called without, and types worked out
	var far := Vector2(3, 4)
	var length := func(more := 1.5): return far.length() + more
	said.append(int(length.call() * 10.0) + int(length.call(0.5) * 10.0))
	var hi := "hey"
	var letters := func(times: int): return hi.length() * times
	said.append(letters.call(4))
	# A data class's object is the one it is
	tools.append(Tool.new())
	tools.append(Tool.new())
	var use := func(tool: Tool) -> int:
		tool.uses -= 1
		return tool.uses
	said.append(use.call(tools[1]) * 100 + use.call(tools[1]) * 10 + tools[1].uses + tools[0].uses)
	said.append((1 if tools[1].worn(2) else 0) * 10 + (1 if tools[0].worn(2) else 0))
	# Names that are Purr's own words, and one that is no more than a view's
	var entity := 4
	var event := func(system: int) -> int:
		var component := entity + system
		return component
	said.append(event.call(3))
	var nothing := func() -> void: pass
	nothing.call()
	said.append(count)
