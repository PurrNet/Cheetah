## Plays the physics rig (rig.tscn, the main scene of purr_godot_physics's copy of the demo) to tick 90 and checks what
## the match made of Godot's physics nodes: a crate scaled 2x rests on the floor as a 2 m box and keeps its scale on
## screen, a body of two spheres has both (a ray finds the second), a ray past the floor finds nothing, and a bob on a
## PinJoint3D and one on a HingeJoint3D swing on their joints, the hinge's about its z; a convex hull and a cylinder rest
## on the floor, and boxes on a concave pad, on a big one and on a height map, a CSG box, a GridMap and a CollisionPolygon3D; a pendulum scene code instantiates swings on its pins
## where the code put it, and the one it freed goes with what's under its root.
extends SceneTree

const PIN := Vector3(0.0, 5.0, -4.0)
const HINGE := Vector3(0.0, 5.0, 4.0)
var frames := 0
var drift := 0.0
var ramp_peak := 0.0
var lowest := {}
var off_plane := 0.0
const CONE := Vector3(-15.0, 6.0, -12.0)
const SIX := Vector3(-13.0, 6.0, 12.0)
var cone_drift := 0.0
var cone_low := 99.0
var six_drift := 0.0
var six_off := 0.0
var six_low := 99.0
const PENDULUM := Vector3(0.0, 8.0, -10.0)
var pendulum_drift := 0.0
var pendulum_off := 0.0
var pendulum_low := 99.0
# A floating character's place after each of its moves: Godot's own, and the match's (drifter.gd)
var floats: CharacterBody3D
var floats_at: Array[Vector3] = []
var drifts_at := {}
# The Doors that Godot moves
var doors: Node3D


func is_pendulum(n: Node) -> bool:
	return n.get_script() != null and (n.get_script() as Script).resource_path.ends_with("/pendulum.gd")


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# The Doors again, Godot's alone, 100 m over them: each joint's limits and motor, with its body as Node A, as Node B, and
# on a wall both ways
func _own_doors(scene: Node) -> void:
	doors = Node3D.new()
	doors.position = (scene.get_node("Doors") as Node3D).position + Vector3.UP * 100.0
	for n in scene.get_node("Doors").get_children():
		var own := n.duplicate()
		if own is RigidBody3D:
			own.freeze = false
		doors.add_child(own)
	root.add_child(doors)


# A room like the Drifter's that is Godot's alone, 100 m over it
func _float_room(scene: Node) -> void:
	var room := Node3D.new()
	root.add_child(room)
	room.position.y = 100.0
	for n in ["DriftSide", "DriftUnder", "Drifter"]:
		var from := scene.get_node(n) as Node3D
		var body: PhysicsBody3D = CharacterBody3D.new() if n == "Drifter" else StaticBody3D.new()
		var shape := CollisionShape3D.new()
		shape.shape = (from.get_node("Shape") as CollisionShape3D).shape
		body.add_child(shape)
		body.transform = from.transform
		room.add_child(body)
		if n == "Drifter":
			floats = body
			floats.motion_mode = CharacterBody3D.MOTION_MODE_FLOATING


func _physics_process(_delta: float) -> bool:
	if floats == null or floats_at.size() >= 90:
		return false
	# Its first frame is the room's, which the physics has from the next
	if not floats.has_meta(&"waited"):
		floats.set_meta(&"waited", true)
		return false
	var t := floats_at.size() + 1
	floats.velocity = Vector3(6, 3, 1) if t <= 40 else (Vector3(-2, -9, 2) if t <= 65 else Vector3(0.2, -6, 0))
	floats.move_and_slide()
	floats_at.append(floats.position)
	return false


func _process(_delta: float) -> bool:
	frames += 1
	var scene := current_scene
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	# The bobs every frame: as far from their joints as they began, as low as they got
	if scene != null and floats == null and tick == 0:
		_float_room(scene)
		_own_doors(scene)
	if scene != null and tick > 0:
		drifts_at[tick] = (scene.get_node("Drifter") as Node3D).global_position
	if scene != null and tick > 2:
		ramp_peak = maxf(ramp_peak, (scene.get_node("RampBall") as Node3D).global_position.y)
		# A ConeTwistJoint3D's bob, held in a 30 degree cone about the joint's x; a Generic6DOFJoint3D's, turning
		# about its x alone (in the plane x = -13)
		var coned := (scene.get_node("Coned") as Node3D).global_position
		cone_drift = maxf(cone_drift, absf(coned.distance_to(CONE) - 1.5))
		cone_low = minf(cone_low, coned.y)
		var sixed := (scene.get_node("Sixed") as Node3D).global_position
		six_drift = maxf(six_drift, absf(sixed.distance_to(SIX) - 1.5))
		six_off = maxf(six_off, absf(sixed.x - SIX.x))
		six_low = minf(six_low, sixed.y)
		for pair in [["Bob", PIN], ["Swing", HINGE]]:
			var at := (scene.get_node(pair[0]) as Node3D).global_position
			drift = maxf(drift, absf(at.distance_to(pair[1]) - 1.5))
			lowest[pair[0]] = minf(lowest.get(pair[0], 99.0), at.y)
			if pair[0] == "Swing":
				off_plane = maxf(off_plane, absf(at.z - HINGE.z))
		# The pendulum code made (pendulum.tscn): its bobs on their pins, in the plane its quarter turn put them in
		for p in scene.get_children():
			if is_pendulum(p) and (p as Node3D).global_position.x < 5.0:
				var bob := (p.get_node("Bob") as Node3D).global_position
				var bob2 := (p.get_node("Bob2") as Node3D).global_position
				pendulum_drift = maxf(pendulum_drift, absf(bob.distance_to(PENDULUM) - 1.5))
				pendulum_drift = maxf(pendulum_drift, absf(bob2.distance_to(bob) - 1.5))
				pendulum_off = maxf(pendulum_off, maxf(absf(bob.x), absf(bob2.x)))
				pendulum_low = minf(pendulum_low, bob2.y)
	if scene == null or (runner and runner.error == "" and tick < 90 and Time.get_ticks_msec() < 30000):
		return false
	var failures := PackedStringArray()
	if runner == null or runner.error != "" or tick < 90:
		failures.append("the rig's match didn't run to tick 90: %s" % (runner.error if runner else "no Purr autoload"))
	else:
		var crate := scene.get_node("Crate") as Node3D
		# At x=2 the surface rises just 0.24 m. The 2.4 m/s contact velocity launches the ball beyond that.
		if ramp_peak < 21.05:
			failures.append("the rotating ramp should launch the ball above the tilted surface, peak %.3f" % ramp_peak)
		if absf(crate.global_position.y - 1.0) > 0.05:
			failures.append("the crate scaled 2x should rest at y 1 (a 2 m box on the floor), and is at %.3f" % crate.global_position.y)
		if not crate.global_transform.basis.get_scale().is_equal_approx(Vector3(2, 2, 2)):
			failures.append("the crate should keep its scale of 2 on screen, and has %s" % crate.global_transform.basis.get_scale())
		# Nodes dragged into slots in the Inspector: in the main scene, each way, and in one code instantiates
		var heard := [scene.get_node("LinkA").heard, scene.get_node("LinkB").heard, scene.get_node("LinkRack").heard]
		if heard != [5, 3, 35]:
			failures.append("two nodes in each other's slots, and both in the rack in order, should hear 5, 3 and 35, and heard %s" % [heard])
		for p in scene.get_children():
			if is_pendulum(p) and p.alive and (p.tag_ticks == 0 or p.get_node("Tag").hangs_from != 2):
				failures.append("the pendulum and its tag should be in each other's slots: it saw %d ticks, and its tag hangs from %d" % [p.tag_ticks, p.get_node("Tag").hangs_from])
		# What slides and turns under a character takes it along: 2 m from its middle, where it stood on it
		if not scene.get_node("Standing").grounded:
			failures.append("Standing should show the simulated floor contact on Turner")
		var turner := scene.get_node("Turner") as Node3D
		var stands := turner.to_local((scene.get_node("Standing") as Node3D).global_position)
		if turner.position.x < 31.0 or turner.rotation.y < 1.0 or absf(stands.length() - Vector3(2, 1.2, 0).length()) > 0.05 or absf(stands.z) > 0.2:
			failures.append("a character on a platform that slides and turns should go with it, staying at (2, 1.2, 0) of it: it is at %s, and the platform went to x %.2f and turned %.2f" % [stands, turner.position.x, turner.rotation.y])
		# What a character's moves met: 6 m/s between walls that leave it 4 m, so it turns at ticks 20 and 60, at a Post
		# first; and a floor and a Post at once, which it can't go past
		var bouncer := scene.get_node("Bouncer")
		if bouncer.bounces != 2 or bouncer.off_posts != 1 or bouncer.facing < 0.99 or absf(bouncer.whole + 0.1) > 0.001 or absf(bouncer.met_x - 67.5) > 0.02:
			failures.append("the Bouncer should have turned twice by move_and_collide, once at a Post, and last at x 67.5, facing x, with 0.1 m of travel and remainder: it has %d, %d, %.3f, %.3f, %.3f" % [bouncer.bounces, bouncer.off_posts, bouncer.met_x, bouncer.facing, bouncer.whole])
		# Floating motion mode: where Godot's own character goes by the same velocities, to a move's length and a half
		# (what is shown may be a tick behind)
		var drifter := scene.get_node("Drifter")
		if drifter.walls < 40 or drifter.floors > 0:
			failures.append("a floating character meets walls alone, whichever way they face: it was on a wall in %d ticks, on a floor or a ceiling in %d" % [drifter.walls, drifter.floors])
		for t: int in [20, 40, 55, 65, 80, 88]:
			if not drifts_at.has(t) or floats_at.size() < t:
				failures.append("no place of the floating characters at tick %d" % t)
				continue
			print("floating at tick %d: the match's %s, Godot's %s" % [t, drifts_at[t], floats_at[t - 1]])
			if drifts_at[t].distance_to(floats_at[t - 1]) > 0.17:
				failures.append("the Drifter is at %s at tick %d, and Godot's own at %s" % [drifts_at[t], t, floats_at[t - 1]])
		var slider := scene.get_node("Slider")
		if slider.met != 2 or slider.posts < 30 or absf(slider.steep - PI / 2.0) > 0.01 or absf(slider.global_position.x - 61.0) > 0.02 or not slider.none_before:
			failures.append("the Slider should stop at x 61 with two slide collisions at once, a Post's wall at 90 degrees among them: it is at %.3f with %d, met a Post %d times, at %.3f radians, and began with none: %s" % [slider.global_position.x, slider.met, slider.posts, slider.steep, slider.none_before])
		if absf(slider.walked - 6.0) > 0.05 or absf(slider.real) > 0.2 or absf(slider.last) > 0.01:
			failures.append("the Slider's get_real_velocity should be 6 as it walks and none at the Post, with no get_last_motion there: they are %.3f, %.3f and %.4f" % [slider.walked, slider.real, slider.last])
		# Node3D's methods that move and turn a node: each as Godot's own leave a node that begins where it did
		# (Perched, under Moved and half its size, only looks)
		var twins := [Node3D.new(), Node3D.new(), Node3D.new()]
		root.add_child(twins[0])
		root.add_child(twins[1])
		twins[0].add_child(twins[2])
		twins[0].position = Vector3(50, 0, 0)
		twins[0].scale = Vector3.ONE * 2.0
		twins[1].position = Vector3(50, 200, 0)
		twins[2].position = Vector3(0, 150, 0)
		for i in 5:
			for twin: Node3D in [twins[0], twins[1]]:
				twin.translate(Vector3(0.5, 0, -1))
				twin.rotate_x(0.3)
				twin.rotate_y(0.5)
				twin.rotate_z(-0.2)
				twin.translate_object_local(Vector3(0, 0.25, 0))
				twin.global_translate(Vector3(0.1, 0, 0))
				twin.rotate(Vector3(0.6, 0.8, 0), 0.4)
				twin.rotate_object_local(Vector3.UP, 0.7)
		for i in 3:
			var twin: Node3D = twins[i]
			var mover := scene.get_node(["Moved", "Looker", "Moved/Perched"][i]) as Node3D
			if twin.position.y > 100.0:
				twin.look_at(Vector3(0, 100, 0))
			if not mover.position.is_equal_approx(twin.position) and mover.position.distance_to(twin.position) > 0.001 or mover.quaternion.angle_to(twin.quaternion) > 0.002:
				failures.append("%s should be where Godot's translate, rotate and look_at leave a node, at %s turned %s: it is at %s turned %s" % [mover.name, twin.position, twin.quaternion, mover.position, mover.quaternion])
		twins[0].free()
		twins[1].free()
		_angles(failures, scene.get_node("Angler"))
		_sums(failures, scene.get_node("Sums"))
		_shoved(failures, scene.get_node("Shover"))
		var probe := scene.get_node("RayProbe")
		if not probe.far_hit or absf(probe.far_y - 1.0) > 0.05 or probe.far_up < 0.99:
			failures.append("a ray down at the dumbbell's second sphere should meet its top at y 1, facing up: hit %s at %.3f, normal y %.3f" % [probe.far_hit, probe.far_y, probe.far_up])
		if probe.past_hit:
			failures.append("a ray past the floor's edge should find nothing, and found something")
		# Collision layers and masks, Godot's rule: two bodies meet where either one's mask has the other's layer
		var ghost := scene.get_node("Ghost") as Node3D
		if ghost.global_position.y > -1.0:
			failures.append("the Ghost (layer 2, mask 2) should fall through the floor (layer 1, mask 1), and is at y %.3f" % ghost.global_position.y)
		# A floor's own mask holds nothing up
		for n in ["Skipped", "SkippedMover", "Unasked", "Kept"]:
			var y := (scene.get_node(n) as Node3D).global_position.y
			if (absf(y - 1.0) < 0.1) != (n == "Kept"):
				failures.append("%s should %s its floor, and is at y %.3f" % [n, "rest on" if n == "Kept" else "fall past", y])
		var lander := scene.get_node("Lander") as Node3D
		if absf(lander.global_position.y - 0.5) > 0.05:
			failures.append("the Lander (layer 4, mask 1) should rest on the floor at y 0.5, its mask having the floor's layer, and is at %.3f" % lander.global_position.y)
		if probe.blind_hit:
			failures.append("a ray with a mask of layer 2 down at the Lander (layer 4) and the floor (layer 1) should meet neither, and met something")
		if absf(probe.lander_y - 1.0) > 0.05:
			failures.append("a ray with a mask of layer 4 should meet the Lander's top at y 1, and met %.3f" % probe.lander_y)
		if absf(probe.inside_y - 0.5) > 0.05 or probe.inside_normal != 0.0:
			failures.append("a ray from inside the Lander with hit_from_inside should meet it where it starts (y 0.5) with no normal, and met y %.3f with a normal %.3f long" % [probe.inside_y, probe.inside_normal])
			# More joints: a cone-twist's cone, a 6DOF that turns about x alone, a 6DOF's spring along y
			if cone_drift > 0.05 or cone_low < 5.15:
				failures.append("the bob on a ConeTwistJoint3D with a swing span of 30 degrees should stay 1.5 from it and above y 5.25 (6 - 1.5 sin 30): it strayed %.3f and got as low as %.3f" % [cone_drift, cone_low])
			if six_drift > 0.05 or six_off > 0.05 or six_low > 5.0:
				failures.append("the bob on a Generic6DOFJoint3D free to turn about x alone should swing down in the plane x = -13, 1.5 from it: it strayed %.3f, left the plane by %.3f and got as low as %.3f" % [six_drift, six_off, six_low])
			var sprung := (scene.get_node("Sprung") as Node3D).global_position
			if absf(sprung.y - (6.0 - 9.8 / 50.0)) > 0.03 or Vector2(sprung.x - 12.0, sprung.z + 12.0).length() > 0.02:
				failures.append("a 1 kg box on a Generic6DOFJoint3D's spring along y of 50 N/m, damped near critically, should settle 0.196 below it at y 5.804, straight below: it is at %s" % sprung)
			# Another node changed from code: the Shooter hurts each Target (a ToughTarget by its own `hurt`), lifts it by
			# its helper and moves it 3 m along z
			for t in [["Target", 2, Vector3(20, 1, 23)], ["ToughTarget", 20, Vector3(24, 1, 23)]]:
				var target := scene.get_node(t[0]) as Node3D
				if target.hits != t[1] or target.lifted != 1.0 or not target.global_position.is_equal_approx(t[2]):
					failures.append("the Shooter should leave %s with %d hits, lifted once, at %s: it has %d hits, lifted %.1f, at %s" % [t[0], t[1], t[2], target.hits, target.lifted, target.global_position])
			if scene.get_node("Shooter").total != 22:
				failures.append("the Shooter's hurt() calls should have returned 2 and 20 (22 in all), and gave %d" % scene.get_node("Shooter").total)
			# A layer and mask set from code: the Diver, on layer 2 meeting nothing from tick 30, falls through the floor
			var diver := scene.get_node("Diver")
			if diver.global_position.y > -1.0 or not diver.on_two or diver.meets_one or diver.layer_then != 2:
				failures.append("the Diver should fall through the floor once its code puts it on layer 2 and takes layer 1 from its mask, reading layer 2 on, mask 1 off and a layer of 2: it is at y %.3f, read %s, %s, %d" % [diver.global_position.y, diver.on_two, diver.meets_one, diver.layer_then])
			if probe.touching != 1 or probe.touching_bodies != 1:
				failures.append("a ball of radius 0.5 at y 1.2 with a mask of layer 4 should overlap the Lander, one rigid body, and found %d (%d rigid)" % [probe.touching, probe.touching_bodies])
			if probe.clear != 0:
				failures.append("a ball of radius 0.1 at y 1.2 should overlap nothing (the Lander's top is at y 1), and found %d" % probe.clear)
			if absf(probe.dropped - 0.45) > 0.01:
				failures.append("a unit box moved from y 6 down 10 should meet the Lander's top 0.45 of the way, and went %.3f" % probe.dropped)
		# Shapes past box, sphere and capsule: each body rests where its shape holds it
		for rest in [["Pyramid", Vector3(-7, 0.5, -7), "a convex hull, its base on the floor"],
				["Can", Vector3(7, 0.5, -7), "a cylinder standing on the floor"],
				["Block", Vector3(7, 2.5, 7), "a box on a concave pad at y 2"],
				["Bale", Vector3(-30, 20.5, 0), "a box on a concave shape of 288 triangles, which is a file of its own"],
				["Pebble", Vector3(-7, 1.5, 7), "a box on a height map of height 1"],
				["OnCsg", Vector3(-50, 20.5, 0), "a box on a CSGBox3D that uses collision"],
				["OnGrid", Vector3(-60, 20.5, 0), "a box where four cells of a GridMap meet"],
				["OnPolygon", Vector3(-70, 20.5, 0), "a box on a CollisionPolygon3D"]]:
			var at := (scene.get_node(rest[0]) as Node3D).global_position
			if at.distance_to(rest[1]) > 0.05:
				failures.append("the %s (%s) should rest at %s, and is at %s" % [rest[0], rest[2], rest[1], at])
		# A scene code instantiated with bodies, joints and a simulated node under its root (pendulum.tscn)
		var kept: Node3D = null
		var freed := 0
		for p in scene.get_children():
			if is_pendulum(p) and not p.is_queued_for_deletion():
				if (p as Node3D).global_position.x < 5.0:
					kept = p
				else:
					freed += 1
		if kept == null:
			failures.append("the pendulum PendulumMaker instantiated at %s isn't there" % PENDULUM)
		else:
			var tag := kept.get_node("Tag") as Node3D
			if tag.global_position.distance_to(PENDULUM + Vector3.UP) > 0.05 or tag.ticks < 30:
				failures.append("the pendulum's Tag should be 1 above its root at %s and tick, and is at %s with %d ticks" % [PENDULUM + Vector3.UP, tag.global_position, tag.ticks])
			if pendulum_drift > 0.05:
				failures.append("the pendulum's bobs should stay 1.5 from its pin and from each other, and one strayed %.3f from that" % pendulum_drift)
			if pendulum_off > 0.05:
				failures.append("the pendulum turned a quarter about y should swing in the plane x = 0, and left it by %.3f" % pendulum_off)
			if pendulum_low > 6.5:
				failures.append("the pendulum's lower bob should swing down below y 6.5, and got as low as %.3f" % pendulum_low)
		if freed > 0:
			failures.append("the pendulum freed at tick 40 is still shown")
		# What was made under the pendulums' roots: the kept one's 2 bobs, its tag, its pin's anchor and its 2 joints
		var parted := runner.packet.entities.filter(func(e): return e.components.has("Godot.ScenePart"))
		var roots := {}
		for e in parted:
			roots[str(e.components["Godot.ScenePart"].root)] = true
		if parted.size() != 6 or roots.size() != 1:
			failures.append("the match should hold the 6 entities made under the kept pendulum's root (the freed one's going with it), and holds %d under %d roots: %s" % [parted.size(), roots.size(), parted.map(func(e): return "%s at %s" % [e.components.keys(), e.components.get("Godot.ScenePart")])])
		if drift > 0.05:
			failures.append("the bobs should stay 1.5 from their joints, and one strayed %.3f from that" % drift)
		for own in doors.get_children():
			if own is RigidBody3D:
				var door := scene.get_node("Doors/" + own.name) as Node3D
				# A motor pushes Godot's hinge some way past its limit
				var angles := [rad_to_deg(own.rotation.z), rad_to_deg(door.rotation.z)]
				if absf(angles[0] - angles[1]) > 15.0 or own.position.distance_to(door.position) > 0.3:
					failures.append("%s should end where Godot's own does, %.1f degrees at %s, and is %.1f degrees at %s" % [own.name, angles[0], own.position, angles[1], door.position])
		if lowest.get("Bob", 99.0) > 3.6 or lowest.get("Swing", 99.0) > 3.6:
			failures.append("the bobs should swing down below their joints to y 3.5, and got as low as %s" % lowest)
		if off_plane > 0.01:
			failures.append("the bob on the hinge should turn about the hinge's z, and left its plane by %.3f" % off_plane)
	var ok := failures.is_empty()
	var rec := {"scenario": "C08_physics_3d", "frontend": "godot", "pass": ok, "ticks": tick}
	if not ok:
		rec["reason"] = failures[0]
	print("PURR_CONFORMANCE " + JSON.stringify(rec))
	if ok:
		print("ok: tick %d: the 2x crate rests at y 1, a ray met the dumbbell's second sphere, the bobs swing on a pin and a hinge" % tick)
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return false


# A node's angle in the world. Godot 4.5's own global_rotation reads it wrong under a scaled node, as the Angler is
func _world_angle(node: Node3D) -> Vector3:
	if Engine.get_version_info().hex >= 0x040600:
		return node.global_rotation
	return node.global_basis.orthonormalized().get_euler()


# A node's `rotation`, each way it is set and read: as Godot's own Node3D has it after the same lines (angler.gd)
func _angles(failures: PackedStringArray, angler: Node3D) -> void:
	var twin := Node3D.new()
	var under := Node3D.new()
	root.add_child(twin)
	twin.add_child(under)
	twin.scale = Vector3.ONE * 2.0
	for i in 5:
		twin.rotation.x += 0.2
		twin.rotation.y += 0.5
		twin.rotation.z -= 0.1
		twin.rotation += Vector3(0.01, 0.0, 0.02)
	var seen := twin.rotation
	var degrees := twin.rotation_degrees
	twin.rotation = Vector3(0.4, -2.0, 1.2)
	twin.rotation_degrees.y = 30.0
	under.global_rotation = Vector3(0.2, 1.1, -0.4)
	under.global_rotation = _world_angle(under) + Vector3(0, deg_to_rad(10.0), 0)
	var under_seen := _world_angle(under)
	twin.position = Vector3(50, 300, 0)
	under.position = Vector3(0, 5, 0)
	var axes := [-under.global_transform.basis.z, under.global_basis * Vector3(1, 2, 3), under.global_transform * Vector3(1, 2, 3), under.transform.basis * Vector3(1, 2, 3), -under.basis.z,
		twin.global_transform.basis.x, twin.transform.basis * Vector3(1, 2, 3), twin.global_transform * Vector3(1, 2, 3)]
	var turned := under.global_basis.get_rotation_quaternion()
	twin.rotation.x += 0.1
	twin.global_rotation = _world_angle(twin) + Vector3(0, 0.2, 0)
	twin.rotation_degrees += Vector3(0.0, 0.0, 5.0)
	var hooked := angler.get_node("Hooked") as Node3D
	# The Angler sets its child's rotation in the world, two ticks later
	if angler.hooked_seen.distance_to(_world_angle(under)) > 0.002:
		failures.append("the Angler should read the Hooked's angle in the world as %s: it read %s" % [_world_angle(under), angler.hooked_seen])
	under.global_rotation = Vector3(0.3, 0.7, 0.1)
	if angler.seen.distance_to(seen) > 0.001 or angler.degrees.distance_to(degrees) > 0.05:
		failures.append("the Angler should read its angles as Godot's %s, %s degrees: it read %s, %s" % [seen, degrees, angler.seen, angler.degrees])
	if hooked.seen.distance_to(under_seen) > 0.001 or hooked.degrees.distance_to(twin.rotation_degrees) > 0.05:
		failures.append("the Hooked should read its angle in the world as %s, and the Angler's as %s degrees: it read %s, %s" % [under_seen, twin.rotation_degrees, hooked.seen, hooked.degrees])
	for i in axes.size():
		if hooked.axes.size() != axes.size() or hooked.axes[i].distance_to(axes[i]) > 0.01:
			failures.append("the Hooked should read its axes and the Angler's as Godot's %s: it read %s" % [axes, hooked.axes])
			break
	if hooked.turned.angle_to(turned) > 0.002:
		failures.append("the Hooked's global_basis should be turned by %s: it read %s" % [turned, hooked.turned])
	if angler.quaternion.angle_to(twin.quaternion) > 0.002 or hooked.quaternion.angle_to(under.quaternion) > 0.002:
		failures.append("the Angler and the Hooked should be turned as Godot's are, %s and %s: they are %s and %s" % [twin.quaternion, under.quaternion, angler.quaternion, hooked.quaternion])
	twin.free()


## Another node moved and turned by Node3D's methods, and places taken to and from it
func _shoved(failures: PackedStringArray, shover: Node3D) -> void:
	var twin := Node3D.new()
	var under := Node3D.new()
	root.add_child(twin)
	twin.add_child(under)
	twin.transform = shover.transform
	under.position = Vector3(0, 5, 0)
	for i in 4:
		under.translate(Vector3(0.5, 0, -1))
		under.rotate_x(0.3)
		under.rotate_y(0.5)
		under.rotate_z(-0.2)
		under.translate_object_local(Vector3(0, 0.25, 0))
		under.global_translate(Vector3(0.1, 0, 0))
		under.rotate(Vector3(0.6, 0.8, 0), 0.4)
		under.rotate_object_local(Vector3.UP, 0.7)
	var seen := [twin.to_local(Vector3(1, 2, 3)), twin.to_global(Vector3(1, 2, 3)), under.to_local(Vector3(1, 2, 3)), under.to_global(Vector3(1, 2, 3)), twin.to_local(under.global_position)]
	for i in seen.size():
		if i >= shover.seen.size() or shover.seen[i].distance_to(seen[i]) > 0.01:
			failures.append("the Shover's to_local and to_global should be Godot's %s: they are %s" % [seen, shover.seen])
			break
	var shoved := shover.get_node("Shoved") as Node3D
	if shoved.position.distance_to(under.position) > 0.002:
		failures.append("the Shoved should be at %s, where Godot's methods leave a node: it is at %s" % [under.position, shoved.position])
	twin.free()


## GDScript's own math, worked out in the match and by Godot
func _sums(failures: PackedStringArray, sums: Node3D) -> void:
	var own: Node3D = (sums.get_script() as Script).new()
	own.work()
	for list: String in ["numbers", "flats", "solids", "answers", "wholes"]:
		var got: Array = sums.get(list)
		var want: Array = own.get(list)
		var off := PackedStringArray()
		for i in want.size():
			var near: bool = i < got.size() and (got[i] == want[i] if list in ["answers", "wholes"] else
				absf(got[i] - want[i]) < 0.0005 if list == "numbers" else got[i].distance_to(want[i]) < 0.0005)
			if not near:
				off.append("%d: %s, not %s" % [i, got[i] if i < got.size() else "nothing", want[i]])
		if want.is_empty() or not off.is_empty():
			failures.append("GDScript's math in the match should be Godot's: of the Sums' %d %s, %d aren't: %s" % [want.size(), list, off.size(), "; ".join(off.slice(0, 12))])
	own.free()
