class_name NoScene
extends SimulatedIdentity

# null is no scene, -1: 0 is the first one

@export var big: PackedScene
var held: PackedScene = null
var on := false
var seen := 0


#@simulate
func _step(_delta: float) -> void:
	var one: PackedScene = big if on else null
	var two: PackedScene
	if held == null and one == null and two == null:
		held = picked()
	elif held and not one:
		held = null
	if held == (big if not on else null):
		seen += 1
	if big if on else null:
		seen += 1
	keep(null if on else held)
	keep(null)


func picked() -> PackedScene:
	return big if on else null


func keep(scene: PackedScene) -> void:
	if scene:
		seen += 1
