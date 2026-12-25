class_name RigHero
extends SimulatedCharacterBody3D

# Test-only: walks into a beam it can't walk under, and crouches (rig.tscn)

@onready var crouched := %Crouched as CollisionShape3D
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	ticks += 1
	if ticks == 60:
		$Standing.disabled = true
		crouched.disabled = false
	velocity.y -= 9.8 * delta
	velocity.x = 3.0
	move_and_slide()
