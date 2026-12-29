class_name SpawnTooEarly
extends SimulatedIdentity

# What can't be asked of a node made here: anything the match has to have it for, before a line that may never add it

var hp := 3
var target: SpawnTooEarly


#@simulate
func _never_added(_delta: float) -> void:
	var made := preload("res://spawn_too_early.tscn").instantiate() as SpawnTooEarly
	target = made
	if hp > 3:
		return
	add_child(made)


#@simulate
func _waits_first(_delta: float) -> void:
	var made := preload("res://spawn_too_early.tscn").instantiate() as SpawnTooEarly
	made.healed(3)
	await get_tree().physics_frame
	add_child(made)


func healed(by: int) -> void:
	hp += by
