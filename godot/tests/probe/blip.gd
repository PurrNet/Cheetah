class_name Blip
extends SimulatedIdentity

# Test-only: the Probe instantiates one (tests/probe/blip.tscn) and it frees itself 10 ticks on. Its view counts what
# it heard of that, as predicted and as verified, in the tree's root meta "blip_heard", which play.gd checks.

var life := 10


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.local(spawned, _heard_spawned)
	Simulated.verified(spawned, _heard_spawned_verified)
	Simulated.local(destroyed, _heard_destroyed)
	Simulated.verified(destroyed, _heard_destroyed_verified)
	Simulated.local(shown, _heard_shown)
	Simulated.local(hidden, _heard_hidden)


func _step(_delta: float) -> void:
	life -= 1
	if life <= 0:
		queue_free()


func _heard_spawned() -> void:
	_heard("spawned")


func _heard_spawned_verified() -> void:
	_heard("spawned verified")


func _heard_destroyed() -> void:
	_heard("destroyed")


func _heard_destroyed_verified() -> void:
	_heard("destroyed verified")


func _heard_shown() -> void:
	_heard("shown")


func _heard_hidden() -> void:
	_heard("hidden")


func _heard(what: String) -> void:
	var root := get_tree().root
	var heard: Array = root.get_meta(&"blip_heard", [])
	heard.append(what)
	root.set_meta(&"blip_heard", heard)
