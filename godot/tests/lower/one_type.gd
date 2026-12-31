# Godot finds these as the line runs, since no type is written where they mix: the match has one type for each place, and
# says so as it's built
class_name OneType
extends SimulatedIdentity

var count := 0
var on := false
var place := Vector3.ZERO
var text := ""
var list: Array[int] = []


func pick():
	if on:
		return 5


func twice(by: int) -> int:
	return by * 2


#@simulate
func play(_delta: float) -> void:
	var word = "a"
	count = word
	var five = 5
	text = five
	five = "five"
	five = place
	list.append(place)
	list.append("a")
	count = min(place, 2)
	count = abs(text)
	count = lerp(1, place, 0.5)
	var either = place if on else 2
	var mixed = [1, "a"]
	count = [1, 2, 3].map(func(a): return a * place)[0]
	count = twice(word)
	pick()


# What is right beside them
#@simulate
func fits(delta: float) -> void:
	var some = 2
	some = count
	count = 2.7
	on = count
	place = Vector3i(1, 2, 3)
	list.append(3.2)
	place = lerp(place, Vector3.ONE, delta)
	var half = 1 if on else 0.5
	place.x = half
