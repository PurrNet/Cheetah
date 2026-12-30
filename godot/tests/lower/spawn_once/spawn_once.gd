class_name SpawnOnce
extends SimulatedIdentity

# What a line that makes a node or adds it works out runs once, in Godot's order, and the node is under what adds it from that
# line on

@export var scenes: Array[PackedScene]
@export var aim: Node3D
@export var hp := 3
var kept: SpawnOnce
var next := 0
var seen := 0


#@simulate
func _picked(_delta: float) -> void:
	var made := scenes[pick()].instantiate() as SpawnOnce
	add_child(made)
	var other := scenes[next].instantiate() as SpawnOnce
	next = 0
	other.hp = 4
	add_child(other)


#@simulate
func _chosen(_delta: float) -> void:
	var made := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	choose().add_child(made)
	made.global_position = Vector3.UP
	var other := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	kept = other
	choose().add_child(other, flag())


#@simulate
func _beside(_delta: float) -> void:
	var made := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	kept.add_sibling(made)
	var other := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	choose().add_sibling(other, flag())
	var crate := preload("res://spawn_crate.tscn").instantiate() as SpawnCrate
	choose().add_child(crate)


#@simulate
func _under(_delta: float) -> void:
	var made := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	kept = made
	if made.get_parent() == self:
		seen += 1
	add_child(made)
	made.hp = get_child_count()


# A node of the scene's own in an exported field is there before the scene is added, and stays out once code clears it
#@simulate
func _aimed(_delta: float) -> void:
	var made := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	if made.aim != null:
		seen += 1
	add_child(made)
	var other := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	other.aim = null
	if other.aim == null:
		seen += 1
	add_child(other)
	var either := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	if hp > 3:
		either.aim = kept
	add_child(either)


# What one branch says of the node it added is of that branch's
#@simulate
func _told(_delta: float) -> void:
	var one := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	one.hp = seen
	if seen > 3:
		add_child(one)
		one.hp = pick()
	else:
		add_sibling(one)
	var two := preload("res://spawn_once.tscn").instantiate() as SpawnOnce
	two.hp = pick()
	if seen > 4:
		add_child(two)
		two.hp = 1
	elif seen > 2:
		two.hp = 2
		add_sibling(two)
	else:
		add_child(two)
		two.position = Vector3.RIGHT


func pick() -> int:
	next += 1
	return next


func choose() -> SpawnOnce:
	seen += 1
	return kept


func flag() -> bool:
	seen += 1
	return true
