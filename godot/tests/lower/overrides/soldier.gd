class_name Soldier
extends Unit

var armor := 2


func heal(by: int) -> void:
	super(by)
	armor += 1


func strength() -> int:
	return hp + armor


func flee(by: int) -> void:
	await get_tree().physics_frame
	hp += by
