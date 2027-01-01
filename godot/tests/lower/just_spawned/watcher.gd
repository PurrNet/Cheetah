class_name Watcher
extends SimulatedIdentity

@export var gun: Gun
var read := -1
var none := 0
var any := 0


#@simulate
func _step(_delta: float) -> void:
	if not is_instance_valid(gun):
		return
	if gun.kept:
		read = gun.kept.speed
	if gun.kept != null:
		gun.kept.speed = 9
	if gun.kept == null:
		none += 1
	if gun.any:   # Of no class of the game's, there is no value to wait for
		any += 1
