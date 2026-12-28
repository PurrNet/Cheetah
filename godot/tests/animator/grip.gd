class_name Grip
extends SimulatedIdentity

# Test-only: a plain node on a bone, by a BoneAttachment3D, which reads its own place, and may slide a meter along its x
@export var slides := false
var slid := 0
var seen := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _look)


func _look(_delta: float) -> void:
	if slides and slid < 10:
		slid += 1
		position += quaternion * Vector3(0.1, 0, 0)   # the bone's own x, wherever the pose has turned it
	seen = global_position
