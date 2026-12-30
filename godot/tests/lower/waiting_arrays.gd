class_name WaitingArrays
extends SimulatedIdentity
# An array handed to a function that waits is the same array there too, with what is changed in it while the function waits
# (each was refused while the match kept lists as values)

var targets: Array[int] = []
var road: Array[int] = []
var marks: Dictionary[int, int] = {}
var fired := 0


#@simulate
func _tick(_delta: float) -> void:
	volley(targets)   # read after a wait, and changed below
	marked(marks)
	named(targets)
	fire(targets)
	emptied(targets)   # changes it
	var mine: Array[int] = [1, 2]
	emptied(mine)
	fired += mine.size()
	var other: Array[int] = [1, 2]
	volley(other)
	other.append(3)
	targets.erase(3)
	marks[1] = 2


# A copy by its own words, one read before the first wait, and one not used after
#@simulate
func _after(_delta: float) -> void:
	volley(road)
	volley(targets.duplicate())
	counted(targets)
	var gone: Array[int] = [1, 2]
	emptied(gone)
	var picked: Array[int] = []
	picked.append(4)
	volley(picked)
	road = []


func volley(at: Array[int]) -> void:
	for i in 5:
		if i < at.size():
			fired += at[i]
		await get_tree().create_timer(0.2).timeout


func marked(by: Dictionary[int, int]) -> void:
	await get_tree().physics_frame
	fired += by.size()


func named(at: Array[int]) -> void:
	var all := at
	await get_tree().physics_frame
	fired += all.size()


func fire(at: Array[int]) -> void:
	volley(at)


func emptied(at: Array[int]) -> void:
	at.append(1)
	await get_tree().physics_frame
	fired += 1


func counted(at: Array[int]) -> void:
	var count := at.size()
	await get_tree().physics_frame
	fired += count


# Waited for: a local is read again only once it is over
func both() -> void:
	var some: Array[int] = [1]
	await volley(some)
	some.append(2)
	await volley(some)
