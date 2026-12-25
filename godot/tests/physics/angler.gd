class_name Angler
extends SimulatedIdentity

# Test-only: purr_godot_physics sets this node's angles each way in the match's first ticks, and play_physics.gd does the
# same to a Node3D of Godot's, for the two to be compared.

@export var partner: Angler
@export var hooked := false   # Under the other one, and turned in the world

var ticks := 0
var seen := Vector3.ZERO
var degrees := Vector3.ZERO
var hooked_seen := Vector3.ZERO
var axes: Array[Vector3] = []   # What each of `basis`, `transform` and their like gave
var turned := Quaternion.IDENTITY


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if not hooked:
		if ticks <= 5:
			rotation.x += 0.2
			self.rotation.y += 0.5
			rotation.z -= 0.1
			rotation += Vector3(0.01, 0.0, 0.02)
		if ticks == 6:
			seen = rotation
			degrees = rotation_degrees
			rotation = Vector3(0.4, -2.0, 1.2)
			rotation_degrees.y = 30.0
		if ticks == 12:
			hooked_seen = partner.global_rotation
			partner.global_rotation = Vector3(0.3, 0.7, 0.1)
	if hooked and ticks == 10:
		global_rotation = Vector3(0.2, 1.1, -0.4)
		global_rotation_degrees.y += 10.0
		seen = global_rotation
		axes = [-global_transform.basis.z, global_basis * Vector3(1, 2, 3), global_transform * Vector3(1, 2, 3), transform.basis * Vector3(1, 2, 3), -basis.z]
		turned = global_basis.get_rotation_quaternion()
		axes.append(partner.global_transform.basis.x)
		axes.append(partner.transform.basis * Vector3(1, 2, 3))
		axes.append(partner.global_transform * Vector3(1, 2, 3))
		partner.rotation.x += 0.1
		partner.global_rotation.y += 0.2
		partner.rotation_degrees += Vector3(0.0, 0.0, 5.0)
		degrees = partner.rotation_degrees
