class_name PlacedBullet extends SimulatedIdentity

@export var shield: Duel.Shield
var ticks := 0


#@simulate
func _tick(_delta: float) -> void:
	ticks += 1
	shield.left -= 0.5
