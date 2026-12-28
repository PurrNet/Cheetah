class_name Race
extends SimulatedIdentity

#@match_result
static var winner := 0
#@match_result
static var scores: Dictionary[int, int] = {}
#@match_result
static var placed: Array[int] = []
#@match_result
static var record := 0.0
static var ticks := 0
var lap := 0


#@simulate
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
