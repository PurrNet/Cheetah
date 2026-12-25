class_name Keeper
extends SimulatedIdentity

# What a handler of a join takes beside the player is whether they were here before, and nothing else

var joins := 0


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _numbered)
	Simulated.on(Simulated.player_joined, _more)
	Simulated.on(Simulated.player_left, _left)


func _numbered(_player: int, times: int) -> void:
	joins += times


func _more(_player: int, rejoined: bool, _name: String) -> void:
	joins += 1 if rejoined else 0


func _left(_player: int, rejoined: bool) -> void:
	joins -= 1 if rejoined else 0
