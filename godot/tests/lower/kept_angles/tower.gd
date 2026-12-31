class_name Tower
extends SimulatedSystem

# A system's


#@simulate
static func lean(raft: Raft, delta: float) -> void:
	raft.rotation.z -= delta * 0.5
	raft.quaternion = Quaternion.IDENTITY
