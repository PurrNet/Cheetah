class_name RigBlade
extends Resource

@export var damage := 1
@export var reach := 1.5
@export var title := ""
@export var upgrades: Array[int] = []
@export var next: RigBlade
@export var shot: PackedScene
@export var icon: Texture2D   # Godot's own, which this machine's code alone reads


func damage_at(level: int) -> int:
	return damage + upgrades[level] if level < upgrades.size() else damage


func strength() -> int:
	return damage
