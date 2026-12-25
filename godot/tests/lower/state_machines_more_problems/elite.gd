class_name Elite
extends Base

enum Stance { LOW, HIGH }

var stance: Stance = Stance.LOW

static var inherited_field: StateMachine = (StateMachine.of(func(g): return g.twin)
	.state(Twin.A, null, func(g): g.rest()))
static var inherited_function: StateMachine = (StateMachine.of(func(g): return g.stance)
	.state(Stance.LOW, null, func(g): g.rest()))


func _ready() -> void:
	Simulated.on(tick, _push)


func _push(_delta: float) -> void:
	calm.run(self)
	inherited_function.run(self)


func climb() -> void:
	count += 3
