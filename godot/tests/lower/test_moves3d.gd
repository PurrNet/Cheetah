class_name TestMoves3D
extends SimulatedRigidBody3D

# What a RigidBody3D would meet if it moved: test_move, and move_and_collide as a test, which move nothing. Run by
# compiler/tests/e2e/godot_test_moves.purr

var grounded := false
var along := false
var ahead := 0.0
var wall := Vector3.ZERO
var none := false
var lifted := false
var elsewhere := false
var kept := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	grounded = test_move(global_transform, Vector3.DOWN * 0.1)
	along = test_move(global_transform, Vector3.RIGHT)
	lifted = test_move(global_transform.translated(Vector3.UP), Vector3.DOWN * 0.5)
	elsewhere = test_move(Transform3D(Basis(), Vector3(0.0, 2.0, 0.0)), Vector3(10.0, 0.0, 0.0))
	var hit := move_and_collide(Vector3.RIGHT * 10.0, true)
	if hit:
		ahead = hit.get_travel().x
		wall = hit.get_normal()
	var most := move_and_collide(Vector3.RIGHT * 10.0, true, 0.001, false, 4)
	if most:
		kept = most.get_collision_count()
	none = move_and_collide(Vector3.LEFT * 10.0, true) == null
