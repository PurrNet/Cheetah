class_name MoodCounter
extends SimulatedIdentity
# An enum's value where a number is kept, worked out, compared or counted to: an int in GDScript, `int(value)` in Purr

enum Mood { WANDER, CHASE = 3, REST }

const FIRST: int = Mood.CHASE
static var shared: int = Mood.REST

var state: int = Mood.WANDER
var last := 0
var moods: Array[int] = [Mood.CHASE, 2]
var table: Dictionary[int, int] = {}
var other: MoodCounter


#@simulate
func _step(_delta: float) -> void:
	var a: int = Mood.CHASE
	var b := 1
	b = Mood.REST
	var mood: Mood = Mood.REST
	a = mood
	state = Mood.CHASE
	state = mood
	self.state = Mood.REST
	last += Mood.CHASE
	last |= Mood.CHASE
	last -= mood
	last = Mood.CHASE + 1
	last = 1 + Mood.CHASE
	last = mood * 2
	last = Mood.CHASE if b > 2 else 0
	last = 0 if b > 2 else mood
	last = Mood.CHASE if b > 2 else Mood.REST
	last = Mood.CHASE | Mood.REST
	last = -mood
	shared = Mood.WANDER
	MoodCounter.shared = mood
	moods[0] = Mood.REST
	moods.append(Mood.REST)
	moods = [Mood.REST, mood]
	table[Mood.CHASE] = Mood.REST
	table = {Mood.CHASE: Mood.REST}
	var listed: Array[int] = [Mood.CHASE]
	var tabled: Dictionary[int, int] = {1: Mood.CHASE}
	listed[0] = mood
	tabled[2] = mood
	if other:
		other.state = Mood.CHASE
		other.last += mood
	for k in Simulated.find_all(MoodCounter):
		k.state = Mood.CHASE
	if state > Mood.CHASE or Mood.REST <= state:
		last = maxi(state, Mood.CHASE)
	last = a + b + listed[0] + tabled[2] + FIRST
	var f: float = Mood.CHASE
	last = int(f)
	if mood:
		last += 1
	if not mood and last > 0 or mood:
		last += 1
	last = 4 if mood else 5
	f = float(mood) + absf(mood) + clampf(f, Mood.WANDER, Mood.REST)
	last = absi(mood) + clampi(last, Mood.WANDER, Mood.REST) + min(last, Mood.CHASE) + mini(mood, Mood.REST)
	var at := Vector2(mood, Mood.CHASE)
	last += int(at.x)
	for i in range(Mood.REST):
		last += i
	for i in range(Mood.WANDER, mood):
		last += i
	if Mood.CHASE in moods or mood in moods:
		last += table.get(mood, 0) + table[mood]
	if table.has(Mood.CHASE) and mood < Mood.REST and mood == state and mood != Mood.CHASE:
		table.erase(Mood.CHASE)
	mood = Mood.WANDER
	mood = 3
	mood = 1 + mood
	mood = Mood.CHASE if b > 1 else 0
	f = f + mood
	last = int(f * mood)
	last = ~mood
	last = 1 << Mood.CHASE
	last = state if state != 0 else Mood.CHASE
	while mood > 0 and last > mood:
		last -= 1
	match last:
		Mood.CHASE:
			last = 0
