class_name Brute
extends SimulatedIdentity

enum Mode { CALM, RAGE }

var mode: Mode = Mode.CALM
var count: int = 0
var other: Brute

static var untyped_field: StateMachine = (StateMachine.of(func(g): return g.count)
	.state(Mode.CALM, null, func(g): g.rest()))
static var with_argument: StateMachine = (StateMachine.of(func(g): return g.mode)
	.state(Mode.CALM, null, func(g): g.hit(2)))
static var not_a_state: StateMachine = (StateMachine.of(func(g): return g.mode)
	.state(3, null, func(g): g.rest()))
static var fine: StateMachine = (StateMachine.of(func(g): return g.mode)
	.state(Mode.CALM, null, func(g): g.rest())
	.state(Mode.RAGE, null, func(g): g.rest()))


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	fine.run(other)
	fine.reset(self)


func rest() -> void:
	count += 1


func hit(amount: int) -> void:
	count += amount
