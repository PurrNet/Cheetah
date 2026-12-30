class_name Rules
extends SimulatedSystem


#@simulate
static func _step(_delta: float) -> void:
	for spikes: Spikes in Simulated.find_all(Spikes):
		var foe := foe_of(spikes.watched)
		if foe:
			spikes.seen += 1


static func foe_of(node: Node3D) -> Enemy:
	return node as Enemy
