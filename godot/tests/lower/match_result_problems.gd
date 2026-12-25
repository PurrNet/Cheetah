class_name Race
extends SimulatedIdentity

static var winner := 0
static var unset := 0
static var leader: Race
static var cells: Dictionary[Vector2i, int] = {}
static var _shown := 0
var lap := 0


func _ready() -> void:
	Simulated.match_result(winner, lap, _shown, missing, winner, leader, cells, unset)
	Simulated.match_result(winner)
	Simulated.on(tick, _run)
	if visible:
		Simulated.match_result(winner)


func _run(_delta: float) -> void:
	lap += 1
	winner = unset
	leader = self
	cells[Vector2i(lap, 0)] = 1
