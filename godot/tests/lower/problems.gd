class_name Problems
extends SimulatedIdentity

var untyped = 3
var raw_arr: Array
var node_ref: Dictionary
var ok := 1.0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(healed, _on_healed)
	Simulated.on(body_entered, _on_body_entered)
	Simulated.on(early_spawned, _spawned)
	Simulated.command(restart).with_sender()


func _step(delta: float) -> void:
	randomize()
	ok += missing
	for n in ok:
		pass
	if Input.is_action_pressed("no_such_action"):
		pass
	basis = ok
	ok = NAN
	helper(1.0)

func helper(x) -> void:
	ok += x

signal hit(amount)
signal healed(amount: int)

func _on_healed(amount: int, extra: int) -> void:
	ok += amount + extra

func _on_body_entered(body: Node3D) -> void:
	pass

func restart(_sender: int, hard) -> void:
	pass

var _shade := 1.0

func _spawned() -> void:
	ok += _shade

func poke(n: Node3D) -> void:
	ok += n.hp

const BAD: Array = []

func look() -> void:
	var hit := get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(Vector3.ZERO, Vector3.UP, ok))

func shove(p: Problems) -> void:
	p.global_position = Vector3.ONE

func steer() -> void:
	ok += Input.get_vector("move_left", "move_right", "move_forward", "move_back", ok).x

func sweep() -> void:
	var q := PhysicsShapeQueryParameters3D.new()
	var hits := get_world_3d().direct_space_state.intersect_shape(q)

func bad_random() -> void:
	seed(42)
	ok += randfn(0.0, 1.0)
	RandomNumberGenerator.new()
	look()
	sweep()
