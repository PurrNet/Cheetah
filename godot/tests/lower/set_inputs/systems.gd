class_name Systems
extends SimulatedSystem


static func _ready() -> void:
	Simulated.on(Simulated.tick, _turn)


static func _turn(move: Move, player: Player, aim: Aim) -> void:
	player.heading += move.direction.y + aim.yaw * Aim.REACH
