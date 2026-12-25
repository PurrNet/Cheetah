class_name Guard
extends SimulatedIdentity

# Captain writes `look` again, so Guard's tick is copied as Captain's: the machine is still Guard's, in Guard's component

enum Mode { PATROL, CHASE }

var mode: Mode = Mode.PATROL
var sees := false
var steps: int = 0

static var machine: StateMachine = (StateMachine.of(func(g): return g.mode)
	.state(Mode.PATROL, null, func(g): g.patrol())
	.state(Mode.CHASE, null, func(g): g.chase()))


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	look()
	machine.run(self)
	if machine.ticks_in(self) > 100:
		machine.restart(self)


func look() -> void:
	sees = steps > 3


func patrol() -> void:
	steps += 1
	if sees:
		mode = Mode.CHASE


func chase() -> void:
	if not sees:
		mode = Mode.PATROL
