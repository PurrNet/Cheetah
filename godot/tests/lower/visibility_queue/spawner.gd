class_name VaultSpawner
extends SimulatedComponent


#@on(Simulated.player_joined)
func _join(player: int) -> void:
	var first := preload("res://vault.tscn").instantiate() as Vault
	first.give_ownership(player)
	add_child(first)
	Visibility.set_group(first, Visibility.create_group(Audience.all))
	var second := preload("res://vault.tscn").instantiate() as Vault
	second.give_ownership(player)
	second.reverse = true
	add_child(second)
