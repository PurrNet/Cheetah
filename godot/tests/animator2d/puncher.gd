class_name Puncher2D
extends SimulatedIdentity2D

# Test-only: a 2D rig, half of it a Skeleton2D that's flipped across, whose match reads where its bones are

@onready var anim: PurrAnimator = $PurrAnimator
@export var muzzle: Tip2D   # held on the bone Arm
@export var hat: Tip2D   # a bone itself: a Node2D the animation moves
@export var point: Marker2D   # with no script, where the muzzle is
var pointed := Vector2.ZERO
var ticks := 0
var meant := Vector2.ZERO   # where this tick's pose has the muzzle
var reached := Vector2.ZERO
var facing := 0.0
var topped := Vector2.ZERO
var astray := 0.0   # how far from where it's meant to be it was ever read


func _ready() -> void:
	Simulated.on(tick, _reach)
	Simulated.on(tick, _judge).after(_reach)


# It says nothing of the animator: it's after the animator's step by what it reads
func _reach(_delta: float) -> void:
	reached = muzzle.global_position
	facing = muzzle.global_rotation
	topped = hat.global_position
	pointed = point.global_position


func _judge(_delta: float) -> void:
	ticks += 1
	var turn := minf(anim.get_current_state_info(0).normalized_time, 1.0) * PI / 2
	meant = global_position + Vector2(-20.0 - 40.0 * cos(turn), 40.0 * sin(turn) - 10.0).rotated(global_rotation)
	astray = maxf(astray, reached.distance_to(meant))
