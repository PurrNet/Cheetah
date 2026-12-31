# A `_` takes every value, so no branch after it ever runs: Godot takes them, and the match has none of their lines
class_name MatchRest
extends SimulatedIdentity

var count := 0


#@simulate
func play(_delta: float) -> void:
	match count:
		1:
			count = 5
		_:
			count += 1
		2:
			if count > 1:
				count = 7
	match count:
		_:
			count += 2
		_:
			count = 9
