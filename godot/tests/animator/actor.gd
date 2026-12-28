class_name PoseProbe
extends SimulatedIdentity

@onready var anim: PurrAnimator = $PurrAnimator
@export var grip: SimulatedIdentity   # on the bone Root, which goes from 2 to 6 along x
var playing := false
var reached := Vector3.ZERO
var meant := 0.0   # where this tick's pose has it
var astray := 0.0   # ...and how far from there it was ever read


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(tick, _reach)
	Simulated.on(tick, _judge).after(_reach)


func _step(_delta: float) -> void:
	playing = anim.get_current_state_info(0).is_name("Reach")


# It says nothing of the animator: it's after the animator's step by what it reads
func _reach(_delta: float) -> void:
	if grip != null:   # (the crowd's actors have none: pose_cost.gd)
		reached = grip.global_position


func _judge(_delta: float) -> void:
	meant = 2.0 + 4.0 * minf(anim.get_current_state_info(0).normalized_time, 1.0)
	astray = maxf(astray, absf(reached.x - meant))
