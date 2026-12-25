class_name HideArena
extends SimulatedIdentity

# A spawned node's visibility group, made from a local Audience before it's added



func _ready() -> void:
	Simulated.on(Simulated.player_joined, _on_joined)


func _on_joined(player: int) -> void:
	var body := preload("res://hide_arena.tscn").instantiate() as HideArena
	var audience := Audience.only(player)
	Visibility.set_group(body, Visibility.create_group(audience))
	add_child(body)
	var other := preload("res://hide_arena.tscn").instantiate() as HideArena
	if player != 1:
		var later := Audience.only(player)
		Visibility.set_group(other, Visibility.create_group(later))
	add_child(other)
