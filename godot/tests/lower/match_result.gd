class_name Race
extends SimulatedIdentity

static var winner := 0
static var scores: Dictionary[int, int] = {}
static var placed: Array[int] = []
static var record := 0.0
static var ticks := 0
var lap := 0


func _ready() -> void:
	Simulated.match_result(winner, scores, placed, record)
	Simulated.on(tick, _run)


func _run(delta: float) -> void:
	ticks += 1
	record += delta
	lap += 1
	scores[owner_id] = lap
	if lap < 3:
		return
	winner = owner_id
	placed.append(owner_id)
	Match.finish()
