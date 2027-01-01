class_name Hunt
extends SimulatedSystem

# A system's are static: asked of each node that has all of what they take

const REACH := 3.0


#@should_predict
static func homing(hunter: Hunter, tracker: Tracker, player: int) -> bool:
	return tracker.target == player and hunter.hp > 0


#@should_predict
static func _in_sight(player: int, hunter: Hunter) -> bool:
	if not near(hunter.reach):
		return false
	return PlayerCamera.of(player).far > hunter.reach


#@should_predict
static func _on_screen(hunter: Hunter, player: int) -> bool:
	return PlayerCamera.of(player).position.z > hunter.reach


# ...and the system's own tick asks one too
#@should_predict
static func led(hunter: Hunter, player: int) -> bool:
	for one: Hunter in Simulated.find_all(Hunter):
		if one.leads and one.owner_id == player:
			return true
	return hunter.leads


static func near(reach: float) -> bool:
	return reach < REACH


#@simulate
static func _count(hunter: Hunter, _delta: float) -> void:
	if led(hunter, hunter.owner_id):
		hunter.hp += 1
