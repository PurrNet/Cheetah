class_name Lobby
extends SimulatedIdentity

var ticks := 0
var players := 0
var beats := 0


#@simulate
func _count(_delta: float) -> void:
	ticks += 1


#@simulate
func _beat(_delta: float) -> void:
	beats += 1


#@on(Simulated.player_joined)
func _joined(_player: int) -> void:
	players += 1


#@on(Simulated.player_left)
func _left(_player: int) -> void:
	players -= 1
