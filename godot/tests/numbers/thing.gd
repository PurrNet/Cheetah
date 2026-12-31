class_name RigThing
extends SimulatedIdentity

# Test-only: what each of the shelf's scenes has at its root, and the levels under theirs

var seen := 0


#@simulate
func _count(_delta: float) -> void:
	seen += 1
