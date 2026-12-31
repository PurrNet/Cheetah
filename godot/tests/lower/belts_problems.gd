class_name Belted
extends SimulatedAnimatableBody3D

@export var next: Belted
@export var ground: StaticBody3D
@export var _mine: StaticBody3D


#@simulate
func _step(_delta: float) -> void:
	constant_linear_velocity.x = 2


func _process(_delta: float) -> void:
	print(constant_linear_velocity)
	print(next.constant_linear_velocity)
	print(ground.constant_linear_velocity)
	print(_mine.constant_linear_velocity)
	next.constant_linear_velocity = Vector3.ZERO
	constant_angular_velocity = Vector3.ZERO
	ground.constant_angular_velocity.y = 2
	_mine.constant_angular_velocity.y = 2
