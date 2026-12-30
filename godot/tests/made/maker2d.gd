class_name RigMaker2D
extends SimulatedIdentity2D

# Test-only: makes crates and asks of each, in the tick that makes it, what a body can be asked (rig2d.tscn). play_made.gd knows
# each by its `kind`

@export var crate: PackedScene
@export var hero: PackedScene
var ticks := 0
var kept: RigCrate2D
var many: Array[RigCrate2D]
var before := Vector2.ZERO
var after := Vector2.ZERO
var pushed := Vector2.ZERO
var stood := Vector2.ZERO
var walked := Vector2.ZERO
var launched := Vector2.ZERO
var layer := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		make()
		make_more()
	if ticks == 20:
		kept.linear_velocity = Vector2(-20, 0)
		for each in many:
			each.linear_velocity = Vector2(20, 0)


func make() -> void:
	# Its velocity before it's added, and read back
	var a := crate.instantiate() as RigCrate2D
	a.kind = 1
	a.position = Vector2(0, 30)
	a.linear_velocity = Vector2(10, 0)
	before = a.linear_velocity
	get_parent().add_child(a)
	# Once it's added, on what its scene gave it
	var b := crate.instantiate() as RigCrate2D
	b.position = Vector2(0, 60)
	add_sibling(b)
	b.kind = 2
	b.linear_velocity += Vector2(20, 0)
	after = b.linear_velocity
	# Pushed, by a function it's handed to
	var c := crate.instantiate() as RigCrate2D
	c.position = Vector2(0, 90)
	add_sibling(c)
	c.kind = 3
	push(c)
	c.apply_central_impulse(Vector2(30, 0))
	pushed = c.linear_velocity
	# Told to stand still
	var d := crate.instantiate() as RigCrate2D
	d.kind = 4
	d.position = Vector2(0, 120)
	add_sibling(d)
	d.linear_velocity = Vector2.ZERO
	# Kept in a field, and asked by that name
	var e := crate.instantiate() as RigCrate2D
	e.position = Vector2(0, 150)
	kept = e
	add_sibling(e)
	kept.kind = 5
	kept.linear_velocity = Vector2.ZERO


func make_more() -> void:
	# Off the wall's layers, and on them as its scene has it
	var f := crate.instantiate() as RigCrate2D
	f.position = Vector2(0, 180)
	get_tree().root.add_child(f)
	f.kind = 6
	f.collision_layer = 8
	f.set_collision_mask_value(2, false)
	f.set_collision_mask_value(4, true)
	layer = f.collision_layer
	f.linear_velocity = Vector2(40, 0)
	var g := crate.instantiate() as RigCrate2D
	g.position = Vector2(0, 210)
	owner.add_child(g)
	g.kind = 7
	g.linear_velocity = Vector2(40, 0)
	# A character, going on from there
	var h := hero.instantiate() as RigHero2D
	h.position = Vector2(0, 420)
	get_tree().current_scene.add_child(h)
	h.kind = 10
	h.velocity = Vector2(10, 0)
	h.velocity += Vector2(10, 0)
	walked = h.velocity
	# By its own script's function, before it's added and after
	var k := crate.instantiate() as RigCrate2D
	k.position = Vector2(0, 450)
	k.kind = layer + 3
	layer += 1
	k.launch(Vector2(10, 0))
	add_sibling.call_deferred(k)
	launched = k.launch(Vector2(10, 0))
	# Beside the scene's root, and under this one's parent by a Callable
	var q := crate.instantiate() as RigCrate2D
	q.position = Vector2(0, 570)
	owner.add_sibling(q)
	q.kind = 12
	q.linear_velocity = Vector2(10, 0)
	var r := crate.instantiate() as RigCrate2D
	r.position = Vector2(0, 600)
	r.linear_velocity = Vector2(10, 0)
	Callable(self, "add_sibling").call_deferred(r)
	r.kind = 13
	# A few, put once they're added
	for i in 3:
		var each := crate.instantiate() as RigCrate2D
		add_sibling(each)
		each.kind = 8
		each.linear_velocity = Vector2.ZERO
		each.position = Vector2(0, 270)
		each.position.y += 30 * i
		stood = each.position
		many.append(each)


# From a task, before it waits and after
#@on(spawned)
func _later() -> void:
	var w := crate.instantiate() as RigCrate2D
	w.position = Vector2(0, 360)
	add_sibling(w)
	w.kind = 9
	w.linear_velocity = Vector2(10, 0)
	await get_tree().physics_frame
	w.linear_velocity += Vector2(10, 0)


func push(other: RigCrate2D) -> void:
	other.apply_central_impulse(Vector2(30, 0))
