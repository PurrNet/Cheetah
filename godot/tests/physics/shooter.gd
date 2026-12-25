class_name Shooter
extends SimulatedIdentity

# Test-only: at tick 10, changes every Target of rig.tscn from here: hurts it (a ToughTarget by its own `hurt`),
# lifts it by its helper, and moves it 3 m along z by setting its place.

var ticks := 0
var total := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 10:
		for t: Target in Simulated.find_all(Target):
			total += t.hurt(2)
			t.lift()
			t.global_position = t.global_position + Vector3(0.0, 0.0, 3.0)
