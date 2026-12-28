class_name MarkedTank
extends SimulatedComponent

# Test-only: a component of a MarkedRacer. It hears its own signal and field, and its racer's `spawned`

signal leaked(amount: int)

var fuel := 3.0
var leaks := 0
var _shown := 0.0
var _drips := 0
var _sure_drips := 0
var _made := 0


#@on(leaked)
func _leak(amount: int) -> void:
	leaks += amount
	fuel -= 0.5


#@on_changed(fuel) @local
func _show(now: float) -> void:
	_shown = now


#@on(leaked) @local
func _drip(_amount: int) -> void:
	_drips += 1


#@on(leaked) @local @verified
func _sure_drip(_amount: int) -> void:
	_sure_drips += 1


#@on(spawned) @local
func _hear_made() -> void:
	_made += 1
