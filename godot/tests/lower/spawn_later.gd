class_name SpawnLater
extends SimulatedIdentity

# What a tick made is a node as any other from the line that adds it, and before it where a line already needs one

@export var hp := 3
var target: SpawnLater
var others: Array[SpawnLater] = []
var seen := 0


#@simulate
func _after(_delta: float) -> void:
	var made := preload("res://spawn_later.tscn").instantiate() as SpawnLater
	made.hp = 4
	add_child(made)
	made.position = Vector3.UP
	made.global_position = position
	made.hp = 5
	seen = made.hp
	target = made
	target.hp += 1
	made.position += Vector3.RIGHT
	others.append(made)
	heal_one(made)
	if made.position.x > 0.5:
		made.queue_free()


#@simulate
func _before(_delta: float) -> void:
	var made := preload("res://spawn_later.tscn").instantiate() as SpawnLater
	made.position = Vector3.UP
	target = made
	made.hp = target.hp + 1
	made.global_position = Vector3.DOWN
	get_parent().add_child(made)
	made.global_position = Vector3.UP
	seen = made.hp


#@simulate
func _in_blocks(_delta: float) -> void:
	var made := preload("res://spawn_later.tscn").instantiate() as SpawnLater
	if hp > 3:
		made.hp = 9
		add_child(made)
	else:
		made.hp = 1
		target = made
		add_sibling(made)
	seen = made.hp
	for i in 3:
		var each := preload("res://spawn_later.tscn").instantiate() as SpawnLater
		each.position.x = i
		add_child(each)
	for each in Simulated.find_all(SpawnLater):
		each.healed(1)
		each.queue_free()
	if hp > 5:
		var each := target
		each.healed(2)
		each.position.y = 4.0


#@on(spawned)
func _waits() -> void:
	var made := preload("res://spawn_later.tscn").instantiate() as SpawnLater
	add_child(made)
	await get_tree().physics_frame
	made.healed(3)


# Its script's functions, by any name it has, before it's added and after
#@simulate
func _called(_delta: float) -> void:
	var made := preload("res://spawn_later.tscn").instantiate() as SpawnLater
	made.healed(1)
	add_child(made)
	made.healed(3)
	target = made
	target.healed(3)
	var kept := made
	kept.healed(3)
	seen = made.grown(2) + kept.hp


# What it's added under, worked out once the match has it
#@simulate
func _found_after(_delta: float) -> void:
	var made := preload("res://spawn_later.tscn").instantiate() as SpawnLater
	made.position.y = 3.0
	made.rotation.y = 0.5
	var under := target
	under.add_child(made)


func healed(by: int) -> void:
	hp += by


func grown(by: int) -> int:
	hp += by
	return hp


func heal_one(other: SpawnLater) -> void:
	other.hp += 1
