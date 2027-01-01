class_name SpacedFigure
extends SimulatedIdentity

# A figure of the scene that make.gd makes: its blend spaces' parameters go to where they're told, or jump there, its state
# Move is left and played again, by cuts and blends, and a condition is on now and then
const AIMS := [0.0, 2.0, 0.5, 1.5, 1.0, 2.0, 0.25, 1.75, 0.0, 1.0]

@onready var anim: PurrAnimator = $PurrAnimator
@export var ends := false   # It leaves Move by itself
var ticks := 0
var x := 0.0
var y := 0.0
var again := false


# In a tick, from what it was (play.gd asks too, as a field is drawn between two ticks)
static func x_at(tick: int, was: float) -> float:
	var leg := tick / 45
	var aim: float = AIMS[leg % AIMS.size()]
	return aim if leg % 3 == 2 else move_toward(was, aim, 0.03125)


static func y_at(tick: int, was: float) -> float:
	return move_toward(was, 0.97 if tick / 70 % 2 == 0 else 0.11, 0.0131)


#@simulate
func _go(_delta: float) -> void:
	ticks += 1
	x = x_at(ticks, x)
	y = y_at(ticks, y)
	again = ends and ticks % 130 == 0
	anim.set_float("x", x)
	anim.set_float("y", y)
	anim.set_bool("again", again)
	if ends:
		return
	var part := ticks % 400
	if part == 150:
		anim.play("Rest")
	elif part == 170:
		anim.play("Move")
	elif part == 290:
		anim.cross_fade_in_fixed_time("Rest", 0.2)
	elif part == 330:
		anim.cross_fade_in_fixed_time("Move", 0.2)
