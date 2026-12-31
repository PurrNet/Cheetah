class_name Turret
extends SimulatedIdentity

# Adds nodes to the tree's own: the root, which keeps them when the scene changes, the scene the match has, and the `owner`,
# the root of the scene a node was placed in

const FLARE := preload("res://turret.tscn")
const SHELL := preload("res://shell.tscn")

@export var other: Turret
var heat := 0.0
var last: Turret


#@simulate
func _root(_delta: float) -> void:
	var kept := FLARE.instantiate() as Turret
	kept.heat = 2.0
	get_tree().root.add_child(kept)
	last = kept
	get_tree().get_root().add_child(SHELL.instantiate() as Shell)
	if heat > 3.0:
		get_tree().change_scene_to_file("res://arena.tscn")


#@simulate
func _scene(_delta: float) -> void:
	var one := FLARE.instantiate() as Turret
	get_tree().current_scene.add_child(one)
	one.global_position = Vector3(1, 0, 0)
	var shell := SHELL.instantiate() as Shell
	shell.speed = 4.0
	get_tree().current_scene.add_child(shell)
	var beside := FLARE.instantiate() as Turret
	get_tree().current_scene.add_sibling(beside)


#@simulate
func _owned(_delta: float) -> void:
	var one := FLARE.instantiate() as Turret
	one.position = Vector3(0, 1, 0)
	owner.add_child(one)
	one.global_position = Vector3(0, 2, 0)
	var two := FLARE.instantiate() as Turret
	(other.owner as Turret).add_child(two)
	var shell := SHELL.instantiate() as Shell
	owner.add_child(shell)
	shell.global_position = position


# Beside an owner is under what that is under, or under the root where it's the scene's own: what is there stays
#@simulate
func _beside(_delta: float) -> void:
	var one := FLARE.instantiate() as Turret
	owner.add_sibling(one)
	one.global_position = Vector3(0, 3, 0)
	var two := FLARE.instantiate() as Turret
	(other.owner as Turret).add_sibling(two)
	var shell := SHELL.instantiate() as Shell
	owner.add_sibling(shell)
	shell.speed = 5.0
	var three := FLARE.instantiate() as Turret
	near().owner.add_sibling(three)
	var four := SHELL.instantiate() as Shell
	near().owner.add_sibling(four)
	var five := FLARE.instantiate() as Turret
	Callable(self, "add_child").call_deferred(five)
	Callable(owner, &"add_sibling").call_deferred(FLARE.instantiate() as Turret)


func near() -> Turret:
	heat += 1.0
	return other


# A local that names one of them is that
#@simulate
func _named(_delta: float) -> void:
	var tree := get_tree()
	var world := tree.current_scene
	var one := FLARE.instantiate() as Turret
	if heat > 1.0:
		world.add_child(one)
	else:
		tree.root.add_child(one)
	var level := world.name
	if level == "Arena":
		heat = 0.0


# ...and what says whose it is, is worked out where the local is, and once
#@simulate
func _found(_delta: float) -> void:
	var level: Node = near().owner
	heat += 2.0
	level.add_child(FLARE.instantiate() as Turret)
	level.add_child(FLARE.instantiate() as Turret)


# The scene's own node goes on when the scene does
#@on(early_spawned)
func _stay() -> void:
	reparent(get_tree().root)
