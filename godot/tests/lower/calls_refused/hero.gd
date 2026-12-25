class_name Hero
extends SimulatedIdentity

# What a call brings that its code can't have, which the compiler says in GDScript's words at the line that calls

@export var other: Hero
var aim := 0.0
var hp := 3


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(Simulated.player_joined, _joined)
	Simulated.on(spawned, _begin)


func pressed() -> bool:
	return Input.is_key_pressed(KEY_SPACE)


func facing() -> float:
	return get_viewport().get_camera_3d().project_ray_origin(get_viewport().get_mouse_position()).y


func left() -> int:
	return hp


func rolled() -> int:
	return randi_range(1, 6)


func _step(_delta: float) -> void:
	aim = facing()
	if other != null:
		aim += other.facing() # purr: 'Hero.facing' uses its player's input, and here that is the player who owns this
		if other.pressed(): # purr: 'Hero.pressed' uses its player's input
			hp += 1


func _joined(_player: int) -> void:
	aim = facing() # purr: 'Hero.facing' uses the player's input or camera, and 'Hero._joined' runs for every node at once


func _begin() -> void:
	await get_tree().physics_frame
	aim = facing() # purr: 'Hero.facing' uses the player's input or camera, which is one tick's, and 'Hero._begin' waits


func _process(_delta: float) -> void:
	await Simulated.worker(count, 3)
	await Simulated.worker(roll, 3)


func count(n: int) -> int:
	return n + left() # purr: 'Hero.count' is a worker, so it has only what it's passed, and this reaches the match's entities


func roll(n: int) -> int:
	return n + rolled() # purr: 'Hero.roll' is a worker, so it can't use the match's random numbers
