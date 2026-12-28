## Cars as the build reads them of a scene and the lowering writes them (PurrBuild._wheel, PurrLowerVehicle.link and
## parts): each case a scene made here of Godot's nodes, walked and lowered as the build does
## its main scene, and the lines the Purr must have, or the problems it must say. Run by purr_godot_lower.
extends SceneTree

const CAR := "extends SimulatedVehicleBody3D\n\n%s\n\n#@simulate\nfunc _drive(_delta: float) -> void:\n\tengine_force = 100.0\n%s"

var failed := 0
var cases := 0
var car_path := ""   # the script of the car made last: a file a car, as Godot keeps the first it read of one


func _initialize() -> void:
	_places()
	_fields()
	_missing()
	_inspector()
	_masks()
	_component()
	_pedals()
	_instantiated()
	_pedals_in_scene()
	print("%d of %d car scenes as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


# `files`: with the project's scene files looked through, as the build does
func _lower(root: Node3D, scripts := [], files := false) -> PurrLower:
	var scene := []
	var build := PurrBuild.new()
	var simulated := {}
	for s in scripts:
		simulated[s.path] = true
	build._walk(root, root, simulated, scene)
	var lower := PurrLower.new()
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	if files:
		lower.set("pedals_finder", Callable(build, "_scenes_have_pedals"))
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	return lower


func _case(name: String, lower: PurrLower, want: Array, problems := [], unwanted := []) -> void:
	cases += 1
	var wrong := PackedStringArray()
	var said := lower.errors.map(func(e: Dictionary) -> String: return "%s %s" % [e.code, e.message])
	said.append_array(lower.warnings.map(func(e: Dictionary) -> String: return "%s %s" % [e.code, e.message]))
	if said.size() != problems.size():
		wrong.append("wanted %d problems, and got %s" % [problems.size(), said])
	for p: String in problems:
		if not said.any(func(s: String) -> bool: return p in s):
			wrong.append("no problem says `%s`: %s" % [p, said])
	for w: String in want:
		if not w in lower.text:
			wrong.append("the Purr has no `%s`" % w)
	for w: String in unwanted:
		if w in lower.text:
			wrong.append("the Purr has `%s`" % w)
	if wrong.is_empty():
		print("ok   %s" % name)
		return
	failed += 1
	printerr("FAIL %s:\n    %s\n%s" % [name, "\n    ".join(wrong), lower.text if problems.is_empty() else ""])


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


# A car of `script` (its fields and the lines of its tick after the first), or none of its own, with a box and four
# wheels: FrontLeft and FrontRight steer, RearLeft and RearRight drive
func _car(script := "") -> VehicleBody3D:
	var car := VehicleBody3D.new()
	car.name = "Car"
	car.mass = 800.0
	if script != "":
		car_path = "res://tests/case_car%d.gd" % cases
		_write(car_path, script)
		car.set_script(load(car_path))
	var box := CollisionShape3D.new()
	box.shape = BoxShape3D.new()
	car.add_child(box)
	for at in [["FrontLeft", Vector3(0.8, 0, 1.3)], ["FrontRight", Vector3(-0.8, 0, 1.3)], ["RearLeft", Vector3(0.8, 0, -1.3)], ["RearRight", Vector3(-0.8, 0, -1.3)]]:
		var w := VehicleWheel3D.new()
		w.name = at[0]
		w.position = at[1]
		w.use_as_steering = at[1].z > 0.0
		w.use_as_traction = at[1].z < 0.0
		car.add_child(w)
	return car


func _root(nodes: Array) -> Node3D:
	var root := Node3D.new()
	root.name = "Main"
	for n: Node in nodes:
		root.add_child(n)
	return root


func _code(fields: String, lines := "") -> String:
	return CAR % [fields, lines]


func _places() -> void:
	var car := _car()
	car.position = Vector3(0, 2, 0)
	var turned := car.get_node("FrontLeft") as VehicleWheel3D
	turned.rotation.y = PI / 2
	turned.wheel_radius = 0.35
	turned.suspension_stiffness = 40.0
	turned.brake = 2.0
	var mirrored := car.get_node("FrontRight") as VehicleWheel3D
	mirrored.scale = Vector3(1, 1, -1)
	_case("a car with no script of its own: its body's Vehicle, and a part of it for each wheel, turned and set as its node is", _lower(_root([car])),
		["angularDamping = 0.1 }, Vehicles.Vehicle, Box3D.Box", "Spawn(Box3D.Part { of = body_0 }, Box3D.Wheel { rotation = quaternion(0.0, 0.70710677, 0.0, 0.70710677) }",
			"Vehicles.VehicleWheel { position = float3(0.8, 0.0, 1.3), radius = 0.35, restLength = 0.15, frictionSlip = 10.5, rollInfluence = 0.1, travel = 0.2, stiffness = 40.0",
			"steers = true, brake = 2.0 }, GodotWheel {  }, GodotSource", "drives = true }, GodotWheel {  }, GodotSource", "view Godot_ShowWheel("])
	var big := _car()
	big.scale = Vector3(2, 2, 2)
	_case("a scaled car's wheels hang where its nodes show them", _lower(_root([big])),
		["position = float3(1.6, 0.0, 2.6)", "GodotWheel { scale = float3(2.0, 2.0, 2.0) }"])


func _fields() -> void:
	var text := _code("@onready var left: VehicleWheel3D = $FrontLeft\n@onready var right := %FrontRight as VehicleWheel3D\n@onready var rear: Array[VehicleWheel3D] = [$RearLeft, $\"RearRight\"]\n@export var spare: VehicleWheel3D",
		"\tleft.brake = 1.0\n\tright.brake = 1.0\n\trear[0].brake = 1.0\n\tspare.brake = 1.0\n")
	var car := _car(text)
	var root := _root([car])
	var right := car.get_node("FrontRight")
	right.owner = root
	right.unique_name_in_owner = true
	car.set("spare", car.get_node("RearRight"))
	_case("a car's fields hold its wheels: by `$Path`, by `%Name`, a list of them, and by the Inspector", _lower(root, [{"path": car_path, "text": text}]),
		["{ spare = wheel_4, left = wheel_1, right = wheel_2, rear = [wheel_3, wheel_4] }"])


func _missing() -> void:
	var text := _code("@onready var left: VehicleWheel3D = $FrontLfet")
	var root := _root([_car(text)])
	_case("a wheel its scene doesn't have is a problem that lists those it has", _lower(root, [{"path": car_path, "text": text}]), [],
		["PGD0118 `left` is `$FrontLfet`, but Car in res://arena.tscn has no VehicleWheel3D there, only $FrontLeft, $FrontRight, $RearLeft, $RearRight."])


func _inspector() -> void:
	var car := _car()
	car.engine_force = 50.0
	_case("Engine Force set on the car in the Inspector moves nothing, as in Godot, and is said", _lower(_root([car])),
		["Vehicles.Vehicle, Box3D.Box"], ["PGD0119 "])
	car = _car()
	(car.get_node("RearLeft") as VehicleWheel3D).engine_force = 50.0
	_case("Engine Force set on a wheel in the Inspector drives it", _lower(_root([car])), ["engineForce = 50.0 }, GodotWheel"])


func _masks() -> void:
	var car := _car()
	car.collision_layer = 2
	car.collision_mask = 1
	var road := StaticBody3D.new()
	var box := CollisionShape3D.new()
	box.shape = BoxShape3D.new()
	road.add_child(box)
	road.collision_layer = 1
	var ghost := road.duplicate() as StaticBody3D
	ghost.collision_layer = 4
	var ground := road.duplicate() as StaticBody3D
	_case("a car's wheels stand on what its Collision Mask includes", _lower(_root([car, road, ghost])), ["category = -1, mask = 0x1 }, Vehicles"], [], ["mask = -1 }, Vehicles"])
	var text := _code("", "\tcollision_mask = 4\n")
	car = _car(text)
	# (its wheels go by it: Godot.WheelsMeet, of packages/godot)
	_case("a car's code sets its Collision Mask", _lower(_root([car, ground]), [{"path": car_path, "text": text}]),
		["Godot.SetFilter(filter, layers.layer, layers.mask, false);", "layers.mask = 0x4;"])


func _component() -> void:
	var part := "extends SimulatedComponent\n\nvar wear := 0.25\n"
	_write("res://tests/case_wear.gd", part)
	var car := _car()
	var worn := Node.new()
	worn.name = "Wear"
	worn.set_script(load("res://tests/case_wear.gd"))
	car.get_node("FrontLeft").add_child(worn)
	_case("a SimulatedComponent under a wheel is on the wheel's entity", _lower(_root([car]), [{"path": "res://tests/case_wear.gd", "text": part}]),
		["CaseWear"])


# A PurrCar, the addon's own SimulatedComponent: under a car, whose systems come with it, or where it drives nothing
func _pedals() -> void:
	var text := _code("@onready var car: PurrCar = $PurrCar", "\tcar.throttle = 1.0\n")
	var car := _car(text)
	car.add_child(_purr_car("PurrCar"))
	_case("a PurrCar's settings are its car's, whose code gives it the pedals", _lower(_root([car]), [{"path": car_path, "text": text}]),
		["PurrCar { top_speed = 20.0,", "mut PurrCar purrCar", "purrCar.throttle = 1.0;", "system Godot_DriveCars("], [], ["world.Edit<PurrCar>(row.car"])
	car = _car()
	car.add_child(_purr_car("PurrCar"))
	_case("a PurrCar no script names is there too", _lower(_root([car])), ["PurrCar { top_speed = 20.0,", "system Godot_DriveCars("])
	_case("no PurrCar, none of its systems", _lower(_root([_car()])), ["Vehicles.Vehicle"], [], ["PurrCar"])
	car = _car()
	car.add_child(_purr_car("PurrCar"))
	car.add_child(_purr_car("Other"))
	_case("two on one car", _lower(_root([car])), [], ["PGD0128 Car/PurrCar and Car/Other are on the same car, which has one PurrCar. Delete one of them."])
	var crate := RigidBody3D.new()
	crate.name = "Crate"
	var box := CollisionShape3D.new()
	box.shape = BoxShape3D.new()
	crate.add_child(box)
	crate.add_child(_purr_car("PurrCar"))
	_case("one under a body that is no car", _lower(_root([crate])), [],
		["PGD0128 Crate/PurrCar drives the VehicleBody3D it is right under, and Crate isn't one. Move it under the car's VehicleBody3D."])
	_case("one whose car has none there", _lower(_root([_car(text)]), [{"path": car_path, "text": text}]), [],
		["PGD0128 `car` is `$PurrCar`, but Car in res://arena.tscn has no PurrCar there. Name the PurrCar's node by where it is from this one, or add it."])
	text = _code("@onready var car: PurrCar = $PurrCar\n@export var other: PurrCar", "\tcar = other\n")
	car = _car(text)
	car.add_child(_purr_car("PurrCar"))
	_case("the field of a car's own can't become another's", _lower(_root([car]), [{"path": car_path, "text": text}]), [],
		["PGD0128 `car` is the PurrCar right under this node, so it can't become another."])


func _purr_car(named: String) -> PurrCar:
	var pedals := PurrCar.new()
	pedals.name = named
	pedals.top_speed = 20.0
	return pedals


# A car's scene that code instantiates: its wheels come with it, and its fields hold them before `spawned`
func _instantiated() -> void:
	var text := "class_name CaseCar\n" + _code("@onready var left: VehicleWheel3D = $FrontLeft\n@export var rear: VehicleWheel3D", "\tleft.brake = 1.0\n\trear.brake = 2.0\n")
	var car := _car(text)
	car.set("rear", car.get_node("RearLeft"))
	for n in car.get_children():
		n.owner = car
	var packed := PackedScene.new()
	packed.pack(car)
	ResourceSaver.save(packed, "res://tests/case_car.tscn")
	car.free()
	var fields := "extends SimulatedIdentity\n\n@export var car: PackedScene\n"
	_write("res://tests/case_garage.gd", fields)
	var garage := Node3D.new()
	garage.name = "Garage"
	garage.set_script(load("res://tests/case_garage.gd"))
	garage.set("car", load("res://tests/case_car.tscn"))
	var code := fields + "\n#@simulate\nfunc _step(_delta: float) -> void:\n\tvar made := car.instantiate() as CaseCar\n\tmade.position = Vector3(0, 3, 0)\n\tget_parent().add_child(made)\n"
	_case("a car code instantiates comes with its wheels, held by its fields", _lower(_root([garage]),
		[{"path": "res://tests/case_garage.gd", "text": code}, {"path": car_path, "text": text}]),
		["Vehicles.VehicleWheel { position = float3(0.8, 0.0, 1.3)", "left = ", "rear = "])


# A PurrCar only the scene of a car that code instantiates has: no script names it, and the main scene has none
func _pedals_in_scene() -> void:
	var text := "class_name CaseQuiet\n" + _code("")
	var car := _car(text)
	car.add_child(_purr_car("PurrCar"))
	for n in car.get_children():
		n.owner = car
	var packed := PackedScene.new()
	packed.pack(car)
	ResourceSaver.save(packed, "res://tests/case_quiet.tscn")
	car.free()
	var fields := "extends SimulatedIdentity\n\n@export var quiet: PackedScene\n"
	_write("res://tests/case_depot.gd", fields)
	var depot := Node3D.new()
	depot.name = "Depot"
	depot.set_script(load("res://tests/case_depot.gd"))
	depot.set("quiet", load("res://tests/case_quiet.tscn"))
	var code := fields + "\n#@simulate\nfunc _step(_delta: float) -> void:\n\tvar made := quiet.instantiate() as CaseQuiet\n\tget_parent().add_child(made)\n"
	_case("a PurrCar no script names is in a car code instantiates", _lower(_root([depot]),
		[{"path": "res://tests/case_depot.gd", "text": code}, {"path": car_path, "text": text}], true),
		["PurrCar { top_speed = 20.0", "system Godot_DriveCars("])
	DirAccess.remove_absolute("res://tests/case_quiet.tscn")
