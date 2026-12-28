class_name RootWalker
extends SimulatedCharacterBody3D

# Test-only: a character its animation walks, 4 m in rig.tscn's clip, the way it faces

@onready var anim: PurrAnimator = $PurrAnimator
@export var muzzle: SimulatedIdentity   # half a meter in front of the bone Tip
var walking := false
var aimed := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	walking = anim.get_current_state_info(0).is_name("Walk")
	if muzzle != null:
		aimed = muzzle.global_position
