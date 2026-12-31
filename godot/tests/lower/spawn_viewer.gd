class_name Watched
extends SimulatedIdentity

# What a node is made with before it's added, each only where its line runs: whose viewer it is, its group, its owner



#@on(Simulated.player_joined)
func _on_joined(player: int) -> void:
	var body := preload("res://watched.tscn").instantiate() as Watched
	body.remove_ownership()
	if player != 1:
		Chunks.set_viewer(body, player, Vector3i(2, 1, 2))
	add_child(body)
	var other := preload("res://watched.tscn").instantiate() as Watched
	if player == 2:
		add_child(other)
	else:
		Chunks.set_viewer(other, player)
		Visibility.set_group(other, Visibility.create_group(Audience.only(player)))
		add_child(other)
	var third := preload("res://watched.tscn").instantiate() as Watched
	add_child(third)
	Chunks.set_viewer(third, player)
