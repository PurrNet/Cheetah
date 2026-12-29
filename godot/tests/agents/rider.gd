class_name RigRider
extends SimulatedIdentity

# Test-only: walks a raft's ground

@export var raft: SimulatedAnimatableBody3D   # Not RigRaft, which names this one: Godot 4.5 crashes as it unloads the two

var arrivals := 0
var off := 0.0   # the furthest it was from the deck's height


func ahead() -> Vector3:
	return raft.position + Vector3(3, 0.5, 3 if arrivals % 2 == 0 else -3)
