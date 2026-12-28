## Plays rig.tscn, a C# game: what the Inspector sets on its nodes, and on a scene its code makes, is in the match, with
## the nodes under that scene's root, a SimulatedComponent child's fields on its parent's entity, and a push beside a
## body's middle turns it, whoever pushes and however.
extends SceneTree

var failed := 0
var looked := false
var aiming: Node
var pressed := -1   # the tick `Fire` was set in, for one frame


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	# Set before the match runs: kept, and every tick's once it does
	aiming = load("res://tests/linked/Aiming.cs").new()
	_set_aim.call_deferred(0.5, 1, false)


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if not current_scene or not runner or not runner.packet:
		return false
	if not looked and runner.packet.tick >= 30:
		looked = true
		var kinds := PackedInt32Array()
		if runner.find_all("Shot").copy_to(kinds, "Kind") != 2 or kinds != PackedInt32Array([1, 2]):
			_fail("the first request for shots must read the frame already shown")
		# Once this frame's nodes ran: before, Godot's physics may have written a body's older place back
		create_timer(0.0).timeout.connect(_look)
	if pressed < 0 and runner.packet.tick >= 10:
		_is("LinkA", "Yaw", 0.5)
		_is("LinkA", "Weapon", 1)
		# Pressed and let go before the next tick, which has it
		_set_aim(1.25, 7, true)
		_set_aim(1.25, 7, false)
		pressed = runner.packet.tick
	if runner.packet.tick < 60:
		return false
	_is("LinkA", "Yaw", 1.25)
	_is("LinkA", "Stick", Vector2(0.25, -1.0))
	_is("LinkA", "Weapon", 7)
	_is("LinkA", "Shots", 1)
	var shots := runner.find_all("Shot")
	var positions := PackedVector3Array([Vector3.ZERO])
	var flat := PackedFloat32Array()
	if shots.copy_to(positions, "Position") != 2 or positions != PackedVector3Array([Vector3(1, 2, 3), Vector3(4, 5, 6)]) or shots.copy_to(flat, "Position") != 2 or flat.size() != 6 or flat[5] != 6 or not aiming.call("CheckShots"):
		push_error("A batch of shots did not reach both Godot hosts")
		failed += 1
	shots.read(func(bytes: PackedByteArray, stride: int) -> void:
		if stride != 16 or bytes.size() != 32 or bytes.decode_s32(stride) != 2:
			push_error("Wrong packed shot rows")
			failed += 1
	)
	_reads(true)
	aiming.free()
	# kit.tscn's root is gone by now, and what was under it with it: Carrier's gun is left
	_is("Maker", "Wheels", 0)
	_is("Maker", "Guns", 1)
	_is("Maker", "Guards", 3)
	_is("Maker", "Stuns", 4)   # guard.tscn's root lost its own
	# hut.tscn, a static body's scene code made: its root and the Door under it, with the Inspector's Width
	_is("Maker", "Huts", 1)
	_is("Maker", "Doors", 1)
	_is("Maker", "DoorWidths", 3)
	# parcel.tscn, a RigidBody3D with a plain node's script: the body falls from 20 m, and what's under it with it
	var parcels := root.find_children("*", "RigidBody3D", true, false).filter(func(n: Node) -> bool: return n.has_node("Tag"))
	if parcels.size() != 1:
		_fail("one parcel should have been made, and %d were" % parcels.size())
	else:
		var parcel: RigidBody3D = parcels[0]
		var tag: Node3D = parcel.get_node("Tag")
		if parcel.global_position.y > 17.0 or parcel.global_position.y < 12.0 or absf(parcel.global_position.x - 200.0) > 0.01:
			_fail("the parcel should have fallen some 4 m from (200, 20, 0) by now, and is at %s" % parcel.global_position)
		if not tag.position.is_equal_approx(Vector3(0, 1, 0)) or parcel.get("Ticks") < 50 or tag.get("Ticks") < 50:
			_fail("the parcel's Tag should be 1 m over it, and both count their ticks: it is at %s, and they count %s and %s" % [
				tag.position, parcel.get("Ticks"), tag.get("Ticks")])
	_struck()
	if failed == 0:
		print("passed: what the Inspector sets in a C# game, the nodes under a scene code makes, SimulatedComponent children, and pushes beside a body's middle")
	quit(1 if failed else 0)
	return false


# What plain C# reads of a guard and of the shots: its Mark and its Stunnable are taken off after 40 ticks
func _reads(undressed: bool) -> void:
	var guard: Node = root.find_children("*", "", true, false).filter(func(n: Node) -> bool: return n.get("Strength") == 5)[0]
	var wrong: String = aiming.call("CheckReads", guard, undressed)
	if wrong != "":
		_fail("plain C# at tick %d: %s" % [(root.get_node("Purr") as PurrRunner).packet.tick, wrong])


# A body thrown down at 6 m/s at a wall with no script: the match and this machine hear one hit, of the wall, at its top
func _struck() -> void:
	var hammer := current_scene.get_node("Hammer")
	for field in ["Touches", "Hits", "Heard", "Confirmed"]:
		_is("Hammer", field, 1)
	for pair in [["Speed", "HeardSpeed"], ["Point", "HeardPoint"], ["Normal", "HeardNormal"]]:
		if hammer.get(pair[0]) != hammer.get(pair[1]):
			_fail("%s is %s in the match and %s on this machine" % [pair[0], hammer.get(pair[0]), hammer.get(pair[1])])
	_is("Hammer", "HeardOf", "Anvil")
	var speed: float = hammer.get("Speed")
	var point: Vector3 = hammer.get("Point")
	if absf(speed - 6.0) > 0.2:
		_fail("Hammer should have hit at 6 m/s, and hit at %f" % speed)
	if absf(point.y - 0.5) > 0.1 or absf(point.x + 200.0) > 0.6 or not (hammer.get("Normal") as Vector3).is_equal_approx(Vector3.UP):
		_fail("Hammer should have hit the wall's top, pushed up: at %s, pushed %s" % [point, hammer.get("Normal")])
	var waits := current_scene.get_node("Waits")
	if waits.get("Touches") < 1 or waits.get("HeardOf") != "Ram" or absf(waits.get("Speed") - 3.0) > 0.2:
		_fail("a platform should have rammed Waits at 3 m/s: %s touches, hit by '%s' at %f" % [waits.get("Touches"), waits.get("HeardOf"), waits.get("Speed")])


func _set_aim(yaw: float, weapon: int, fire: bool) -> void:
	if not aiming.call("Set", yaw, Vector2(0.25, -1.0), weapon, fire):
		_fail("Session.SetInput refused the game's own input")


func _look() -> void:
	_reads(false)
	# LinkA hears LinkB's 5; LinkB hears LinkA's 3, and a hundred times the 3 and the 5 in its array
	_is("LinkA", "Heard", 5)
	_is("LinkB", "Heard", 803)
	_is("Maker", "Sum", 10)
	# made.tscn's own Number, the Given its maker gives it over the scene's 4, and the script's Kept
	var made := _with("Seen")
	if made != null and made.get("Seen") != 975:
		_fail("the scene made by code should count 975 from its values, and counts %s" % made.get("Seen"))
	# The turn of a 1 kg cube of 1 m pushed with 1 N s, 1 m beside its middle: 1 / (1 / 6)
	for body in ["SelfImpulse", "SelfForce", "ByImpulse", "ByForce", "Quiet"]:
		var wanted := 0.0 if body == "Quiet" else 6.0
		var spin: float = current_scene.get_node(body).get("Spin")
		if absf(spin - wanted) > 0.6:
			_fail("%s should turn at about %d rad/s, and turns at %f" % [body, wanted, spin])
	# A Stunnable child's component is on its Guard's entity, with the Inspector's Hits: Recover finds both on it, in the
	# main scene, on guard.tscn's root and on the Guard under that root. A plain Node3D with one (Post) is an entity for
	# it, in the main scene and under guard.tscn's root, its node where the scene put it
	_is("Maker", "Guards", 3)
	_is("Maker", "Stuns", 5)
	var felt := []
	for guard in root.find_children("*", "", true, false).filter(func(n: Node) -> bool: return n.get("Felt") != null):
		felt.append(guard.get("Felt"))
		var stun: Node = guard.get_node_or_null("Stun")
		if stun == null:
			_fail("%s should have its Stun child" % guard.get_path())
			continue
		var ticks: int = stun.get("Ticks")
		if ticks < 20:
			_fail("%s's Ticks should count each tick Recover ran on its guard, and is %d" % [stun.get_path(), ticks])
		if guard.get("Shown") != ticks:
			_fail("%s's view should show its Stun's %d ticks, and shows %s" % [guard.get_path(), ticks, guard.get("Shown")])
		if not stun.get("SameEntity"):
			_fail("%s should be bound, alive, to its guard's entity" % stun.get_path())
	felt.sort()
	if felt != [403, 705, 908]:
		_fail("the guards should feel 403, 705 and 908 (their Stun's Hits and their Strength), and feel %s" % [felt])
	var posts := root.find_children("Post", "Node3D", true, false)
	if posts.size() != 2:
		_fail("there should be two Posts, and there are %d" % posts.size())
	for post: Node3D in posts:
		var post_stun := post.get_node("Stun")
		if post_stun.get("Ticks") < 20 or not post_stun.get("SameEntity"):
			_fail("%s should count its entity's ticks, bound to it, and has %s, bound: %s" % [post_stun.get_path(), post_stun.get("Ticks"), post_stun.get("SameEntity")])
		var at := Vector3(0, 0, -60) if post.get_parent() == current_scene else Vector3(2, 0, 0)
		if not post.global_position.is_equal_approx(at):
			_fail("%s should be shown at %s, and is at %s" % [post.get_path(), at, post.global_position])
	var main_stun := current_scene.get_node("Guard/Stun")
	var left: float = main_stun.get("SecondsLeft")
	# (its script's own is 1: going down from the Inspector's 2.5, half a second's worth by now)
	if left >= 2.5 or left < 1.5:
		_fail("Guard/Stun's SecondsLeft should go down from its Inspector's 2.5, and is %f after %d ticks" % [left, main_stun.get("Ticks")])
	# A gun goes where the body it's under goes, half a meter beside it, turned as it is; each holds the other
	# Sampled before Step sets velocity again, so this reads what the previous step left of 2 m/s: the project's default
	# Linear Damp, 0.1 a second, off it
	var speed: float = current_scene.get_node("Carrier").get("ShownSpeed")
	var damped := 2.0 * (1.0 - 0.1 / 60.0)
	if not is_equal_approx(speed, damped):
		_fail("Carrier should show its simulated speed of %s m/s, got %s" % [damped, speed])
	_gun(current_scene.get_node("Carrier/Gun"), 4, Vector3(0.5, 0, 0))
	_is("Maker", "Guns", 2)
	_is("Maker", "Wheels", 1)
	var wheel := _with("Pair")
	if wheel == null:
		return
	_gun(wheel.get_node("../Gun"), 6, Vector3(0, 0, -0.5))
	var at: Vector3 = wheel.get("At")
	if not at.is_equal_approx(Vector3(0, 0, 97)) or wheel.get("Wheels") != 1:
		_fail("the wheel under the kit should be at (0, 0, 97) with one in its list, and is at %s with %s" % [at, wheel.get("Wheels")])
	if not (wheel as Node3D).global_position.is_equal_approx(at):
		_fail("the wheel's node should be shown at %s, and is at %s" % [at, (wheel as Node3D).global_position])


func _gun(gun: Node, rounds: int, away: Vector3) -> void:
	# (What it holds moves 2 / 60 m a tick, before or after it looks)
	if gun.get("Shots") != rounds or (gun.get("Away") as Vector3).distance_to(away) > 0.05:
		_fail("%s should have %d shots, %s from its holder, and has %s, %s from it" % [gun.get_path(), rounds, away, gun.get("Shots"), gun.get("Away")])
	var shown := (gun as Node3D).global_position - (gun.get_parent() as Node3D).global_position
	if shown.distance_to(away) > 0.1:
		_fail("%s should be shown %s from its parent, and is %s from it" % [gun.get_path(), away, shown])


# The one node with a field of this name
func _with(field: String) -> Node:
	var found := root.find_children("*", "", true, false).filter(func(n: Node) -> bool: return n.get(field) != null)
	if found.size() != 1:
		_fail("one node should have %s, and %d have" % [field, found.size()])
		return null
	return found[0]


func _is(node: String, field: String, wanted: Variant) -> void:
	var got: Variant = current_scene.get_node(node).get(field)
	if got != wanted:
		_fail("%s's %s should be %s, and is %s" % [node, field, wanted, got])


func _fail(why: String) -> void:
	failed += 1
	printerr("FAIL: " + why)
