## Cars in simulated GDScript: a SimulatedVehicleBody3D, and the VehicleWheel3D nodes under one, which simulated code
## drives, steers, brakes and reads by Godot's own names. In the match a car's body has a
## Vehicles.Vehicle, and each wheel is an entity of its own, a Box3D.Part of the body with a Vehicles.VehicleWheel
## (packages/vehicles). PurrLowerCtx asks here first of what a line reads, sets or calls; `ctx` is one and `lower` its
## PurrLower, neither named, as a cycle of names leaks the scripts at exit.
@tool
class_name PurrLowerVehicle
extends RefCounted

const BASE := "SimulatedVehicleBody3D"
const CAR := "Entity:VehicleBody3D"
const WHEEL := "Entity:VehicleWheel3D"
const WHEEL_TYPES := ["VehicleWheel3D", "Array[VehicleWheel3D]"]

## What a car is told to do, all its wheels or one: [the component's field, the functions' name in packages/vehicles]
const SAID := {"engine_force": ["engineForce", "EngineForce"], "steering": ["steering", "Steering"], "brake": ["brake", "Brake"]}
## Whether the car's engine force and steering are a wheel's, likewise
const TAKES := {"use_as_traction": ["drives", "Drives"], "use_as_steering": ["steers", "Steers"]}
## A wheel's settings, as Vehicles.VehicleWheel has them
const SETTINGS := {"wheel_radius": "radius", "wheel_rest_length": "restLength", "wheel_friction_slip": "frictionSlip",
	"wheel_roll_influence": "rollInfluence", "suspension_travel": "travel", "suspension_stiffness": "stiffness",
	"suspension_max_force": "mostForce", "damping_compression": "compression", "damping_relaxation": "relaxation"}
## What a wheel says of the last step: %s its Box3D.Wheel
const STATES := {"is_in_contact": ["%s.grounded", "bool"], "get_skidinfo": ["Vehicles.GripOf(%s)", "float"],
	"get_rpm": ["Vehicles.RpmOf(%s)", "float"], "get_contact_point": ["%s.point", "Vector3"], "get_contact_normal": ["%s.normal", "Vector3"]}
const PLACES := ["position", "global_position", "rotation", "rotation_degrees", "global_rotation", "global_rotation_degrees",
	"quaternion", "transform", "global_transform", "basis", "global_basis", "scale"]


## Whether a type of the lowering's is a car: a simulated class that extends SimulatedVehicleBody3D, or a VehicleBody3D
static func is_car(lower: RefCounted, type: String) -> bool:
	return type == CAR or (type.begins_with("Entity:") and lower._classes.get(type.substr(7), {}).get("base", "") == BASE)


## Whether the code being lowered runs for a car: in its own script, or a system's with a car among its parameters
static func is_own(ctx: RefCounted) -> bool:
	return ctx.info.get("base", "") == BASE or ctx.sys_body_base == BASE


# The car the code runs for, whose Vehicles.Vehicle it has as `vehicle`: 1 to read it, 2 to change it
static func _own(ctx: RefCounted, how: int) -> void:
	ctx.lower.uses_vehicles = true
	ctx.needs.vehicle = maxi(ctx.needs.vehicle, how)


## What the car the code runs for was last told, `engine_force` of its own: [] for any other name
static func own_value(ctx: RefCounted, name: String) -> Array:
	if not SAID.has(name):
		return []
	_own(ctx, 1)
	return ["vehicle.%s" % SAID[name][0], "float"]


# The car of the wheel `wheel`, as the arguments that follow it in packages/vehicles: the one the code runs for with
# what the code has said of it so far, which the World doesn't have yet; nothing for code that runs for no car
static func _its_car(ctx: RefCounted) -> String:
	if not is_own(ctx):
		return ""
	_own(ctx, 1)
	return ", %s, vehicle" % ctx.me()


static func _reads(ctx: RefCounted) -> void:
	ctx.lower.uses_vehicles = true
	ctx.needs.world = maxi(ctx.needs.world, 1)


## A car's or a wheel's member read on another node, `o` it as [text, type]: [] for a name that's neither's
static func read(ctx: RefCounted, e: Dictionary, o: Array, name: String, target: bool) -> Array:
	if o[1] != WHEEL:
		if not SAID.has(name) or not is_car(ctx.lower, o[1]):
			return []
		_reads(ctx)
		return ["world.Get<Vehicles.Vehicle>(%s).%s" % [o[0], SAID[name][0]], "float"]
	if target and name in PLACES:
		return _placed(ctx, e, name)
	if name in PLACES or not (SAID.has(name) or TAKES.has(name) or SETTINGS.has(name)):
		if name in PLACES or ctx.lower._signals.has(name):
			return []
		ctx.err(e, "PGD0118", "`%s` of a VehicleWheel3D isn't part of the match. Simulated code has its `engine_force`, `steering`, `brake`, settings (`wheel_radius`, `suspension_stiffness`, ...), place and contact: `is_in_contact()`, `get_skidinfo()`, `get_rpm()`. What only shows on screen goes in `_process`." % name)
		return ["", ""]
	_reads(ctx)
	if SAID.has(name):
		return ["Vehicles.%sOf(world, %s%s)" % [SAID[name][1], o[0], _its_car(ctx)], "float"]
	return ["world.Get<Vehicles.VehicleWheel>(%s).%s" % [o[0], TAKES[name][0] if TAKES.has(name) else SETTINGS[name]],
		"bool" if TAKES.has(name) else "float"]


# Whether an expression is a wheel, asked before anything is written of it: a name's or a field's type, or `as`
static func _is_wheel(ctx: RefCounted, e: Dictionary) -> bool:
	while e.k == "paren":
		e = e.e
	if e.k == "binary" and e.op == "as":
		return e.r.k == "name" and e.r.id == "VehicleWheel3D"
	if e.k == "index":
		return _type_of(ctx, e.obj) == "Array[%s]" % WHEEL
	return _type_of(ctx, e) == WHEEL


static func _type_of(ctx: RefCounted, e: Dictionary) -> String:
	if e.k == "data_raw":   # (a node in a local ahead of the line)
		return e.type
	if e.k == "name" and ctx.locals.has(e.id):
		return ctx.locals[e.id]
	var cls: String = ctx.info.get("name", "")
	if e.k == "attr":
		if e.obj.k != "name" or e.obj.id != "self":
			var of: String = "Entity:" + ctx.sys_params[e.obj.id].cls if e.obj.k == "name" and ctx.sys_params.has(e.obj.id) else _type_of(ctx, e.obj)
			cls = of.trim_prefix("Entity:").trim_prefix("Row:")
	elif e.k != "name":
		return ""
	var name: String = e.name if e.k == "attr" else e.id
	var owner: String = ctx.lower.declaring(cls, "fields", name)
	return ctx.lower.field_ctx_type(ctx.lower._classes[owner].fields[name], owner) if owner != "" else ""


static func _placed(ctx: RefCounted, e: Dictionary, name: String) -> Array:
	ctx.err(e, "PGD0118", "A wheel's `%s` is where its scene hangs it and what its suspension does, so simulated code only reads it. Move the VehicleWheel3D in the scene, or set its `wheel_rest_length`, `suspension_travel` or `steering`." % name)
	return ["", ""]


## A wheel's method called on it, `o` it as [text, type]: [] for one any node has (`queue_free`)
static func call_on(ctx: RefCounted, e: Dictionary, o: Array, name: String) -> Array:
	if o[1] != WHEEL:
		return []
	if STATES.has(name) or name in ["get_contact_body", "get_parent"]:
		if not e.args.is_empty():
			ctx.err(e, "PGD0118", "`%s()` takes no arguments." % name)
			return ["", ""]
		_reads(ctx)
		match name:
			"get_contact_body":
				return ["Vehicles.GroundOf(world, %s)" % o[0], "Entity"]
			"get_parent":
				return ["world.Get<Box3D.Part>(%s).of" % o[0], CAR]
		return [STATES[name][0] % ("world.Get<Box3D.Wheel>(%s)" % o[0]), STATES[name][1]]
	if name in ["queue_free", "get_child", "get_child_count", "to_global", "to_local"]:
		return []
	if name in ["reparent", "translate", "translate_object_local", "global_translate", "rotate", "rotate_x", "rotate_y", "rotate_z",
			"rotate_object_local", "look_at"]:
		return _placed(ctx, e, "position" if "translate" in name else "parent" if name == "reparent" else "rotation")
	ctx.err(e, "PGD0118", "`%s()` of a VehicleWheel3D isn't part of the match. Simulated code can ask it `is_in_contact()`, `get_skidinfo()`, `get_rpm()`, `get_contact_body()`, `get_contact_point()` and `get_contact_normal()`." % name)
	return ["", ""]


## A statement that sets what a car or a wheel is told, or a wheel's setting: its lines go in `out`. False, with nothing
## said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	var name: String = t.id if t.k == "name" else (t.name if t.k == "attr" else "")
	if t.k == "attr":   # A wheel's place, whole or one axis of it
		var place: Dictionary = t.obj if name in ["x", "y", "z", "w"] and t.obj.k == "attr" else t
		if place.name in PLACES and _is_wheel(ctx, place.obj):
			_placed(ctx, place, place.name)
			return true
	if not (SAID.has(name) or TAKES.has(name) or SETTINGS.has(name)):
		return false
	var o := []
	if t.k == "name":
		if not SAID.has(name) or ctx.locals.has(name) or ctx.info.get("base", "") != BASE:
			return false
	elif t.obj.k == "name" and ctx._spawns.has(t.obj.id) and not ctx._spawns[t.obj.id].made:
		return false   # Before it's added: _spawn_assign says what can be set then
	elif t.obj.k == "name" and ctx.sys_params.has(t.obj.id):
		if ctx.sys_params[t.obj.id].base != BASE or not SAID.has(name):
			return false
		o = [ctx.me(), CAR]
	else:
		var said: int = ctx.lower.errors.size()
		o = [ctx.me(), "Entity:" + ctx.info.get("name", "")] if t.obj.k == "name" and t.obj.id == "self" else ctx.expr(t.obj)
		if o[0] == "":
			return ctx.lower.errors.size() > said
		if o[1] != WHEEL and not (SAID.has(name) and is_car(ctx.lower, o[1])):
			return false
	var v: Array = ctx.expr(s.value)
	if v[0] == "":
		return true
	var bool_wanted: bool = TAKES.has(name)
	if v[1] not in (["bool"] if bool_wanted else ["float", "int"]) or (bool_wanted and s.op != "="):
		ctx.err(s.value, "PGD0118", "`%s` is a %s. This is a %s." % [name, "bool" if bool_wanted else "float", v[1]])
		return true
	var value: String = v[0]
	var own: bool = t.k == "name" or (is_own(ctx) and o[0] == ("me" if ctx.kind == "helper" else "this"))
	if s.op != "=" and not SETTINGS.has(name):   # `engine_force += x`: from what it was told last
		var now: Array = own_value(ctx, name) if own else read(ctx, t, o, name, false)
		value = "%s %s (%s)" % [now[0], s.op.substr(0, s.op.length() - 1), value]
	if own:
		_own(ctx, 2)
		out.append({"text": "%sVehicles.Set%s(vehicle, %s);" % [pad, SAID[name][1], value], "line": s.line})
		return true
	ctx.lower.uses_vehicles = true
	ctx.needs.world = 2
	if o[1] != WHEEL:
		out.append({"text": pad + ctx._edited("Vehicles.Vehicle", o[0], "Vehicles.Set%s(edited, %%s);" % SAID[name][1], [value]), "line": s.line})
	elif SETTINGS.has(name):
		out.append({"text": pad + ctx._edited("Vehicles.VehicleWheel", o[0], "edited.%s %s %%s;" % [SETTINGS[name], s.op], [value]), "line": s.line})
	else:
		var does: String = (SAID[name] if SAID.has(name) else TAKES[name])[1]
		out.append({"text": pad + ctx._edited("Vehicles.VehicleWheel", o[0], "Vehicles.Set%s(edited, %%s, %%s);" % does,
			["Vehicles.CarOf(world, %s%s)" % [o[0], _its_car(ctx)], value]), "line": s.line})
	return true


## Fills each field that names its wheels by where their nodes are (`$FrontLeft`: the parser's `wheels`) as the Inspector
## fills its others, `links` of the node or the component that has it. `nodes`: a scene's, as PurrBuild describes them;
## `file` its path
static func link(lower: RefCounted, nodes: Array, file: String) -> void:
	var wheels := nodes.filter(func(n: Dictionary) -> bool: return n.has("wheel"))
	for n: Dictionary in nodes:
		_check_pedals(lower, n, file)
		for holder: Dictionary in [n] + n.get("components", []):
			for c: String in lower._classes.get(holder.get("class", ""), {}).get("chain", []):
				var fields: Dictionary = lower._classes[c].fields
				for name: String in fields:
					if fields[name].has("cars"):
						_link_pedals(lower, nodes, holder, c, name, file)
					if not fields[name].has("wheels"):
						continue
					var found := []
					for path: String in fields[name].wheels:
						found.append(_wheel_at(wheels, holder.path, path))
						if found.back() == "":
							var has := PackedStringArray()
							for w: Dictionary in wheels:
								if w.wheel.car == holder.path or holder.path != n.path:
									has.append("$" + w.path.get_file())
							var was: String = lower._file
							lower._file = lower._classes[c].file
							lower._error(fields[name].line, fields[name].col, "PGD0118", "`%s` is `%s`, but %s in %s has no VehicleWheel3D there%s. Name the wheel's node by where it is under the car, or add it." % [
								name, path if path.begins_with("%") else "$" + path, "the root" if holder.path == "." else holder.path, file,
								"" if has.is_empty() else ", only %s" % ", ".join(has)])
							lower._file = was
					if not found.has(""):
						if not holder.has("links"):
							holder["links"] = {}
						holder.links[name] = found if fields[name].type.begins_with("Array") else found[0]


# ...and one that names a PurrCar by where its node is: the car it's under, whose entity its fields are on. `%Name` isn't
# looked for, as only wheels say that they have one
static func _link_pedals(lower: RefCounted, nodes: Array, holder: Dictionary, cls: String, name: String, file: String) -> void:
	var field: Dictionary = lower._classes[cls].fields[name]
	var found := []
	for path: String in field.cars:
		var at: String = (holder.path + "/" + path).simplify_path()
		var on := nodes.filter(func(n: Dictionary) -> bool: return _pedals_of(n).get("path", "") == at)
		if on.is_empty():
			var was: String = lower._file
			lower._file = lower._classes[cls].file
			lower._error(field.line, field.col, "PGD0128", "`%s` is `%s`, but %s in %s has no PurrCar there. Name the PurrCar's node by where it is from this one, or add it." % [
				name, path if path.begins_with("%") else "$" + path, "the root" if holder.path == "." else holder.path, file])
			lower._file = was
			return
		found.append(on[0].path)
	if not holder.has("links"):
		holder["links"] = {}
	holder.links[name] = found if field.type.begins_with("Array") else found[0]


# The path of the wheel that `path` names from the node at `from`, "" for none. `%Name` is a unique name in the scene
# the wheel was saved in: this car's first, then any other's
static func _wheel_at(wheels: Array, from: String, path: String) -> String:
	if path.begins_with("%"):
		var called := wheels.filter(func(w: Dictionary) -> bool: return w.wheel.unique and w.path.get_file() == path.substr(1))
		for w: Dictionary in called:
			if w.wheel.car == from:
				return w.path
		return called[0].path if not called.is_empty() else ""
	var at := (from + "/" + path).simplify_path()
	return at if wheels.any(func(w: Dictionary) -> bool: return w.path == at) else ""


## The components of a wheel's entity beside its scripts': `n` as PurrBuild describes it, `body` its car's entity, and
## what it meets, as a ray does, what its car's Collision Mask includes (PurrLowerLayers)
static func parts(lower: RefCounted, n: Dictionary, body: String) -> Array:
	lower.uses_vehicles = true
	lower.wheels_shown = true
	var w: Dictionary = n.wheel
	var own := PackedStringArray(["position = " + lower._float3(w.at)])
	for name in SETTINGS:
		own.append("%s = %s" % [SETTINGS[name], lower._float(w[name])])
	for name in TAKES:
		if w[name]:
			own.append("%s = true" % TAKES[name][0])
	for name in SAID:
		if w[name] != 0.0:
			own.append("%s = %s" % [SAID[name][0], lower._float(w[name])])
	var across: Vector3 = w.across
	return ["%s.Part { of = %s }" % ["Box3D", body], "Box3D.Wheel { rotation = %s, %s }" % [lower._quat(w.turn), PurrLowerLayers.wheel(int(w.mask))],
		"Vehicles.VehicleWheel { %s }" % ", ".join(own),
		"GodotWheel { %s }" % ("" if across.is_equal_approx(Vector3.ONE) else "scale = " + lower._float3(across))]


## What shows the wheels, in GDScript's games and in C#'s (PurrBuildCSharp): where each is on its car's node, for the
## runner to put its node there (purr_runner.gd, the extension's wheel rows)
const SHOWN := """
// Where a wheel is on its car's node, hung, steered and rolled as the last step left it: the runner puts its node there
component GodotWheel
{
    float3 scale = float3(1.0, 1.0, 1.0); // The car's node's, which what's under it is scaled by
    local float3 position;
    local quaternion rotation = quaternion.identity;
}

view Godot_ShowWheel(Box3D.Wheel wheel, mut GodotWheel shown)
{
    Box3D.WheelPose(wheel, float3(0.0, 0.0, 0.0), quaternion.identity, out var at, out var turned);
    shown.position = at / shown.scale;
    shown.rotation = turned;
}"""


## The addon's own node that drives a car by its pedals: a SimulatedComponent like a game's, whose fields are its settings
const PEDALS := "PurrCar"
const PEDALS_SCRIPT := "res://addons/purr/runtime/purr_car.gd"
## ...and Godot C#'s, by its name in the match
const PEDALS_CSHARP := "PurrNet.Cheetah.PurrCar"
const PEDALS_CSHARP_SCRIPT := "res://addons/purr/csharp/PurrCar.cs"


## A game's scripts with PurrCar's own beside them where one names it, or the main scene or (as `finder` says) another of
## the project's has one
static func with_pedals(scripts: Array, scene: Array, finder: Callable) -> Array:
	var named := RegEx.create_from_string("\\b%s\\b" % PEDALS)
	if not scripts.any(func(s: Dictionary) -> bool: return named.search(s.text) != null) \
			and not scene.any(func(n: Dictionary) -> bool: return not _pedals_of(n).is_empty()) \
			and not (finder.is_valid() and finder.call()):
		return scripts
	return scripts + [{"path": PEDALS_SCRIPT, "text": FileAccess.get_file_as_string(PEDALS_SCRIPT)}]


static func _pedals_of(n: Dictionary) -> Dictionary:
	for c: Dictionary in n.get("components", []):
		if c.get("class", "") in [PEDALS, PEDALS_CSHARP]:
			return c
	return {}


## Whether a field holds the PurrCar right under its own node: `$PurrCar`, by a name alone
static func holds_own_pedals(field: Dictionary) -> bool:
	return field.type == PEDALS and field.get("cars", []).size() == 1 and not RegEx.create_from_string("[/%.]").search(field.cars[0])


## What's wrong with where a node's PurrCar is, in GDScript's games and in C#'s: not under a car, or another beside it,
## where neither would drive anything as it reads; "" for nothing
static func pedals_problem(n: Dictionary) -> String:
	var has: Array = n.get("components", []).filter(func(c: Dictionary) -> bool: return c.get("class", "") in [PEDALS, PEDALS_CSHARP])
	if has.size() > 1:
		return "%s and %s are on the same car, which has one %s. Delete one of them." % [has[0].path, has[1].path, PEDALS]
	if has.is_empty() or n.get("body", {}).has("vehicle"):
		return ""
	return "%s drives the VehicleBody3D it is right under, and %s isn't one. Move it under the car's VehicleBody3D." % [
		has[0].path, "the root" if n.get("path", ".") == "." else n.path]


static func _check_pedals(lower: RefCounted, n: Dictionary, file: String) -> void:
	var problem := pedals_problem(n)
	if problem == "":
		return
	var was: String = lower._file
	lower._file = file
	lower._error(0, 0, "PGD0128", problem)
	lower._file = was


## What a PurrCar does, in GDScript's games and in C#'s: packages/vehicles' DriveCar with its fields, `%s` each in the
## order of PEDAL_FIELDS by the language's names. Its steer is to the left above 0, as VehicleBody3D's steering is, and
## DriveCar's to the right
const DRIVEN := """
// Each PurrCar's pedals and settings, as what its car's wheels are told
[Stage(Box3D.PhysicsStages.Step, 16)]
system Godot_DriveCars(Time time, mut World world, query (Box3D.Wheel wheel, Vehicles.VehicleWheel own, Box3D.Part part) wheels, query (PurrCar car, with Vehicles.Vehicle) cars)
{
    mut Map<Entity, Vehicles.CarWheels> sums = [];
    foreach (var row in cars) sums[row.entity] = default;
    if (sums.count == 0) return;
    foreach (var row in wheels) Vehicles.AddWheel(sums, row.part.of, row.wheel, row.own);
    foreach (var row in cars)
    {
        float speed = Vehicles.DriveCar(world, row.entity,
            Vehicles.CarSettings { topSpeed = row.car.%s, reverseSpeed = row.car.%s, acceleration = row.car.%s, braking = row.car.%s,
                steerAngle = row.car.%s, steerAngleAtTopSpeed = row.car.%s, steerSpeed = row.car.%s, antiRoll = row.car.%s, downforce = row.car.%s },
            Vehicles.CarPedals { throttle = row.car.%s, steer = -row.car.%s, brake = row.car.%s, handbrake = row.car.%s },
            sums[row.entity], time.dt);
        if (speed != row.car.%s) world.Edit<PurrCar>(row.entity, driven) { driven.%s = speed; }
    }
}

[Stage(Box3D.PhysicsStages.Step, 18), After(Vehicles.Fit)]
system Godot_LockWheels(mut Box3D.Wheel wheel, Vehicles.VehicleWheel own, Box3D.Part part, World world)
{
    if (world.TryGet<PurrCar>(part.of, out var car) && car.%s) Vehicles.Lock(wheel, own, world.Get<Box3D.Body>(part.of).mass);
}"""
const PEDAL_FIELDS := ["top_speed", "reverse_speed", "acceleration", "braking", "steer_angle", "steer_angle_at_top_speed", "steer_speed",
	"anti_roll", "downforce", "throttle", "steer", "brake", "handbrake", "speed", "speed", "handbrake"]


## DRIVEN with the names the language gives PurrCar and its fields
static func driven(csharp := false) -> String:
	var text: String = DRIVEN.replace("\r", "") % PEDAL_FIELDS.map(func(f: String) -> String: return f.to_pascal_case() if csharp else f)
	if not csharp:
		return text
	return text.replace("(PurrCar car", "(%s car" % PEDALS_CSHARP).replace("<PurrCar>", "<%s>" % PEDALS_CSHARP)


## Another node's place where it may be a wheel, which has no Transform: the line each of
## Godot's *Of helpers (PurrLower) begins with then: [packages/vehicles' function, what it answers by that]
const PLACED := {"PositionOf": ["PoseOf", "hung"], "GlobalRotationOf": ["PoseOf", "turned"], "GlobalBasisOf": ["PoseOf", "turned * v"],
	"WithinOf": ["PoseOf", "Math.Inverse(turned) * (p - hung)"], "LocalPositionOf": ["PoseOnCar", "hung"],
	"RotationOf": ["PoseOnCar", "turned"], "BasisOf": ["PoseOnCar", "turned * v"]}


static func placed(helper: String) -> String:
	var says: String = PLACED[helper][1]
	return "        if (Vehicles.%s(world, e, out %s, out %s)) return %s;\n" % [PLACED[helper][0], "var hung" if "hung" in says else "_",
		"var turned" if "turned" in says else "_", says]
