class_name TestMovesCharacter
extends SimulatedCharacterBody3D

# A character's moves tried before they're made: a step up over what stops it, by test_move from over where it is, and
# move_and_collide's test_only. Run by compiler/tests/e2e/godot_test_moves.purr

var climbed := false
var met := 0.0
var free := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	var way := Vector3.RIGHT * 2.0
	climbed = test_move(global_transform, way) and not test_move(global_transform.translated(Vector3.UP), way)
	var hit := move_and_collide(way, true)
	if hit:
		met = hit.get_travel().x
	free = not test_move(global_transform, Vector3.LEFT)
