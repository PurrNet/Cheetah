class_name Boss
extends "res://inherit/enemy.gd"

# A child by its file: its own field; its _tick and handler in place of Enemy's, the handler running Enemy's first
# through `super`; Enemy's field, const and helper reached from it; Enemy's command inherited

var rage := 0.0


func _step(delta: float) -> void:
	rage += delta * SPEED
	if hp < 2:
		heal()


func _hurt(amount: int) -> void:
	super(amount)
	hp -= amount
	rage += 1.0
