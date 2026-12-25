class_name RootWalker
extends SimulatedCharacterBody3D

# Test-only: a character its animation walks, 4 m in rig.tscn's clip, the way it faces

@onready var anim: PurrAnimator = $PurrAnimator
var walking := false


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	walking = anim.get_current_state_info(0).is_name("Walk")
