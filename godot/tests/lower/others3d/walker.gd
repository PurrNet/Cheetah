class_name Walker
extends SimulatedCharacterBody3D

var partner: Walker
var pushes := 0

func _ready() -> void:
	Simulated.on(tick, _walk)

func _walk(_delta: float) -> void:
	velocity.y -= 9.8 * _delta
	move_and_slide()
	if partner.is_falling():
		partner.stop()
	match partner:
		null:
			pushes += 1
	partner.go()

func is_falling() -> bool:
	return velocity.y < 0.0 and not is_on_floor()

func stop() -> void:
	velocity = Vector3.ZERO

func go() -> bool:
	return move_and_slide()
