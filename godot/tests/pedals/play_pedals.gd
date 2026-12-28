## Plays the PurrCar rig (rig.tscn, the main scene of purr_godot_pedals's copy of the demo, its scripts GDScript's or C#'s)
## in the match: a truck its own code gives the pedals, one code made from its scene, and a plain VehicleBody3D that
## another node drives, each as fast as its PurrCar's Inspector says, and its speed readable on this machine
extends SceneTree

const TICKS := 700
var failures := PackedStringArray()
var last := -1
var at := {}       # tick: the truck's place
var shown := {}    # tick: the speed its PurrCar's node shows
var made := {}     # tick: where the truck code made is
var parked := {}
var steered := 0.0


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var scene := current_scene
	var runner := root.get_node_or_null("Purr") as PurrRunner
	var tick: int = runner.packet.tick if runner and runner.packet else 0
	if scene != null and tick != last and tick > 0:
		last = tick
		var truck := scene.get_node("Truck") as Node3D
		at[tick] = truck.global_position
		shown[tick] = _of(truck.get_node("PurrCar"), "speed")
		parked[tick] = (scene.get_node("Parked") as Node3D).global_position
		for n in scene.get_children():
			if n.get_script() == truck.get_script() and n != truck:
				made[tick] = n.global_position
		if tick == 330:
			steered = _yaw(truck.get_node("FrontLeft"))
	if scene == null or (runner and runner.error == "" and tick < TICKS and Time.get_ticks_msec() < 60000):
		return false
	if runner == null or runner.error != "" or tick < TICKS:
		failures.append("the rig's match didn't run to tick %d: %s" % [TICKS, runner.error if runner else "no Purr autoload"])
	else:
		_look(scene)
	for f in failures:
		printerr("FAIL " + f)
	if failures.is_empty():
		print("ok: a PurrCar drove three cars to tick %d" % TICKS)
	quit(0 if failures.is_empty() else 1)
	return true


func _look(scene: Node) -> void:
	var truck := scene.get_node("Truck")
	var fast: float = _of(truck, "fastest")
	print("the truck: %.2f m/s at most of 15, %.2f backwards of 4, at %.2v, %.2v, %.2v and %.2v by ticks 300, 420, 540 and 700; its front wheel steered %.3f" % [
		fast, _of(truck, "backwards"), at[300], at[420], at[540], at[700], steered])
	if fast < 14.0 or fast > 15.3:
		failures.append("its Inspector says a top speed of 15 m/s, and it went %.2f" % fast)
	if absf(at[300].x) > 0.1 or at[300].z < 30.0:
		failures.append("the truck should go straight ahead (+Z) to tick 300, and is at %s" % at[300])
	if at[420].x < 1.0:
		failures.append("a steer of 1 is to the driver's left, as VehicleBody3D's steering is and +X here, and it went to %s from %s" % [at[420], at[300]])
	if steered < 0.05:
		failures.append("the front wheels' nodes should be steered to the left at tick 330, and are at %.3f radians" % steered)
	if not _of(truck, "stood"):
		failures.append("two seconds of the brake should have it standing")
	var back: float = _of(truck, "backwards")
	if back > -3.0 or back < -4.3:
		failures.append("its Inspector says 4 m/s backwards, and it went %.2f" % back)
	var real: float = (at[300] - at[290]).length() * 6.0
	if absf(shown[300] - real) > 0.3:
		failures.append("its PurrCar's node shows a speed of %.2f m/s at tick 300, and it goes %.2f" % [shown[300], real])
	if not made.has(300) or absf((made[300] - Vector3(60, 0, 0)).z - at[300].z) > 1.0:
		failures.append("the truck code made should go as the other does, 60 m aside: it is at %s, and that at %s" % [made.get(300), at[300]])
	var seen: float = _of(scene.get_node("Valet"), "seen")
	print("the plain car: %.2f m/s at most of 8, at %.2v and %.2v by ticks 400 and 700" % [seen, parked[400], parked[700]])
	if seen < 6.0 or seen > 8.3:
		failures.append("half a throttle takes the plain car near its 8 m/s, and it went %.2f" % seen)
	if parked[700].z - parked[690].z > 0.5:
		failures.append("the handbrake should have stopped the plain car, which goes on: %s to %s in ten ticks" % [parked[690], parked[700]])


# A rig script's field, by GDScript's name or by C#'s
static func _of(node: Node, field: String) -> Variant:
	return node.get(field if field in node else field.to_pascal_case())


# A wheel's turn about its car's up
func _yaw(wheel: Node3D) -> float:
	return atan2(-wheel.basis.x.z, wheel.basis.x.x)
