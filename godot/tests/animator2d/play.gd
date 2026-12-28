## A 2D rig in the match (puncher.tscn): bodies on its bones, one that is a bone, and one carried by a node code moves on a
## bone are where the pose has them, in the match and on the screen, and simulated code reads that tick's pose. One of the
## main scene's and one code makes, turned; half the rig is under a bone that's flipped across. A limb code turns after the animation takes the
## body on it along, each tick anew, and a node code slides along its bone stays there.
extends SceneTree

var last_tick := -1
var shown := 0   # frames the arm was seen on its way
var worst := 0.0   # how far the blade was ever drawn from the barrel it's on


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func of(node: Node, name: String) -> Variant:
	return node.get(name) if name in node else node.get(name.capitalize())


func body_of(runner: PurrRunner, node: Node) -> Dictionary:
	for row: Dictionary in runner.packet.entities:
		if runner._node_of(row) == node:
			return row.components.get("Box2D.Body", {})
	return {}


func fail(said: String) -> void:
	printerr("FAIL: " + said)
	quit(1)


# "" where everything of a puncher is where its animation's last frame has it
func ended(runner: PurrRunner, puncher: Node2D) -> String:
	var base := puncher.global_transform
	var arm := base * Transform2D(0.0, Vector2(-1, 1), 0.0, Vector2(0, -10)) * Transform2D(PI / 2, Vector2(20, 0))
	var leg := base * Transform2D(0.8, Vector2(10, 0))
	var wants := {"Rig/Leg/Foot": leg * Transform2D(0.0, Vector2(30, 0)), "Rig/Leg/Sight/Lens": leg * Transform2D(0.0, Vector2(15, 5)),
		"Rig/Hip/Arm/Fist": arm * Transform2D(0.5, Vector2(30, 0)), "Rig/Hip/Arm/Muzzle/Barrel/Blade": arm * Transform2D(0.0, Vector2(55, 0)),
		"Shield": base * Transform2D(0.0, Vector2(-60, 0))}
	for path: String in wants:
		var node := puncher.get_node(path) as Node2D
		var want: Transform2D = wants[path]
		if node.global_position.distance_to(want.origin) > 0.05 or absf(angle_difference(node.global_rotation, want.get_rotation())) > 0.001:
			return "%s is drawn at %s turned %f, and its bone has it at %s turned %f" % [path, node.global_position, node.global_rotation, want.origin, want.get_rotation()]
		var body := body_of(runner, node)
		if not body.is_empty() and (body.position.distance_to(want.origin) > 0.05 or absf(angle_difference(body.angle, want.get_rotation())) > 0.001):
			return "the match has %s at %s turned %f, and its bone has it at %s turned %f" % [path, body.position, body.angle, want.origin, want.get_rotation()]
		if body.is_empty() and path != "Shield":
			return "the match has no body for %s" % path
	var out := arm * Vector2(40, 0)
	if of(puncher, "reached").distance_to(out) > 0.05 or absf(angle_difference(of(puncher, "facing"), arm.get_rotation())) > 0.001:
		return "the match read the muzzle at %s turned %f, and it's at %s turned %f" % [of(puncher, "reached"), of(puncher, "facing"), out, arm.get_rotation()]
	var point := puncher.get_node("Rig/Hip/Arm/Point") as Node2D
	if of(puncher, "pointed").distance_to(out) > 0.05 or point.global_position.distance_to(out) > 0.05:
		return "the match read the marker with no script at %s, drawn at %s, and it's at %s" % [of(puncher, "pointed"), point.global_position, out]
	if of(puncher, "topped").distance_to(base * Vector2(0, -80)) > 0.05 or not (puncher.get_node("Hat") as Node2D).scale.is_equal_approx(Vector2(2, 3)):
		return "the match read the hat at %s, drawn at a scale of %s" % [of(puncher, "topped"), (puncher.get_node("Hat") as Node2D).scale]
	if of(puncher, "stood").distance_to(leg * Vector2(30, 0)) > 0.05:
		return "the match had the foot at %s as it turned the leg, and it's at %s" % [of(puncher, "stood"), leg * Vector2(30, 0)]
	return ""


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if not current_scene or not runner or not runner.packet:
		return false
	var punchers := current_scene.get_children().filter(func(n: Node) -> bool: return n.has_node("Rig/Hip/Arm"))
	for puncher: Node2D in punchers:
		var arm := puncher.get_node("Rig/Hip/Arm") as Node2D
		if arm.rotation > 0.1 and arm.rotation < 1.5:
			shown += 1
			worst = maxf(worst, (arm.get_node("Muzzle/Barrel/Blade") as Node2D).position.distance_to(Vector2(5, 0)))
	if runner.packet.tick < 110 or runner.packet.tick <= last_tick:
		return false
	last_tick = runner.packet.tick
	if punchers.size() != 2:
		fail("two punchers were to be there, and %d are" % punchers.size())
		return false
	var why := ""
	for puncher: Node2D in punchers:
		var astray: float = of(puncher, "astray")
		if astray > 0.05:
			fail("%s read its muzzle up to %f from the tick's pose" % [puncher.name, astray])
			return false
		why = ended(runner, puncher)
		if why != "":
			why = "%s: %s" % [puncher.name, why]
			break
	if why != "":
		if runner.packet.tick > 150:
			fail(why)
	elif shown < 3 or worst > 0.3:
		fail("the arm was seen on its way %d times, the blade up to %f from its barrel" % [shown, worst])
	else:
		print("passed: 2D bodies and nodes on bones, in the scene and in one code makes (%d frames, the blade within %f)" % [shown, worst])
		quit(0)
	return false
