## Animation of a cutout rig's nodes
extends "res://harness/cases_2d.gd"


func cases() -> void:
	load("res://harness/animated.gd").new().cases(self)
	load("res://harness/animated_sets.gd").new().cases(self)
