class_name Chest
extends SimulatedIdentity

# Constants no match holds, without the `_` that says only this machine uses them, and one with it read by simulated code

const SPARKS := preload("res://sparks.tres")
const MIXED := [1, "two"]
const _ICON := preload("res://icon.png")

var opened := 0.0


#@simulate
func _t(delta: float) -> void:
	opened += delta


#@simulate
func _u(_delta: float) -> void:
	if _ICON != null:
		opened = 0.0


# A scene is a number to the match, which a view can't make a node of
@export var burst: PackedScene
@export var bursts: Array[PackedScene]


#@simulate
func _w(_delta: float) -> void:
	Simulated.view(func(): add_child(burst.instantiate()))
	Simulated.view(func(): print(bursts.size()))
	Simulated.view(func(): add_child(self.burst.instantiate()))
