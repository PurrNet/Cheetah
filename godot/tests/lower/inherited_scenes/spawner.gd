class_name Spawner
extends SimulatedIdentity

# A scene whose root extends Enemy is made by code that has it as an Enemy, and is all it is: a Ghost too

@export var scenes: Array[PackedScene]


func _ready() -> void:
	Simulated.on(spawned, _begin)


func _begin() -> void:
	var first := preload("res://ghost.tscn").instantiate() as Enemy
	first.health = 9
	add_sibling(first)
	var second := preload("res://enemy.tscn").instantiate() as Enemy
	add_child(second)
	var third := scenes[0].instantiate() as Ghost
	add_sibling(third)
