class_name Reacher
extends SimulatedIdentity

# Test-only: a hand that reaches for a place in the world and a head that looks at one, for a second (ik.gd). Its model is
# turned, moved and half the size under a node that's turned and twice the size, and its bones have Godot's humanoid names

const FOR := 60

@onready var anim: PurrAnimator = $PurrAnimator
@export var palm: Node3D   # the BoneAttachment3D of its RightHand
var goal := Vector3(-9.5, 2.7, 0.0)
var elbow := Vector3(-9.6, 5.0, -0.1)
var grip := Quaternion(0.5, 0.5, 0.5, 0.5)
var sight := Vector3(-7.0, 4.0, 3.0)
var ticks := 0
var felt := Vector3.ZERO   # where the match has the hand, in the tick its goal is set
var after := Vector3.ZERO   # ...and once no goal is


func _ready() -> void:
	Simulated.on(tick, _aim)
	Simulated.on(tick, _feel).after(_aim)


func _aim(_delta: float) -> void:
	ticks += 1
	if ticks > FOR:
		return
	anim.set_ik_position("RightHand", goal)
	anim.set_ik_position_weight("RightHand", 1.0)
	anim.set_ik_rotation("RightHand", grip)
	anim.set_ik_rotation_weight("RightHand", 1.0)
	anim.set_ik_hint_position("RightHand", elbow)
	anim.set_ik_hint_position_weight("RightHand", 1.0)
	anim.set_look_at_position(sight)
	anim.set_look_at_weight(1.0, 0.0, 1.0, 0.0, 0.0)


func _feel(_delta: float) -> void:
	if palm == null:
		return
	if ticks <= FOR:
		felt = palm.global_position
	else:
		after = palm.global_position
