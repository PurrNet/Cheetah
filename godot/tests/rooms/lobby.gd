class_name Lobby
extends SimulatedIdentity

var ticks := 0
var players := 0
var beats := 0


func _ready() -> void:
	Simulated.on(tick, _count)
	Simulated.on(tick, _beat)
	Simulated.on(Simulated.player_joined, _joined)
	Simulated.on(Simulated.player_left, _left)


func _count(_delta: float) -> void:
	ticks += 1


func _beat(_delta: float) -> void:
	beats += 1


func _joined(_player: int) -> void:
	players += 1


func _left(_player: int) -> void:
	players -= 1
