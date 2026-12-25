class_name BadSystem
extends SimulatedSystem

var bad_field := 0


static func _ready() -> void:
	Simulated.on(Simulated.tick, step).before(no_such_system).after(step)
	Simulated.on(Simulated.tick, bad_view)
	Simulated.on(Simulated.tick, duplicates)
	Simulated.local(Simulated.player_joined, missing_player)
	Simulated.on(Simulated.player_left, no_args)
	Simulated.on(Target.spawned, no_args)
	Simulated.local(func(t): return t.spawned, no_args)
	Simulated.verified(func(t: Target): return t.hp, no_args)
	Simulated.on(func(t: Target): return t.spawned.emit(), no_args)
	Simulated.on(func(t: Target): return other.spawned, no_args)
	Simulated.local(func(t: Target): return t.body_entered, no_args)
	Simulated.on(func(): return Target.spawned, no_args)


static func _order() -> Array:
	return []


static func _on_body_entered(_other: Node3D) -> void:
	pass


static func step(t: Target, bad: int) -> void:
	t.hp += 1


func non_static(t: Target) -> void:
	t.hp += 1


@rpc("any_peer", "call_local")
static func bad_rpc(t: Target) -> void:
	t.hp += 1


static func bad_view(t: Target) -> void:
	Simulated.view(func(): t.hp += 1)


static func duplicates(a: SimulatedRigidBody3D, b: SimulatedRigidBody3D) -> void:
	pass


static func _process(t: Target) -> void:
	t.hp = 0


static func missing_player(t: Target) -> void:
	pass


static func no_args() -> void:
	pass
