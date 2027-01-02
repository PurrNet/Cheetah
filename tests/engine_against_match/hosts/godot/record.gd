## What the trace has of a scene after a tick: read off its nodes, in the engine's run and in the match's alike
extends RefCounted


static func start(scenario: Dictionary) -> Dictionary:
	var trace := {}
	for value: String in scenario.reads:
		trace[value] = []
	return trace


static func tick(scene: Node, scenario: Dictionary, trace: Dictionary) -> void:
	for value: String in scenario.reads:
		var from: Array = scenario.reads[value]
		var node := scene.get_node_or_null(NodePath(from[0]))
		if node == null:   # (code may have put it under another)
			node = scene.find_child((from[0] as String).get_file(), true, false)
		trace[value].append(_plain(_bone(node, from[2], from[1]) if from.size() > 2 else _read(node, from[1])))


static func _read(node: Node, what: String) -> Variant:
	if node == null:
		return "gone"
	match what:
		"place": return node.global_position
		"turn": return node.global_basis.orthonormalized().get_rotation_quaternion() if node is Node3D else node.global_rotation_degrees
		"size": return node.global_basis.get_scale() if node is Node3D else node.global_scale
	return node.get(what)


static func _bone(node: Node, bone: String, what: String) -> Variant:
	var skeleton := node as Skeleton3D
	var at := skeleton.find_bone(bone)
	match what:
		"place": return skeleton.get_bone_pose_position(at)
		"turn": return skeleton.get_bone_pose_rotation(at)
	return skeleton.get_bone_pose_scale(at)


static func _plain(value: Variant) -> Variant:
	match typeof(value):
		TYPE_VECTOR2: return [value.x, value.y]
		TYPE_VECTOR3: return [value.x, value.y, value.z]
		TYPE_COLOR: return [value.r, value.g, value.b]
		TYPE_QUATERNION: return [value.x, value.y, value.z, value.w]
		TYPE_BOOL, TYPE_INT, TYPE_FLOAT, TYPE_STRING: return value
		TYPE_STRING_NAME: return String(value)
	return null


static func write(path: String, what: Variant) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(JSON.stringify(what))
	f.close()
