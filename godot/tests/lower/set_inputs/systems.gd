class_name Systems
extends SimulatedSystem


#@simulate
static func _turn(move: Move, player: Player, aim: Aim) -> void:
	player.heading += move.direction.y + aim.yaw * Aim.REACH
