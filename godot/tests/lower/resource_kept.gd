class_name ResourceKept
extends SimulatedIdentity
# What PGD0005 says to do with a Resource (resource_problems.gd): its values in fields, itself in one that starts with `_`

@export var damage := 3
@export var _item: ItemData
var hp := 10


#@simulate
func _step(_delta: float) -> void:
	hp -= damage


func _process(_delta: float) -> void:
	print(_item.damage)
