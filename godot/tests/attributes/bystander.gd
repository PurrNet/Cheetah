class_name MarkedBystander
extends SimulatedIdentity

# Test-only: a node the match removes between two rings. This machine keeps what its script heard in the game's metadata

var hums := 0


#@simulate
func _hum(_delta: float) -> void:
	hums += 1


#@on(MarkedEvents.rang) @local @verified
func _hear_ring(times: int) -> void:
	_keep(times)


#@on(destroyed) @local
func _hear_end() -> void:
	_keep("gone")


func _keep(what: Variant) -> void:
	var tree := Engine.get_main_loop()
	tree.set_meta(&"bystander", tree.get_meta(&"bystander", []) + [what])


#@command @dev @local
func _hum_loudly() -> void:
	pass
