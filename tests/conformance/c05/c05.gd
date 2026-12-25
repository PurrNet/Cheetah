class_name C05Orbiter
extends SimulatedIdentity

# C05_determinism_math — Godot (GDScript) frontend equivalent.
# Initial Transform position in the scene is Vector3(1.5, 0.25, -0.75), tickRate = 60, 120 ticks.
# Companion C05RandomProbe (randf() -> Random.NextFloat()) lives in c05_random_probe.gd
# (Godot uses one class_name per .gd file) and is lowered alongside c05.gd by run_c05.mjs.

var velocity: Vector3 = Vector3(0.5, 1.25, -0.5)
var phase: float = 0.25
var energy: float = 1.0
var rng: int = 12345
var ticks: int = 0


func _ready() -> void:
	Simulated.on(tick, Tick)


func Tick(delta: float) -> void:
	ticks += 1
	rng = rng * 1103515245 + 12345
	var roll_bits: int = (rng >> 8) & 65535
	var roll: float = float(roll_bits) / 65536.0

	phase = phase + delta * (1.5 + roll * 0.5)
	var sx: float = sin(phase)
	var cx: float = cos(phase * 0.75)
	var steer: float = atan2(sx, cx + 1.5)
	var force_dir: Vector3 = Vector3(sx, cx * 0.5, sin(steer + roll)).normalized()

	var pos: Vector3 = position
	var dist: float = pos.length()
	var radial: Vector3 = (pos + Vector3(0.0, 0.125, 0.0)).normalized()
	var align: float = force_dir.dot(radial)
	var damping: float = maxf(0.75, minf(0.98, 0.95 - absf(align) * 0.1))
	var boost: float = sqrt(dist + 1.0) * 0.25

	var target_vel: Vector3 = (force_dir * (2.0 + boost)) - (radial * (dist * 0.5))
	var blend: float = maxf(0.0, minf(1.0, delta * 4.0 + roll * 0.0625))
	velocity = (velocity * damping).lerp(target_vel, blend)
	position = pos + velocity * delta
	energy = maxf(0.0, minf(100.0, energy * 0.99 + velocity.length() * delta))
