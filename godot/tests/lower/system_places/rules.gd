class_name Rules
extends SimulatedSystem


#@simulate
static func _step(_delta: float) -> void:
	for balloon: Balloon in Simulated.find_all(Balloon):
		lift(balloon)


# A system's function is of no node: it moves the one it's given
static func lift(node: Balloon) -> void:
	node.global_position = node.global_position + Vector3.UP
	node.rotation = Vector3(0, 1, 0)
	node.up += 1
	Simulated.view(func(): print(node.up))
