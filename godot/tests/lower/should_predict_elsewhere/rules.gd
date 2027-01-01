class_name Rules
extends SimulatedSystem


#@should_predict
func not_static(guest: Guest, player: int) -> bool:
	return guest.target == player


#@should_predict
static func of_nobody(guest: Guest) -> bool:
	return guest.target == 1


#@should_predict
static func of_two(guest: Guest, player: int, other: int) -> bool:
	return guest.target == player or other == player


#@should_predict
static func of_no_node(player: int) -> bool:
	return player == 1


#@should_predict
static func timed(guest: Guest, player: int, _delta: float) -> bool:
	return guest.target == player


#@should_predict
static func of_input(guest: Guest, look: Look, player: int) -> bool:
	return guest.target == player and look.fire


#@should_predict
static func untyped(guest, player) -> bool:
	return guest.target == player


#@should_predict
static func may_end(guest: Guest, player: int) -> bool:
	if guest.target == player:
		return true


#@should_predict
static func gives_number(_guest: Guest, _player: int) -> int:
	return 1


#@should_predict
static func changes(guest: Guest, player: int) -> bool:
	guest.target = player
	return true


#@should_predict
#@simulate
static func runs_too(guest: Guest, _delta: float) -> void:
	guest.target = 1
