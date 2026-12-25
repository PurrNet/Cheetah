class_name Zone2D
extends SimulatedArea2D

# Test-only: an Area2D the rig's crate falls through (rig2d.tscn): what came in and went out, by body_entered and
# body_exited

var entered := 0
var exited := 0


func _ready() -> void:
	Simulated.on(body_entered, _entered)
	Simulated.on(body_exited, _exited)


func _entered(_body: Node2D) -> void:
	entered += 1


func _exited(_body: Node2D) -> void:
	exited += 1
