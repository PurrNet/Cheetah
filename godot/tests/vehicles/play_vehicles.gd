## Plays the car rig (rig.tscn, the main scene of purr_godot_vehicles's copy of the demo, its scripts GDScript's or C#'s)
## in the match to tick 420: the car goes where Godot's own went (twin_vehicles.gd, whose file is given), one code made
## from its scene goes the same way, a plain VehicleBody3D does what another node told it, and each VehicleWheel3D's node
## is where its suspension has it, steered and rolled. Then a wheel is taken off, and a car away with its own. Prints the table of the match's run and Godot's
extends SceneTree

const TICKS := 420
const GONE := 445   # the garage takes a wheel and a car away at 430
var failures := PackedStringArray()
var looked := false
var twin := []
var at := {}   # tick: the car's transform
var made_at := {}
var steered := 0.0
var straight := 0.0
var rolled := INF   # how far the mark on top of a rear wheel is from where a wheel rolling along the road has it
var last := -1
var let_go := false   # the made car's wheels left the road when its code took its Collision Mask's layers


func _initialize() -> void:
	twin = JSON.parse_string(FileAccess.get_file_as_string(OS.get_cmdline_user_args()[0]))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var scene := current_scene
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if scene != null and tick != last and tick > 0:
		last = tick
		at[tick] = (scene.get_node("Car") as Node3D).global_transform
		var made := _made(scene)
		if made != null:
			made_at[tick] = made.global_transform
			let_go = let_go or _of(made, "let_go")
		if tick == 280:
			steered = _yaw(scene.get_node("Car/FrontLeft"))
			straight = _yaw(scene.get_node("Car/RearLeft"))
		if tick == 90:
			var car := scene.get_node("Car") as Node3D
			var wheel := car.get_node("RearLeft") as Node3D
			var turned := car.position.z / 0.4
			rolled = ((wheel.get_node("Tire") as Node3D).global_position - wheel.global_position).distance_to(Vector3(0, cos(turned), sin(turned)) * 0.4)
	if scene != null and tick >= TICKS and not looked:
		looked = true
		_look(scene)
	if scene == null or (runner and runner.error == "" and tick < GONE and Time.get_ticks_msec() < 60000):
		return false
	if runner == null or runner.error != "" or tick < GONE:
		failures.append("the rig's match didn't run to tick %d: %s" % [GONE, runner.error if runner else "no Purr autoload"])
	else:
		_gone(scene)
	return _end()


func _look(scene: Node) -> void:
	var car := scene.get_node("Car") as VehicleBody3D
	if not car.freeze:
		failures.append("Car (a VehicleBody3D) isn't frozen: the match doesn't have it, and Godot's own physics moves it")
	if _of(car, "wheels") != 4:
		failures.append("the car's four wheels should be there in `spawned`, and it found %s" % _of(car, "wheels"))
	if not _of(car, "on_road"):
		failures.append("the wheels stand on Floor, and get_contact_body gave nothing or a car")
	if _of(car, "landed") < 5 or _of(car, "landed") > 40:
		failures.append("all four wheels should stand on the road soon after the car falls 1 m, and did at tick %d" % _of(car, "landed"))
	if _of(car, "rolls") < 100.0:
		failures.append("a rear wheel should have turned, and did %.1f rpm at most" % _of(car, "rolls"))
	_parity()
	_wheels(scene)
	_others(scene)


# After the garage took the plain car's wheel off and its own car away
func _gone(scene: Node) -> void:
	if _made(scene) != null:
		failures.append("the made car should be gone at tick %d, and its node is there" % GONE)
	if not let_go:
		failures.append("the made car set its collision_mask to 0 at its tick 424, and its wheels still stood on the road at 426")
	var parked := scene.get_node("Parked")
	var shown := parked.get_children().filter(func(n: Node) -> bool: return n is VehicleWheel3D and n.visible).map(func(n: Node) -> String: return n.name)
	if shown != ["FrontRight", "RearLeft", "RearRight"]:
		failures.append("the plain car should have lost its FrontLeft wheel alone, and shows %s" % [shown])
	elif parked.global_basis.y.y > 0.9999:
		failures.append("the plain car should lean on the corner its wheel is gone from, and stands level")


func _made(scene: Node) -> VehicleBody3D:
	var script = scene.get_node("Car").get_script()
	for n in scene.get_children():
		if n.get_script() == script and n.name != "Car":
			return n
	return null


# A rig script's field, by GDScript's name or by C#'s
static func _of(node: Node, field: String) -> Variant:
	return node.get(field if field in node else field.to_pascal_case())


# A wheel's turn about its car's up: its axle's
func _yaw(wheel: Node3D) -> float:
	return atan2(-wheel.basis.x.z, wheel.basis.x.x)


# The match against Godot's own, aligned as the 2D rig's is: on the fall
func _parity() -> void:
	for t in range(1, TICKS + 1):
		if not at.has(t):
			failures.append("missing sample at tick %d" % t)
			return
	var best := 0
	var least := INF
	for shift in range(-3, 4):
		var e := 0.0
		for t in range(5, 20):
			e += absf(at[t].origin.y - twin[t + shift - 1][1])
		if e < least:
			least = e
			best = shift
	print("the car's run against Godot's own VehicleBody3D (its steps aligned by %+d):" % best)
	print("| tick | match | Godot | apart | turned apart |")
	print("|---|---|---|---|---|")
	for t: int in [60, 120, 150, 180, 240, 300, 330, 360, 400]:
		var row: Array = twin[t + best - 1]
		var here: Transform3D = at[t]
		var there := Vector3(row[0], row[1], row[2])
		var turn := here.basis.get_rotation_quaternion().angle_to(Quaternion(row[3], row[4], row[5], row[6]))
		print("| %d | %.3v | %.3v | %.3f | %.4f |" % [t, here.origin, there, here.origin.distance_to(there), turn])
		if here.origin.distance_to(there) > 0.15 or turn > 0.03:
			failures.append("at tick %d the car is %.3f m and %.4f radians from where Godot's own is" % [t, here.origin.distance_to(there), turn])


# Each wheel's node stands on the road (Godot's own draws its wheels some way into it: 3.6 cm here), the front ones steered
func _wheels(scene: Node) -> void:
	if absf(steered - 0.3) > 0.02 or absf(straight) > 0.02:
		failures.append("at tick 280 the front wheels' nodes should be steered 0.3 radians and the rear ones not: %.3f and %.3f" % [steered, straight])
	if rolled > 0.03:
		failures.append("at tick 90 a rear wheel should have rolled as far as its car went, and a mark on it is %.3f m off" % rolled)
	for of: Node in [scene.get_node("Car"), _made(scene), scene.get_node("Parked")]:
		for w: String in ["FrontLeft", "FrontRight", "RearLeft", "RearRight"]:
			var wheel := of.get_node(w) as Node3D
			var low := wheel.global_position.y
			if absf(low - 0.4) > 0.03:
				failures.append("%s's %s has a radius of 0.4 and stands on the road at 0, and its node is at %.3f" % [of.name, w, low])


# The car code made, 30 m aside and a tick or two behind, and the plain one, sent backwards and turning
func _others(scene: Node) -> void:
	var made := _made(scene)
	if made == null or not made_at.has(400):
		failures.append("the garage should have made a second car from car.tscn")
		return
	if _of(made, "wheels") != 4:
		failures.append("the made car's four wheels should be there in `spawned`, and it found %s" % _of(made, "wheels"))
	var least := INF
	for behind in range(0, 5):
		least = minf(least, (made_at[400].origin - Vector3(30, 0, 0)).distance_to(at[400 - behind].origin))
	if least > 0.05:
		failures.append("the made car should be where the rig's is, 30 m aside: %.3f m off, at %s" % [least, made_at[400].origin])
	var parked := scene.get_node("Parked") as Node3D
	var garage := scene.get_node("Garage")
	if parked.position.z > -5.0 or absf(parked.rotation.y) < 0.1:
		failures.append("the plain car was sent backwards with one front wheel steered, and is at %s turned %.3f" % [parked.position, parked.rotation.y])
	var hung := parked.get_node("FrontLeft") as Node3D
	var read: Vector3 = _of(garage, "parked_at")
	if not _of(garage, "parked_steers") or _of(garage, "parked_force") != -1000.0 or read.distance_to(hung.position) > 0.02:
		failures.append("simulated code should read of the plain car's wheel what its node shows, %s: it read %s, steers %s, and of the car %.1f" % [
			hung.position, read, _of(garage, "parked_steers"), _of(garage, "parked_force")])


func _end() -> bool:
	for f in failures:
		printerr("FAIL " + f)
	if failures.is_empty():
		print("ok: the car rig's match ran to tick %d as Godot's own car, within the tolerances above" % TICKS)
	quit(0 if failures.is_empty() else 1)
	return true
