class_name AimSpawner
extends SimulatedIdentity

# Test-only: purr_godot_aim's rig (rig.tscn) gives each player who joins an Aimer (aimer.tscn) of their own.

@export var aimer: PackedScene


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _on_player_joined)


func _on_player_joined(player: int) -> void:
	var made := aimer.instantiate() as Aimer
	made.give_ownership(player)
	add_sibling(made)
