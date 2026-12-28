class_name Grip
extends SimulatedIdentity

# Test-only: a plain node on a bone, by a BoneAttachment3D, which reads its own place
var seen := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _look)


func _look(_delta: float) -> void:
	seen = global_position
