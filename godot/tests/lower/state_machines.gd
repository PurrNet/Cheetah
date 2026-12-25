class_name Guard
extends SimulatedIdentity

enum Mode { PATROL, CHASE, ATTACK }

var mode: Mode = Mode.PATROL
var sees: bool = false
var shouts: int = 0
var steps: int = 0
var calms: int = 0
var swings: int = 0

static var machine: StateMachine = (StateMachine.of(func(g): return g.mode)
	.state(Mode.PATROL, null, func(g): g.patrol())
	.state(Mode.CHASE, func(g): g.shout(), func(g): g.chase(), func(g): g.calm())
	.state(Mode.ATTACK, null, func(g): g.swing()))


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	machine.run(self)


func patrol() -> void:
	if sees:
		mode = Mode.CHASE


func shout() -> void:
	shouts += 1


func chase() -> void:
	steps += 1
	if machine.ticks_in(self) >= 30:
		mode = Mode.ATTACK


func calm() -> void:
	calms += 1


func swing() -> void:
	swings += 1
	if swings % 10 == 0:
		machine.restart(self)
	if not sees:
		mode = Mode.PATROL
