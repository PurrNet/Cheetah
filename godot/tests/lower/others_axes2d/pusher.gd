class_name Pusher
extends SimulatedIdentity2D

# Another node's Godot properties, read and set whole or by one axis: a node's `scale`, a CharacterBody2D's `velocity`

var ball: Ball
var other: Pusher


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var a := other.scale
	var b := ball.velocity
	other.scale = Vector2(2.0, 2.0)
	other.scale.x = 3.0
	other.scale *= 0.5
	ball.velocity = Vector2.ZERO
	ball.velocity.x = 1.0
	ball.velocity.y -= 9.8 * delta
	global_position.y = 1.0
	position += a + b
