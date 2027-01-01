class_name Shy
extends SimulatedIdentity

var target := 0
var heard := 0


#@should_predict
func nobody() -> bool:
	return true


#@should_predict
func two(player: int, other: int) -> bool:
	return player == other


#@should_predict
func with_node(player: int, near: Shy) -> bool:
	return near.target == player


#@should_predict
func with_time(player: int, _delta: float) -> bool:
	return target == player


#@should_predict
func of_node(other: Shy) -> bool:
	return other == self


#@should_predict
func gives_number(player: int) -> int:
	return player


#@should_predict
func gives_nothing(_player: int) -> void:
	pass


#@should_predict
func may_end(player: int) -> bool:
	if target == player:
		return true


#@should_predict
func ends_in_match(player: int) -> bool:
	match target:
		1:
			return true
		2 when player == 1:
			return false


#@should_predict
func waits(player: int) -> bool:
	await get_tree().create_timer(1.0).timeout
	return target == player


#@should_predict
static func of_none(player: int) -> bool:
	return player == 1


#@should_predict
#@simulate
func ticks(player: int) -> bool:
	return target == player


#@command
#@should_predict
func asks(player: int) -> bool:
	return target == player


#@should_predict
func stops_early(player: int) -> bool:
	if target != player:
		return
	return true


#@should_predict
func asks_all(player: int) -> bool:
	return Simulated.find_all(Shy).any(func(shy: Shy) -> bool: return shy.target == player)
