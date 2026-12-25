class_name PendulumMaker
extends SimulatedIdentity

# Test-only: purr_godot_physics's rig (rig.tscn) makes two pendulums (pendulum.tscn) at its first tick, turned a
# quarter about y, and frees the second at tick 40; play_physics.gd checks that the first swings on its joints where it
# was put, and that nothing of the second is left.

@export var pendulum: PackedScene
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 1:
		var kept := pendulum.instantiate() as Pendulum
		kept.position = Vector3(0.0, 8.0, -10.0)
		kept.rotation_degrees = Vector3(0.0, -90.0, 0.0)
		add_sibling(kept)
		var doomed := pendulum.instantiate() as Pendulum
		doomed.position = Vector3(10.0, 8.0, -10.0)
		doomed.quaternion = Quaternion(Basis.looking_at(Vector3.RIGHT))
		add_sibling(doomed)
	if ticks == 40:
		for p: Pendulum in Simulated.find_all(Pendulum):
			if p.position.x > 5.0:
				p.queue_free()
