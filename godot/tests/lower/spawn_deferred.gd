class_name SpawnDeferred
extends SimulatedIdentity

# A node that waits for the frame to be added is added by the line: the match does so as the tick ends. With no scene
# change in the game, the tree's root is the top of the scene as any other

const SCENE := preload("res://spawn_deferred.tscn")

@export var target: SpawnDeferred
var hp := 3


#@simulate
func _later(_delta: float) -> void:
	var one := SCENE.instantiate() as SpawnDeferred
	one.hp = 4
	add_child.call_deferred(one)
	one.position = Vector3(1, 0, 0)
	var two := SCENE.instantiate() as SpawnDeferred
	target.call_deferred("add_child", two)
	target = two
	var three := SCENE.instantiate() as SpawnDeferred
	target.add_sibling.call_deferred(three)
	call_deferred(&"add_child", SCENE.instantiate() as SpawnDeferred)
	add_sibling.bind(SCENE.instantiate() as SpawnDeferred).call_deferred()


#@simulate
func _tree(_delta: float) -> void:
	var one := SCENE.instantiate() as SpawnDeferred
	if hp > 3:
		get_tree().root.add_child.call_deferred(one)
	else:
		get_tree().current_scene.call_deferred("add_child", one)
	one.hp = 5
	get_tree().root.add_child(SCENE.instantiate() as SpawnDeferred)


#@simulate
func _by_lambda(_delta: float) -> void:
	var one := SCENE.instantiate() as SpawnDeferred
	(func() -> void: add_child(one)).call_deferred()
	var two := SCENE.instantiate() as SpawnDeferred
	(func(): target.add_sibling(two)).call_deferred()
	var three := SCENE.instantiate() as SpawnDeferred
	(func() -> void:
		target.add_child(three)
	).call_deferred()
	three.hp = 9
