class_name Rider
extends SimulatedIdentity

# Test-only: nested under a Mover, 2 m to its right. Where the match says it is, from its own code.

var seen_x := 0.0
var mover_x := 0.0      # the Mover's place, read as another node's (a find_all row's: the Mover, not a FastMover)


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	seen_x = global_position.x
	for m: Mover in Simulated.find_all(Mover):
		if not (m is FastMover):
			mover_x = m.global_position.x
