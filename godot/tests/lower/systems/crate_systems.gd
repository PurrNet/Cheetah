class_name CrateSystems
extends SimulatedSystem


#@simulate @before(Stages.TICK)
static func first_step(c: Crate, h: Health) -> void:
	if c.score_sum >= 0:
		h.hp -= 1


#@simulate @after(first_step)
static func second_step(c: Crate) -> void:
	c.score_sum += 1


#@simulate @after(second_step)
static func push_step(c: Crate, delta: float) -> void:
	c.apply_central_impulse(Vector3(0, 10.0 * delta, 0))


#@simulate @before(Stages.PHYSICS)
static func bounce(h: Health, rb: SimulatedRigidBody3D) -> void:
	rb.apply_central_impulse(Vector3(0, 10.0, 0))
	h.hp += 10


#@simulate @after(Stages.PHYSICS)
static func post_step(c: Crate) -> void:
	c.tag_len += 1


#@simulate @after(Stages.TICK)   # before the step: after every tick but post_step
static func tally(c: Crate) -> void:
	c.tag_len += 2
	c.apply_central_impulse(Vector3.DOWN)


#@simulate @after(Stages.TICK)
static func clamp_score(c: Crate) -> void:
	c.score_sum += 2


#@on(Crate.body_entered)
static func _hit(_other: Node3D, h: Health, rb: SimulatedRigidBody3D) -> void:
	h.hp -= 5
	rb.apply_central_impulse(Vector3.UP)
	Simulated.view(func(): print(h.hp, rb.linear_velocity))


#@on(Simulated.player_joined)
static func joined(_player: int, e: Health, rb: SimulatedRigidBody3D) -> void:
	if e.hp > 0:
		rb.apply_central_impulse(Vector3.UP)


#@on(Simulated.player_joined)
static func returned(_player: int, rejoined: bool, e: Health) -> void:
	if rejoined:
		e.hp += 1


static func unused_helper(x: int) -> int:
	return x + 1


#@on_changed(hp)
static func changed(before: int, after: int, h: Health, rb: SimulatedRigidBody3D) -> void:
	if after < before and h.hp < 50:
		rb.apply_central_impulse(Vector3.UP)
