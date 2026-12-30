## Godot's joints as Box3D's and Box2D's, for a GDScript game's scenes (PurrLower) and a C# game's (PurrBuildCSharp):
## what a joint the match can't hold says is said in both (PGD0075, PGD0076).
##
## A Joint3D is an entity with Box3D.Joint and the joint of its kind, its frame in each body's (Godot's hinge turns about
## its z and its slider moves along its x, as Box3D's revolute and prismatic joints do). A Joint2D is Box2D's: a
## PinJoint2D a revolute joint where the pin is, a GrooveJoint2D a wheel joint (the groove along the joint's own y, from
## its place, as long as its Length; Body B's anchor Initial Offset along it; B turns freely), a DampedSpringJoint2D a
## distance joint with a spring (from the joint's place on A to Length along its y on B, at its Rest Length). A joint to
## the world (a node left empty) is to a static body of its own where the joint is. Each frame is the joint's place and
## turn taken into its body's, so the joint's angle is 0 where the scene has the bodies.
@tool
class_name PurrLowerJoints
extends RefCounted

const KINDS_3D := {"Pin": "SphericalJoint", "Hinge": "RevoluteJoint", "Slider": "PrismaticJoint", "ConeTwist": "SphericalJoint",
	"Generic6DOF": "", "Weld": "WeldJoint"}
const KINDS_2D := {"Pin": "RevoluteJoint", "Groove": "WheelJoint", "DampedSpring": "DistanceJoint"}

# Turns that put a joint's own x, y or z on its frame's z (Box3D's revolute and spherical axis), and on its x (the
# prismatic's)
const AXIS_TO_Z := [Quaternion(Vector3.UP, PI / 2.0), Quaternion(Vector3.RIGHT, -PI / 2.0), Quaternion.IDENTITY]
const AXIS_TO_X := [Quaternion.IDENTITY, Quaternion(Vector3.BACK, PI / 2.0), Quaternion(Vector3.UP, -PI / 2.0)]


## The lines that spawn the joint `j` ({path, joint}, as PurrBuild._joint and PurrBuild2D._joint read it), each a whole
## statement; [] for one that joins nothing, and for one `lower` (a PurrLower, which writes the numbers) said an error of.
## `bodies`: the variable each body is spawned in and what it is, by its path, {name, node: {position and rotation, or in
## 2D position and angle, body}}. `root`: the variable of the root of the scene code makes
## that the joint is in, "" in a scene of the game's own. There the lines have `position` and `rotation`, where the root
## was put, and in 2D its axes `across` and `down`, and what they spawn goes with the root. `over`: the variable of the node
## the joint goes with instead (PurrLowerScene), "" for none.
static func lines(lower, j: Dictionary, bodies: Dictionary, root := "", over := "") -> PackedStringArray:
	var d: Dictionary = j.joint
	var flat: bool = d.get("flat", false)
	var kinds := KINDS_2D if flat else KINDS_3D
	if not kinds.has(d.kind):
		lower._error(0, 0, "PGD0075", "%s is a %s, which isn't supported. Use a %s." % [j.path, d.kind,
			"PinJoint2D, GrooveJoint2D or DampedSpringJoint2D" if flat else "PinJoint3D, HingeJoint3D, SliderJoint3D, ConeTwistJoint3D or Generic6DOFJoint3D"])
		return []
	if d.kind == "Slider" and d.turn_lower < d.turn_upper:
		lower._error(0, 0, "PGD0075", "Set both angular limits on slider %s to 0. Found lower %s and upper %s." % [j.path, rad_to_deg(d.turn_lower), rad_to_deg(d.turn_upper)])
		return []
	var ends := []
	for end: String in [d.a, d.b]:
		if end != "" and not bodies.has(end):
			lower._error(0, 0, "PGD0076", "%s cannot join %s. Set Node A and Node B to physics bodies in this scene." % [j.path, end.trim_prefix("?")])
			return []
		ends.append(bodies.get(end, {}))
	if ends[0].is_empty() and ends[1].is_empty():
		return []
	return _lines_2d(lower, j, ends, root, over) if flat else _lines_3d(lower, j, ends, root, over)


# Godot's 3D angles about an axis are B's to A the other way round from Box3D's: a limit, a motor and a spring's rest turn
# over. Its distances are Box3D's, and so are its 2D angles.
static func _lines_3d(lower, j: Dictionary, ends: Array, root: String, over: String) -> PackedStringArray:
	var d: Dictionary = j.joint
	var at: Vector3 = d.position
	var turn: Quaternion = d.rotation
	var kind: String = KINDS_3D[d.kind]
	var settings := PackedStringArray()
	var beside := []   # the drive of a spring, and what breaks it
	match d.kind:
		"Hinge":
			if d.limit:
				if _crossed(lower, j, "limit", d.lower, d.upper):
					return []
				settings.append("enableLimit = true, lowerAngle = %s, upperAngle = %s" % [lower._float(-d.upper), lower._float(-d.lower)])
			if d.motor:
				settings.append("enableMotor = true, motorSpeed = %s, maxMotorTorque = %s" % [lower._float(-d.speed), lower._float(d.torque)])
		"Slider":
			if d.lower < d.upper:
				settings.append("enableLimit = true, lowerTranslation = %s, upperTranslation = %s" % [lower._float(d.lower), lower._float(d.upper)])
		"ConeTwist":
			# Godot's twist axis is the joint's x, Box3D's cone and twist are about the frames' z: the frames turn x onto z
			turn = turn * AXIS_TO_Z[0]
			settings.append("enableConeLimit = true, coneAngle = %s" % lower._float(d.swing))
			if d.twist < PI:
				settings.append("enableTwistLimit = true, lowerTwistAngle = %s, upperTwistAngle = %s" % [lower._float(-d.twist), lower._float(d.twist)])
		"Generic6DOF":
			var six := _six_dof(lower, j, ends)
			if six.is_empty():
				return []
			kind = six[0]
			turn = turn * six[1]
			settings = six[2]
			beside = six[3]
	var out := PackedStringArray()
	var names := []
	var frames := []
	for k in 2:
		var e: Dictionary = ends[k]
		if e.is_empty():
			names.append(_world(j, out, "Box3D", lower._float3(at) if root == "" else "position + rotation * %s, rotation = rotation" % lower._float3(at), root))
			frames.append("anchor%s = float3(0.0, 0.0, 0.0), rotation%s = %s" % ["AB"[k], "AB"[k], lower._quat(turn)])
			continue
		var back: Quaternion = (e.node.rotation as Quaternion).inverse()
		names.append(e.name)
		frames.append("anchor%s = %s, rotation%s = %s" % ["AB"[k], lower._float3(back * (at - (e.node.position as Vector3))), "AB"[k], lower._quat(back * turn)])
	var breaks := PackedStringArray()
	for most in [["break_force", "breakForce"], ["break_torque", "breakTorque"]]:
		if float(d.get(most[0], 0.0)) > 0.0:
			breaks.append("%s = %s" % [most[1], lower._float(float(d[most[0]]))])
	if not breaks.is_empty():
		beside.append("Box3D.Measured { %s }" % ", ".join(breaks))
	_joint(j, out, "Box3D", names, frames, kind, settings, beside, root, over)
	return out


# Whether a limit that's on is crossed, said: Godot limits nothing by one in 3D, and Box puts the two in order
static func _crossed(lower, j: Dictionary, what: String, least: float, most: float, angle := true) -> bool:
	if least <= most:
		return false
	var shown := func(v: float) -> String: return String.num(rad_to_deg(v) if angle else v, 2)
	lower._error(0, 0, "PGD0075", "%s's lower %s, %s, is above its upper limit, %s. Swap the two, or turn the limit off to leave it free." % [
		j.path, what, shown.call(least), shown.call(most)])
	return true


static func _lines_2d(lower, j: Dictionary, ends: Array, root: String, over: String) -> PackedStringArray:
	var d: Dictionary = j.joint
	var at: Vector2 = d.position
	var down: Vector2 = d.down
	var turn: float = d.angle
	var anchors := [at, at]   # where on A and on B, in the scene
	var settings := PackedStringArray()
	match d.kind:
		"Pin":
			if d.limit:
				if _crossed(lower, j, "limit", d.lower, d.upper):
					return []
				settings.append("enableLimit = true, lowerAngle = %s, upperAngle = %s" % [lower._float(d.lower), lower._float(d.upper)])
			if d.motor:
				# Godot's pin motor has no greatest torque; the match's is one no body here reaches
				settings.append("enableMotor = true, motorSpeed = %s, maxMotorTorque = 1e12" % lower._float(d.speed))
		"Groove":
			# Box2D's wheel moves along its frame's x: the frame turned so x is the joint's y
			turn = down.angle()
			anchors[1] = at + down * float(d.offset)
			settings.append("enableSpring = false, enableLimit = true, lowerTranslation = 0.0, upperTranslation = %s" % lower._float(d.length))
		"DampedSpring":
			anchors[1] = at + down * float(d.length)
			var rest: float = d.rest if d.rest > 0.0 else d.length
			var mass := _mass(ends)
			if mass <= 0.0 or d.stiffness <= 0.0:
				lower._error(0, 0, "PGD0075", "%s needs a RigidBody2D and spring stiffness above zero." % j.path)
				return []
			settings.append("length = %s, enableSpring = true, hertz = %s, dampingRatio = %s" % [lower._float(rest),
				lower._float(sqrt(d.stiffness / mass) / TAU), lower._float(d.damping / (2.0 * sqrt(d.stiffness * mass)))])
	var out := PackedStringArray()
	var names := []
	var frames := []
	for k in 2:
		var e: Dictionary = ends[k]
		var p: Vector2 = anchors[k]
		if e.is_empty():
			names.append(_world(j, out, "Box2D", lower._float2(p) if root == "" else PurrLowerScene.under_2d(lower, p) + ", angle = rotation", root))
			frames.append("anchor%s = float2(0.0, 0.0), angle%s = %s" % ["AB"[k], "AB"[k], lower._float(turn)])
			continue
		var place: Vector2 = e.node.position
		var angle: float = e.node.get("angle", 0.0)
		names.append(e.name)
		frames.append("anchor%s = %s, angle%s = %s" % ["AB"[k], lower._float2((p - place).rotated(-angle)), "AB"[k], lower._float(wrapf(turn - angle, -PI, PI))])
	_joint(j, out, "Box2D", names, frames, KINDS_2D[d.kind], settings, [], root, over)
	return out


# The static body a joint to the world joins, spawned in the last of `out`: its variable
static func _world(j: Dictionary, out: PackedStringArray, box: String, place: String, root: String) -> String:
	var name := "world_" + _named(j)
	out.append("var %s = Spawn(%s.Body { type = %s.BodyType.Static, position = %s }%s); // %s's world" % [name, box, box, place, _part(root), j.path])
	return name


static func _joint(j: Dictionary, out: PackedStringArray, box: String, names: Array, frames: Array, kind: String, settings: PackedStringArray, more: Array, root: String, over: String) -> void:
	var parts := ["%s.Joint { a = %s, b = %s, %s, %s%s }" % [box, names[0], names[1], frames[0], frames[1], ", collideConnected = true" if j.joint.collide else ""],
		"%s.%s" % [box, kind] if settings.is_empty() else "%s.%s { %s }" % [box, kind, ", ".join(settings)]] + more
	if over == "":
		out.append("Spawn(%s%s); // %s" % [", ".join(parts), _part(root), j.path])
		return
	out.append("var joint_%s = Spawn(%s); // %s" % [_named(j), ", ".join(parts), j.path])
	out.append("joint_%s.SetParent(%s, false); // it goes with the node it's under" % [_named(j), over])


static func _named(j: Dictionary) -> String:
	return str(j.path).validate_node_name().replace("/", "_")


static func _part(root: String) -> String:
	return "" if root == "" else ", GodotPart { root = %s, node = -1, holder = %s }" % [root, root]


# A Generic6DOFJoint3D as the Box3D joint its free axes make: [kind, the frame's turn, settings, the components beside
# it], or [] (said).
# None free: Weld; one turning: Revolute about it; one moving: Prismatic along it; all three turning, unlimited:
# Spherical. An axis is held where its limit is on with lower and upper the same (Godot's first values); a spring, a motor and a
# limit of the free axis are the joint's. A spring is the package's drive beside the joint (Box3D.JointDrive), of the
# spring's stiffness and damping as they are.
static func _six_dof(lower, j: Dictionary, ends: Array) -> Array:
	var d: Dictionary = j.joint
	var moving := []
	var turning := []
	for axis in 3:
		for way in [["linear", moving], ["angular", turning]]:
			var a: Dictionary = d[way[0]][axis]
			if a.limit and _crossed(lower, j, "%s limit on %s" % [way[0], "xyz"[axis]], a.lower, a.upper, way[0] == "angular"):
				return []
			if not (a.limit and a.lower == a.upper):
				way[1].append(axis)
	var settings := PackedStringArray()
	if moving.is_empty() and turning.is_empty():
		return ["WeldJoint", Quaternion.IDENTITY, settings, []]
	if moving.is_empty() and turning.size() == 3:
		for axis in 3:
			var a: Dictionary = d.angular[axis]
			if a.limit or a.spring or a.motor:
				lower._error(0, 0, "PGD0075", "Remove the limit, spring or motor on %s axis %s. Use a ConeTwistJoint3D for angular limits." % [j.path, "xyz"[axis]])
				return []
		return ["SphericalJoint", Quaternion.IDENTITY, settings, []]
	var lin := turning.is_empty() and moving.size() == 1
	if not (lin or (moving.is_empty() and turning.size() == 1)):
		lower._error(0, 0, "PGD0075", "%s moves on %s and turns on %s. Lock extra axes to make a weld, hinge, slider or ball joint." % [j.path, _axes(moving), _axes(turning)])
		return []
	var axis: int = moving[0] if lin else turning[0]
	var a: Dictionary = d.linear[axis] if lin else d.angular[axis]
	if a.limit:
		settings.append(("enableLimit = true, lowerTranslation = %s, upperTranslation = %s" if lin else "enableLimit = true, lowerAngle = %s, upperAngle = %s") % [lower._float(a.lower if lin else -a.upper), lower._float(a.upper if lin else -a.lower)])
	var drive := []
	if a.spring and a.stiffness > 0.0:
		if not ends.any(func(e: Dictionary) -> bool: return e.get("node", {}).get("body", {}).get("type", "") == "Dynamic"):
			lower._error(0, 0, "PGD0075", "%s has a spring but joins no moving body. Connect it to a RigidBody3D." % j.path)
			return []
		settings.append("%s = %s" % ["targetTranslation" if lin else "targetAngle", lower._float(a.rest if lin else -a.rest)])
		drive.append("Box3D.JointDrive { stiffness = %s, damping = %s }" % [lower._float(a.stiffness), lower._float(a.damping)])
	if a.motor:
		settings.append("enableMotor = true, motorSpeed = %s, %s = %s" % [lower._float(a.speed if lin else -a.speed), "maxMotorForce" if lin else "maxMotorTorque", lower._float(a.force)])
	return ["PrismaticJoint" if lin else "RevoluteJoint", (AXIS_TO_X if lin else AXIS_TO_Z)[axis], settings, drive]


static func _axes(list: Array) -> String:
	if list.is_empty():
		return "none"
	return ", ".join(list.map(func(i): return "xyz"[i]))


# The mass a 2D joint's spring moves, of the bodies it joins that can move: the one's, or both's reduced; 0 where neither
# moves
static func _mass(ends: Array) -> float:
	var each := ends.filter(func(e: Dictionary) -> bool: return not e.is_empty() and e.node.get("body", {}).get("type", "") == "Dynamic").map(
		func(e: Dictionary) -> float: return e.node.body.get("mass", 1.0))
	if each.is_empty():
		return 0.0
	return each[0] if each.size() == 1 else each[0] * each[1] / (each[0] + each[1])
