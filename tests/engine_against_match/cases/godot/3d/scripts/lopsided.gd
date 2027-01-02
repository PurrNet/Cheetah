class_name Lopsided
extends SimulatedRigidBody3D

# A body whose weight isn't about its middle, given a speed and a spin in its first tick. At tick 20 its shapes change, and at
# 40 they're as they were: 1 one is disabled, 2 its own is elsewhere, 3 its own is another, larger one

@export var push := Vector3.ZERO
@export var turn := Vector3.ZERO
@export var how := 0
var ticks := 0
var goes := Vector3.ZERO
var turns := Vector3.ZERO
@onready var part: CollisionShape3D = $Shape1
@onready var shape: CollisionShape3D = $Shape0
@onready var large: CollisionShape3D = $Shape2


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 1:
		linear_velocity = push
		angular_velocity = turn
	if ticks == 20 or ticks == 40:
		var back := ticks == 40
		if how == 1:
			part.disabled = not back
		elif how == 2:
			shape.position = Vector3.ZERO if back else Vector3(-1, 0, 0)
		elif how == 3:
			shape.disabled = not back
			large.disabled = back
	goes = linear_velocity
	turns = angular_velocity
