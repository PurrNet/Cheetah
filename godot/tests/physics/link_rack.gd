class_name LinkRack
extends SimulatedIdentity

# A separate holder avoids Godot retaining a script with an exported array of its own type.
@export var all: Array[Linked]
var heard := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	heard = 0
	for one in all:
		heard = heard * 10 + one.number
