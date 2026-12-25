class_name Coin
extends SimulatedArea3D


func _ready() -> void:
	Simulated.on(body_entered, _on_body_entered)


func _on_body_entered(body: Node3D) -> void:
	if body is Shover:
		(body as Shover).coins += 1
		queue_free()
