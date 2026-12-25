class_name Keeper
extends SimulatedIdentity

# Whether a player who joins was in the match before, for a handler that takes it, its type written or not. One that
# takes the player alone is as it was.

var fresh := 0
var back := 0
var last: int


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _count)
	Simulated.on(Simulated.player_joined, _untyped)
	Simulated.on(Simulated.player_joined, _keep)
	Simulated.on(Simulated.player_left, _left)


func _count(_player: int, rejoined: bool) -> void:
	if rejoined:
		back += 1
	else:
		fresh += 1


func _untyped(player: int, again) -> void:
	if not again and owner_id == player:
		fresh += 1


func _keep(player: int) -> void:
	last = player


func _left(player: int) -> void:
	if last == player:
		back = 0
