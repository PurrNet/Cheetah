## A state machine over an enum field of a simulated node, in simulated code.
##   enum Mode { PATROL, CHASE }
##   var mode: Mode = Mode.PATROL
##   static var machine: StateMachine = (StateMachine.of(func(g): return g.mode)
##       .state(Mode.PATROL, null, func(g): g.patrol())
##       .state(Mode.CHASE, func(g): g.shout(), func(g): g.chase(), func(g): g.calm()))
##   func _step(_delta: float) -> void:
##       machine.run(self)
## Each state's enter, simulate and exit, in that order, `null` for one it hasn't. Set the field to change state: the
## change is entered at the next `run` (the old state's exit, the new one's enter, then its simulate).
class_name StateMachine
extends RefCounted

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")


static func of(_state: Callable) -> StateMachine:
	return new()


func state(_value: int, _enter = null, _simulate = null, _exit = null) -> StateMachine:
	return self


func run(_agent: Object = null) -> void:
	_Only.say("StateMachine.run")


func restart(_agent: Object = null) -> void:
	_Only.say("StateMachine.restart")


func ticks_in(_agent: Object = null) -> int:
	_Only.say("StateMachine.ticks_in")
	return 0
