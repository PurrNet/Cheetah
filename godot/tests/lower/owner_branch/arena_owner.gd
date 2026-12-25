class_name ArenaOwner
extends SimulatedIdentity

# give_ownership in a branch owns the node only where the branch ran (the node was owned whichever way it went)


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _on_joined)


func _on_joined(player: int) -> void:
	# The local e must not capture the generated event parameter used to read player.
	var e := preload("res://pawn.tscn").instantiate() as Pawn
	if player != 1:
		e.give_ownership(player)
	add_child(e)
	var plain := preload("res://pawn.tscn").instantiate() as Pawn
	plain.give_ownership(player)
	if player == 2:
		plain.remove_ownership()
	add_child(plain)
