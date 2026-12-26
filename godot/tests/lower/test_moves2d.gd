class_name TestMoves2D
extends SimulatedRigidBody2D

# What a RigidBody2D would meet if it moved, as test_moves3d.gd's. Run by compiler/tests/e2e/godot_test_moves2d.purr

var grounded := false
var along := false
var ahead := 0.0
var wall := Vector2.ZERO
var none := false
var lifted := false
var elsewhere := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	grounded = test_move(global_transform, Vector2.DOWN * 10.0)
	along = test_move(global_transform, Vector2.RIGHT * 100.0)
	lifted = test_move(global_transform.translated(Vector2.UP * 100.0), Vector2.DOWN * 50.0)
	elsewhere = test_move(Transform2D(0.0, Vector2(0.0, -200.0)), Vector2(1000.0, 0.0))
	var hit := move_and_collide(Vector2.RIGHT * 1000.0, true)
	if hit:
		ahead = hit.get_travel().x
		wall = hit.get_normal()
	none = move_and_collide(Vector2.LEFT * 1000.0, true) == null
