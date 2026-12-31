class_name RigMaker
extends SimulatedIdentity

# Test-only: makes crates and asks of each, in the tick that makes it, what a body can be asked (rig.tscn). play_made.gd knows
# each by its `kind`

const POST := preload("res://tests/made/post.tscn")

@export var crate: PackedScene
@export var hero: PackedScene
@export var wide: RigGauge
var ticks := 0
var kept: RigCrate
var many: Array[RigCrate]
var before := Vector3.ZERO
var after := Vector3.ZERO
var pushed := Vector3.ZERO
var stood := Vector3.ZERO
var walked := Vector3.ZERO
var launched := Vector3.ZERO
var layer := 0
var gauged := 0
var spread := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		make()
		make_more()
	if ticks == 20:
		kept.linear_velocity = Vector3(-2, 0, 0)
		for each in many:
			each.linear_velocity = Vector3(2, 0, 0)


func make() -> void:
	# Its velocity before it's added, and read back
	var a := crate.instantiate() as RigCrate
	a.kind = 1
	a.position = Vector3(0, 3, 0)
	a.linear_velocity = Vector3(1, 0, 0)
	before = a.linear_velocity
	get_parent().add_child(a)
	# Once it's added, on what its scene gave it
	var b := crate.instantiate() as RigCrate
	b.position = Vector3(0, 6, 0)
	add_sibling(b)
	b.kind = 2
	b.linear_velocity += Vector3(2, 0, 0)
	after = b.linear_velocity
	# Pushed, by a function it's handed to
	var c := crate.instantiate() as RigCrate
	c.position = Vector3(0, 9, 0)
	add_sibling(c)
	c.kind = 3
	push(c)
	c.apply_central_impulse(Vector3(3, 0, 0))
	pushed = c.linear_velocity
	# Told to stand still
	var d := crate.instantiate() as RigCrate
	d.kind = 4
	d.position = Vector3(0, 12, 0)
	add_sibling(d)
	d.linear_velocity = Vector3.ZERO
	# Kept in a field, and asked by that name
	var e := crate.instantiate() as RigCrate
	e.position = Vector3(0, 15, 0)
	kept = e
	add_sibling(e)
	kept.kind = 5
	kept.linear_velocity = Vector3.ZERO


func make_more() -> void:
	# Off the wall's layers, and on them as its scene has it
	var f := crate.instantiate() as RigCrate
	f.position = Vector3(0, 18, 0)
	get_tree().root.add_child(f)
	f.kind = 6
	f.collision_layer = 8
	f.set_collision_mask_value(2, false)
	f.set_collision_mask_value(4, true)
	layer = f.collision_layer
	f.linear_velocity = Vector3(4, 0, 0)
	var g := crate.instantiate() as RigCrate
	g.position = Vector3(0, 21, 0)
	owner.add_child(g)
	g.kind = 7
	g.linear_velocity = Vector3(4, 0, 0)
	# A character, going on from there
	var h := hero.instantiate() as RigHero
	h.position = Vector3(0, 42, 0)
	get_tree().current_scene.add_child(h)
	h.kind = 10
	h.velocity = Vector3(1, 0, 0)
	h.velocity += Vector3(1, 0, 0)
	walked = h.velocity
	# By its own script's function, before it's added and after
	var k := crate.instantiate() as RigCrate
	k.position = Vector3(0, 45, 0)
	k.kind = layer + 3
	layer += 1
	k.launch(Vector3(1, 0, 0))
	add_sibling.call_deferred(k)
	launched = k.launch(Vector3(1, 0, 0))
	# Beside the scene's root, and under this one's parent by a Callable
	var q := crate.instantiate() as RigCrate
	q.position = Vector3(0, 57, 0)
	owner.add_sibling(q)
	q.kind = 12
	q.linear_velocity = Vector3(1, 0, 0)
	var r := crate.instantiate() as RigCrate
	r.position = Vector3(0, 60, 0)
	r.linear_velocity = Vector3(1, 0, 0)
	Callable(self, "add_sibling").call_deferred(r)
	r.kind = 13
	# By a node under it, in a field its scene sets
	var p := POST.instantiate() as RigPost
	add_sibling(p)
	p.gauge.count = 3
	p.gauge.marks.append(p.gauge.count)
	gauged = p.gauge.raise(2) * 10 + p.gauge.count + p.gauge.marks.size() * 100
	# Beside the root of the scene that node was made with
	var s := crate.instantiate() as RigCrate
	s.position = Vector3(0, 54, 0)
	p.gauge.owner.add_sibling(s)
	s.kind = 14
	s.linear_velocity = Vector3(1, 0, 0)
	# Under one twice as large, and moved on once a line has looked at what's under it
	var t := POST.instantiate() as RigPost
	wide.add_child(t)
	spread = t.gauge.global_position
	t.position = Vector3(10, 0, 0)
	# A few, put once they're added
	for i in 3:
		var each := crate.instantiate() as RigCrate
		add_sibling(each)
		each.kind = 8
		each.linear_velocity = Vector3.ZERO
		each.position = Vector3(0, 27, 0)
		each.position.y += 3 * i
		stood = each.position
		many.append(each)


# From a task, before it waits and after
#@on(spawned)
func _later() -> void:
	var w := crate.instantiate() as RigCrate
	w.position = Vector3(0, 36, 0)
	add_sibling(w)
	w.kind = 9
	w.linear_velocity = Vector3(1, 0, 0)
	await get_tree().physics_frame
	w.linear_velocity += Vector3(1, 0, 0)


func push(other: RigCrate) -> void:
	other.apply_central_impulse(Vector3(3, 0, 0))
