class_name Blip
extends SimulatedIdentity

# Test-only: the Probe instantiates one (tests/probe/blip.tscn) and it frees itself 10 ticks on. Its view counts what
# it heard of that, as predicted and as verified, in the tree's root meta "blip_heard", which play.gd checks.

var life := 10


#@simulate
func _step(_delta: float) -> void:
	life -= 1
	if life <= 0:
		queue_free()


#@on(spawned) @local
func _heard_spawned() -> void:
	_heard("spawned")


#@on(spawned) @local @verified
func _heard_spawned_verified() -> void:
	_heard("spawned verified")


#@on(destroyed) @local
func _heard_destroyed() -> void:
	_heard("destroyed")


#@on(destroyed) @local @verified
func _heard_destroyed_verified() -> void:
	_heard("destroyed verified")


#@on(shown) @local
func _heard_shown() -> void:
	_heard("shown")


#@on(hidden) @local
func _heard_hidden() -> void:
	_heard("hidden")


func _heard(what: String) -> void:
	var root := get_tree().root
	var heard: Array = root.get_meta(&"blip_heard", [])
	heard.append(what)
	root.set_meta(&"blip_heard", heard)
