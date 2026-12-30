class_name RigShelf
extends SimulatedIdentity

# Test-only: makes things of the scenes it has and goes on to a level, for play_numbers.gd to save the match on the way. `first`
# and `attic` are set in a later build alone, where the numbers of the scenes and the levels after them are others

@export var first: PackedScene
@export var crate: PackedScene
@export var gem: PackedScene
@export var attic: PackedScene
@export var cave: PackedScene
var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		var a := crate.instantiate() as RigThing
		a.position = Vector3(1, 0, 0)
		add_sibling(a)
		var b := gem.instantiate() as RigThing
		b.position = Vector3(2, 0, 0)
		add_sibling(b)
	if ticks == 40:   # by the field, which a saved match has the number in
		var c := crate.instantiate() as RigThing
		c.position = Vector3(3, 0, 0)
		add_sibling(c)
	if ticks == 100:
		get_tree().change_scene_to_packed(cave)
	if ticks == 100000 and first != null:
		var d := first.instantiate() as RigThing
		add_sibling(d)
	if ticks == 100001 and attic != null:
		get_tree().change_scene_to_packed(attic)
