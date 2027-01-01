class_name RigMaker
extends SimulatedIdentity

# Test-only: has a hero made in each scene, and goes on to the second

@export var hero: PackedScene
var ticks := 0
var alone := false


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		var made := hero.instantiate() as RigHero
		get_parent().add_child(made)
	alone = get_node_or_null("../Lever") == null
	if ticks == 90 and not alone:
		get_tree().change_scene_to_file("res://tests/paths/two.tscn")
