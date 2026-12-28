class_name Pickup
extends Area3D

@export var spin = 2.0


func _ready():
	body_entered.connect(_on_body_entered)


func _process(delta):
	rotate_y(delta * spin)


func _on_body_entered(body):
	if body is Player:
		_take(body as Player)


func _take(_player: Player):
	queue_free()
