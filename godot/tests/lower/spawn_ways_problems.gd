class_name SpawnWaysProblems
extends SimulatedIdentity

# One node is added once, by a line that says where in the match it goes

const SCENE := preload("res://spawn_ways_problems.tscn")

var hp := 3
var target: SpawnWaysProblems


#@simulate
func _loops(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWaysProblems
	for i in 3:
		add_child(made)


#@simulate
func _twice(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWaysProblems
	if hp > 3:
		add_child(made)
	else:
		return
	target.add_child(made)


#@simulate
func _another(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWaysProblems
	add_child(made)
	made = target
	add_child(made)


#@simulate
func _after_break(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWaysProblems
	for i in 3:
		if i == hp:
			add_child(made)
			break
	made.hp = 4
	add_child(made)


# A way that needs it and never adds it
#@simulate
func _left_out(_delta: float) -> void:
	var made := SCENE.instantiate() as SpawnWaysProblems
	target = made
	if hp > 3:
		add_child(made)


#@simulate
func _tree(_delta: float) -> void:
	var one := SCENE.instantiate() as SpawnWaysProblems
	get_tree().root.add_child(one)
	var two := SCENE.instantiate() as SpawnWaysProblems
	get_tree().current_scene.add_child(two)
	var three := SCENE.instantiate() as SpawnWaysProblems
	owner.add_child(three)


#@simulate
func _later(_delta: float) -> void:
	var one := SCENE.instantiate() as SpawnWaysProblems
	add_child.call_deferred(one)
	var two := SCENE.instantiate() as SpawnWaysProblems
	target.call_deferred("add_sibling", two)
	target = two


#@simulate
func _not_kept(_delta: float) -> void:
	target = SCENE.instantiate() as SpawnWaysProblems
	add_child(target)
	add_child(SCENE.instantiate())
	var made := SCENE.instantiate()
	add_child(made)
	target.add_child(target)
