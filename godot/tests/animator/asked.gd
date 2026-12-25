class_name Asked
extends SimulatedIdentity

# What ask.gd asks this machine's animator of: walked for thirty ticks at a speed, then run after a blend of thirty more
@onready var anim: PurrAnimator = $PurrAnimator
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	anim.speed = 0.5
	anim.set_float("Speed", 2.5)
	if ticks == 30:
		anim.cross_fade_in_fixed_time("Run", 0.5)
