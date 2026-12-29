class_name ArenaAfter
extends SimulatedIdentity

# give_ownership and remove_ownership of a node that is added already, as Godot's authority is given after add_child

#@on(Simulated.player_joined)
func _on_joined(player: int) -> void:
	var e := preload("res://pawn.tscn").instantiate() as Pawn
	add_child(e)
	e.give_ownership(player)
	# Given before, taken back or given on after
	var lent := preload("res://pawn.tscn").instantiate() as Pawn
	lent.give_ownership(player)
	add_child(lent)
	if player == 2:
		lent.remove_ownership()
	# Added in one place or another
	var placed := preload("res://pawn.tscn").instantiate() as Pawn
	if player == 1:
		add_child(placed)
	else:
		add_sibling(placed)
	placed.give_ownership(player)
	for i in 2:
		var each := preload("res://pawn.tscn").instantiate() as Pawn
		add_child(each)
		each.give_ownership(player)
