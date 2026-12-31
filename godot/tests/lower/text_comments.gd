class_name TextComments
extends SimulatedIdentity
# Text on a line of its own is a comment to Godot, and to the match

var steps := 0


#@simulate
func _step(_delta: float) -> void:
	"""Counts, and
	starts again"""
	steps += 1
	if steps > 9:
		"started again"
		steps = 0
	else:
		'nothing yet'
	note()


func note() -> void:
	"""Nothing but text"""
