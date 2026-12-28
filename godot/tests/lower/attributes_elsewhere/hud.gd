extends Node
# A plain script's own comments are its own
#@todo
var _shown := 0

#@on(damaged) @local
func _flash(_amount: int) -> void:
	_shown += 1
