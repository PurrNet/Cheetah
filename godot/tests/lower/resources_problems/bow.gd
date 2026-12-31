class_name Bow
extends Resource

@export var damage := 1
@export var icon: Texture2D
@export var by_name: Dictionary
@export var loose: Array
@export var kin: LongBow
@export var warm: int:
	get:
		return damage
var worn := 0
var _mine := 0


func aim() -> int:
	return worn


func wear() -> void:
	damage -= 1


func swing() -> int:
	await Engine.get_main_loop().process_frame
	return 1
