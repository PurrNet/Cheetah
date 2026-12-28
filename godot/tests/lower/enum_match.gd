class_name MoodKeeper
extends SimulatedIdentity
# `match` on an int with an enum's names, and on an enum with numbers: as `==` between the two is

enum Mood { WANDER, CHASE = 3, REST }

var state: int = Mood.WANDER
var mood: Mood = Mood.WANDER
var ticks: int = 0


#@simulate
func _step(_delta: float) -> void:
	match state:
		Mood.WANDER:
			ticks += 1
		Mood.CHASE, Mood.REST:
			ticks += 2
		_:
			ticks = 0
	match [state, mood]:
		[Mood.CHASE, 0]:
			ticks += 3
		[Mood.REST, var other]:
			ticks += int(other)
	match mood:
		0:
			state = Mood.CHASE
		Mood.CHASE:
			state = 0
