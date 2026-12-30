class_name RigTruck
extends SimulatedIdentity

# Test-only: drives on without looking, and says how fast to those who avoid it

@export var speed: Vector3

@onready var keep_out: NavigationObstacle3D = $KeepOut

var trail: Array[Vector3] = []


#@simulate
func _drive(delta: float) -> void:
	keep_out.velocity = speed
	position += speed * delta
	trail.append(position)
