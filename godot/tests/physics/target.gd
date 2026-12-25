class_name Target
extends SimulatedIdentity

# Test-only: a node rig.tscn's Shooter changes from its own code: its helpers called (one that changes its field and
# returns, one that moves it) and its place set. ToughTarget writes `hurt` again.

var hits := 0
var lifted := 0.0


func hurt(n: int) -> int:
	hits += n
	return hits


func lift() -> void:
	position.y += 1.0
	lifted += 1.0
