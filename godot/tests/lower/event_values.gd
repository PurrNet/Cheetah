class_name Shaken
extends SimulatedIdentity
# A handler that changes what its signal brought: a number is its own, an array is the one that was emitted

signal shaken(nums: Array[int], by: Dictionary[int, int], power: int)
signal looked(nums: Array[int], power: int)

var kept: Array[int] = [1]
var by_id: Dictionary[int, int] = {}


#@on(spawned)
func _placed() -> void:
	shaken.emit(kept, by_id, 4)
	looked.emit(kept, 2)


#@on(shaken)
func _shake(nums: Array[int], by: Dictionary[int, int], power: int) -> void:
	nums.append(power)
	by[power] = nums.size()
	power -= 1
	if power > 0:
		add_to(nums, power)


#@on(looked)
func _look(nums: Array[int], power: int) -> void:
	add_to(nums, power)


func add_to(to: Array[int], power: int) -> void:
	to.append(power)
