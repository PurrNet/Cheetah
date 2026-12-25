class_name Base
extends SimulatedIdentity

enum Twin { A, B }
enum Phase { UP, DOWN }

signal alarm

var phase: Phase = Phase.UP
var twin: Twin = Twin.A
var count: int = 0

static var calm: StateMachine = (StateMachine.of(func(g): return g.phase)
	.state(Phase.UP, null, func(g): g.rest()))
static var fine: StateMachine = (StateMachine.of(func(g): return g.phase)
	.state(Phase.UP, null, func(g): g.rest())
	.state(Phase.DOWN, null, func(g): g.climb()))
static var bound: StateMachine = (StateMachine.of(func(g): return g.phase)
	.state(Phase.UP, func(g): g.shout()))


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(alarm, shout)


func _step(_delta: float) -> void:
	fine.run(self)
	bound.run(self)
	calm.run(self)


func rest() -> void:
	count += 1


func climb() -> void:
	count += 2


func shout() -> void:
	count += 5


func fine_Run() -> void:
	count = 0
