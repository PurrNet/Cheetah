class_name Marked
extends SimulatedIdentity

var target := 0


#@should_predict
var hidden := false


#@should_predict @local
func here(player: int) -> bool:
	return target == player


#@should_predict(player)
func handed(player: int) -> bool:
	return target == player


#@should_predict
#@should_predict
func twice(player: int) -> bool:
	return target == player


#@should_predicts
func misnamed(player: int) -> bool:
	return target == player


#@should_predict
func _process(_delta: float) -> void:
	pass
