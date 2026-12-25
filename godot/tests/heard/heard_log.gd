class_name HeardLog
extends Node

# Test-only: what this machine heard since it was last asked (shown_same.gd), in order. A plain connection of its own
# hears a signal of the match's as Godot's code does.

static var lines := PackedStringArray()

@export var caller: Node


func _ready() -> void:
	if caller.has_signal(&"numbers"):
		caller.connect(&"numbers", func(count: int, _part: float, _sure: bool) -> void: lines.append("plain code %d" % count))


func take_heard() -> String:
	var said := "\n".join(lines)
	lines.clear()
	return said
