class_name SpawnTooEarly
extends SimulatedIdentity

# What can't be asked of a node made here: before a line that may never add it, and its script's functions before its own
# early_spawned has run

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
func _called(_delta: float) -> void:
	var made := preload("res://spawn_too_early.tscn").instantiate() as SpawnTooEarly
	add_child(made)
	made.healed(3)
	target = made
	target.healed(3)
	var kept := made
	kept.healed(3)


#@simulate
func _found_after(_delta: float) -> void:
	var made := preload("res://spawn_too_early.tscn").instantiate() as SpawnTooEarly
	made.position.y = 3.0
	made.rotation.y = 0.5
	var under := target
	under.add_child(made)


func healed(by: int) -> void:
	hp += by
