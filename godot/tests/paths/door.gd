class_name RigDoor
extends SimulatedIdentity

# Test-only: what lever.gd finds by its path

var turns := 0


func turn() -> void:
	turns += 1
