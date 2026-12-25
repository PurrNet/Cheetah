class_name CrateSystems
extends SimulatedSystem


static func _ready() -> void:
	Simulated.on(Simulated.tick, first_step).before(Stages.TICK)
	Simulated.on(Simulated.tick, second_step).after(first_step)
	Simulated.on(Simulated.tick, push_step).after(second_step)
	Simulated.on(Simulated.tick, bounce).before(Stages.PHYSICS)
	Simulated.on(Simulated.tick, post_step).after(Stages.PHYSICS)
	Simulated.on(Simulated.tick, tally).after(Stages.TICK)   # before the step: after every tick but post_step
	Simulated.on(Simulated.tick, clamp_score).after(Stages.TICK)
	Simulated.on(func(c: Crate): return c.body_entered, _hit)
	Simulated.on(Simulated.player_joined, joined)
	Simulated.on(Simulated.player_joined, returned)
	Simulated.changed("hp", changed)


static func first_step(c: Crate, h: Health) -> void:
	if c.score_sum >= 0:
		h.hp -= 1


static func second_step(c: Crate) -> void:
	c.score_sum += 1


static func push_step(c: Crate, delta: float) -> void:
	c.apply_central_impulse(Vector3(0, 10.0 * delta, 0))


static func bounce(h: Health, rb: SimulatedRigidBody3D) -> void:
	rb.apply_central_impulse(Vector3(0, 10.0, 0))
	h.hp += 10


static func post_step(c: Crate) -> void:
	c.tag_len += 1


static func tally(c: Crate) -> void:
	c.tag_len += 2
	c.apply_central_impulse(Vector3.DOWN)


static func clamp_score(c: Crate) -> void:
	c.score_sum += 2


static func _hit(_other: Node3D, h: Health, rb: SimulatedRigidBody3D) -> void:
	h.hp -= 5
	rb.apply_central_impulse(Vector3.UP)
	Simulated.view(func(): print(h.hp, rb.linear_velocity))


static func joined(_player: int, e: Health, rb: SimulatedRigidBody3D) -> void:
	if e.hp > 0:
		rb.apply_central_impulse(Vector3.UP)


static func returned(_player: int, rejoined: bool, e: Health) -> void:
	if rejoined:
		e.hp += 1


static func unused_helper(x: int) -> int:
	return x + 1


static func changed(before: int, after: int, h: Health, rb: SimulatedRigidBody3D) -> void:
	if after < before and h.hp < 50:
		rb.apply_central_impulse(Vector3.UP)
