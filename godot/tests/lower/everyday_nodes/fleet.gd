class_name Fleet
extends SimulatedIdentity

@export var flagship: Ship
var counts: Array[int] = []


#@simulate
func _step(_delta: float) -> void:
	if flagship.afloat:
		flagship.hit()
		flagship.hit(3)
	flagship.report(counts)
	var seen: Array[int] = []
	flagship.report(seen, 4)
	counts.append(seen.size() + Ship.worth(2))
	for ship: Ship in Simulated.find_all(Ship):
		if ship.afloat:
			ship.hit(2, 1.0)
