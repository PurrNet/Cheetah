class_name Poser
extends SimulatedIdentity

# A figure of rig.tscn, whose animator goes to the state it's told ten ticks later, which the machine that says so then has
# in the tick it plays. A fade of 0 is a cut
@onready var anim: PurrAnimator = $PurrAnimator
var told := 0
var soon := 0
var state := ""
var fade := 0.0


#@command @sender
func go(_sender: int, to: String, over: float) -> void:
	state = to
	fade = over
	soon = 10


#@simulate
func _later(_delta: float) -> void:
	if soon == 0:
		return
	soon -= 1
	if soon > 0:
		return
	told += 1
	if fade > 0:
		anim.cross_fade_in_fixed_time(state, fade)
	else:
		anim.play(state)
