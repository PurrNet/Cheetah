class_name SpawnWays
extends SimulatedIdentity

# A way that adds the node and leaves is past: the lines after are for one that isn't added

const SCENE := preload("res://spawn_ways.tscn")

var hp := 3
var target: SpawnWays


#@simulate
func _returns(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	if hp > 3:
		add_sibling(made)
		return
	made.hp = 2
	add_child(made)
	target = made


#@simulate
func _first_free(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	for other: SpawnWays in Simulated.find_all(SpawnWays):
		if other.hp == 0:
			other.add_child(made)
			return
	target = made
	add_child(made)


#@simulate
func _each_round(_delta: float) -> void:
	for i in 3:
		var made := SCENE.instantiate() as SpawnWays
		if i == hp:
			add_sibling(made)
			continue
		made.hp = i
		add_child(made)


#@simulate
func _breaks(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	for i in 3:
		if i == hp:
			add_child(made)
			break
	made.hp = 4


#@simulate
func _matches(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	match hp:
		1:
			add_sibling(made)
			return
		2:
			made.hp = 5
	add_child(made)


# Instantiated in the line that adds it
#@simulate
func _in_place(_delta: float) -> void:
	add_child(SCENE.instantiate() as SpawnWays)
	if hp > 3:
		target.add_sibling((SCENE.instantiate() as SpawnWays), true)


# Two ways that add it and one that leaves: what comes after has it
#@simulate
func _some(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	if hp == 1:
		if target != null:
			add_sibling(made)
		else:
			add_child(made)
		return
	elif hp == 2:
		add_child(made)
	else:
		return
	target = made


# Two lines that may add it: the second does where the first hasn't, and says so where it has, as Godot does
#@simulate
func _here_or_there(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	if hp == 1:
		target.add_child(made)
	if hp == 2:
		add_child(made)
		made.hp = 7
	made.hp = 6


#@simulate
func _in_one_round(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	for i in 3:
		if i == hp:
			target.add_child(made)


# Needed before the lines that add it, one on each way
#@simulate
func _needed(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	made.hp = 1
	target = made
	match hp:
		1:
			add_sibling(made)
		2:
			add_child(made)
			return
		_:
			target.add_child(made)
	made.hp = 2


#@simulate
func _needed_on_one(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWays
	made.hp = 1
	if hp > 3:
		target = made
	else:
		add_sibling(made)
		return
	add_child(made)
