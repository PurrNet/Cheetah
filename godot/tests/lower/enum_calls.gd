# An enum's value handed to an int, by a call, a signal, a data class or a return, is the number, as in Godot
class_name EnumCaller
extends SimulatedIdentity

enum Mood { WANDER, CHASE }

signal changed(old: int, now: int)

class Brain:
	var state := 0
	var weight := 0.0

	func _init(first := 0) -> void:
		state = first

	func go(next: int) -> void:
		state = next

	func at() -> int:
		return state

	func first() -> int:
		return Mood.CHASE

var brain := Brain.new(Mood.CHASE)
var mood := Mood.WANDER
var other: EnumCaller
var total := 0


#@on(changed)
func _on(_old: int, now: int) -> void:
	total += now


#@command @sender
func force(_who: int, next: int) -> void:
	total = next


func add(n: int, f: float) -> int:
	total += n + int(f)
	return mood


func pick(n: int) -> Mood:
	return n


#@simulate
func _run(_delta: float) -> void:
	brain.go(mood)
	brain = Brain.new(mood)
	add(Mood.CHASE, mood)
	mood = pick(Mood.CHASE)
	mood = pick(1)
	changed.emit(Mood.WANDER, mood)
	if other != null:
		other.add(mood, Mood.CHASE)
		other.changed.emit(mood, Mood.CHASE)
	total += brain.first() + brain.at()
