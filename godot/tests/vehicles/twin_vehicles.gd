## The car rig (rig.tscn) on Godot's own VehicleBody3D, for play_vehicles.gd to hold the match's run against: the Purr
## autoload is freed before the scene loads, and the car's simulated code (rig_car.gd's, or RigCar.cs's) is called each
## physics frame. The car's place and turn after each step are written to the file given.
extends SceneTree

const TICKS := 420
var out := ""
var steps := 0
var record := []


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	var purr := root.get_node_or_null("Purr")
	if purr:
		purr.free()
	# This reference run deliberately uses native physics without the match.
	set_meta(&"_purr_looked", true)
	change_scene_to_file("res://tests/vehicles/rig.tscn")
	Session.start()


func _physics_process(delta: float) -> bool:
	if current_scene == null:
		return false
	var car := current_scene.get_node("Car") as VehicleBody3D
	var csharp := car.has_method("SetUp")
	if not current_scene.has_meta(&"stepped"):
		current_scene.set_meta(&"stepped", true)
		car.freeze = false   # which its base sets for the match to move it
		car.call("SetUp" if csharp else "_set_up")
	else:
		var q := car.quaternion
		record.append([car.position.x, car.position.y, car.position.z, q.x, q.y, q.z, q.w])
		steps += 1
	car.callv("Drive" if csharp else "_drive", [] if csharp else [delta])
	if steps >= TICKS:
		var f := FileAccess.open(out, FileAccess.WRITE)
		f.store_string(JSON.stringify(record))
		f.close()
		print("twin: Godot's own car, %d steps written to %s: its grip fell to %.3f, a rear wheel turned %.1f rpm at most, and it stood at tick %d" % ([steps, out] + ["grip", "rolls", "landed"].map(func(f: String) -> Variant: return car.get(f.to_pascal_case() if csharp else f))))
		quit(0)
	return false
