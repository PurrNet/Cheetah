class_name Coin
extends Pickup

@export var bonus := 5


func points() -> int:
	return bonus


func push(by: float) -> Vector3:
	return Vector3(by, 0, 0)


func take(by: int) -> void:
	bonus -= by


func _shown() -> void:
	print(bonus)
