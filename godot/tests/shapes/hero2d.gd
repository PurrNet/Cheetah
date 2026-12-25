class_name RigHero2D
extends SimulatedCharacterBody2D

# Test-only: walks into a beam it can't walk under, and crouches (rig2d.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	ticks += 1
	if ticks == 60:
		$Standing.disabled = true
		$Crouched.disabled = false
	velocity.y += 980.0 * delta
	velocity.x = 150.0
	move_and_slide()
