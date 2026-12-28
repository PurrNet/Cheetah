class_name Systems
extends SimulatedSystem


#@simulate
static func _turn(player: Player, aim: Aim) -> void:
	player.reach = faster(aim)


static func faster(aim: Aim) -> float:
	return aim.zoom * 2.0
