extends Node
# A plain script's own comments are its own
#@todo
var _shown := 0

#@on(damaged) @local
func _flash(_amount: int) -> void:
	_shown += 1


#@should_predict
func _near(player: int) -> bool:
	return _shown == player
