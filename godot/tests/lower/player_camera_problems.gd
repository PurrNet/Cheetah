class_name Peeker
extends SimulatedIdentity

# Where PlayerCamera.of can't be read, each said with what to write

var eye := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(Simulated.player_left, _later)


func _step(_delta: float) -> void:
	look(1)
	PlayerCamera.of(1).fov = 3.0


func look(player: int) -> void:
	eye = PlayerCamera.of(player).position


func _process(_delta: float) -> void:
	Simulated.start_worker(far_of, 1)


static func far_of(player: int) -> float:
	return PlayerCamera.of(player).far


func _later(_player: int) -> void:
	await get_tree().create_timer(1.0).timeout
	eye = PlayerCamera.of(_player).position
