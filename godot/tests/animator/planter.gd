class_name Planter
extends SimulatedCharacterBody3D

# Test-only: a character that walks a meter and keeps a foot where it was, its bones named by whoever drew it (ik.gd)

@onready var anim: PurrAnimator = $PurrAnimator
@export var sole: Node3D   # the BoneAttachment3D of its foot.L
var walked := 0
var planted := Vector3(-10.0, 0.3, 10.1)
var felt := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _plant)
	Simulated.on(tick, _feel).after(_plant)


func _plant(_delta: float) -> void:
	walked += 1
	velocity = Vector3(0.3, 0.0, 0.0) if walked <= 60 else Vector3.ZERO
	move_and_slide()
	anim.set_ik_position("foot.L", planted)
	anim.set_ik_position_weight("foot.L", 1.0)
	anim.set_look_at_head("skull")
	anim.set_look_at_position(global_position + Vector3(5.0, 1.7, 0.0))
	anim.set_look_at_weight(1.0)


func _feel(_delta: float) -> void:
	if sole != null:
		felt = sole.global_position
