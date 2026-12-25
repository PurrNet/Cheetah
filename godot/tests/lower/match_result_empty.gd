class_name Race
extends SimulatedIdentity

static var winner := 0


func _ready() -> void:
	Simulated.match_result(winner + 1)
	Simulated.on(tick, _run)


func _run(_delta: float) -> void:
	winner = owner_id
