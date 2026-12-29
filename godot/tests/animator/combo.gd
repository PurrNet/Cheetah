class_name Combo
extends SimulatedIdentity

# Goes from state to state by its AnimationTree alone, for switches.gd: when it came to each, and when its key was met
signal hit

@onready var anim: PurrAnimator = $PurrAnimator
var ticks := 0
var state := -1
var entered: Array[int] = []
var hits: Array[int] = []


#@simulate @after(Stages.ANIMATION)
func _look(_delta: float) -> void:
	ticks += 1
	var now := anim.get_next_state_info(0) if anim.is_in_transition(0) else anim.get_current_state_info(0)
	var at := -1
	if now.is_name("Idle"):
		at = 0
	elif now.is_name("Jab"):
		at = 1
	elif now.is_name("Spin"):
		at = 2
	elif now.is_name("Sway"):
		at = 3
	elif now.is_name("Pass"):
		at = 4
	elif now.is_name("Rest"):
		at = 5
	if at >= 0 and at != state:
		state = at
		entered.append(ticks)


#@on(hit)
func _on_hit() -> void:
	hits.append(ticks)
