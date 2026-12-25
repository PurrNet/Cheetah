class_name LinkedGun
extends LinkedAmmunition

# Test-only: LinkedCar's.

@export var holder: LinkedCar

var shots := 0
var away := Vector2.ZERO
var beginnings := 0
var saved_rounds := -1
var placements := 0
var rounds_at_placement := -1
var linked_at_placement := false


func _ready() -> void:
	Simulated.on(early_spawned, _begin)
	Simulated.on(spawned, _placed)
	Simulated.on(tick, _step)


func _begin() -> void:
	beginnings += 1
	saved_rounds = rounds


func _placed() -> void:
	placements += 1
	rounds_at_placement = saved_rounds
	linked_at_placement = holder != null


func _step(_delta: float) -> void:
	if holder == null:
		return
	shots = holder.loaded
	away = global_position - holder.global_position
