class_name ProbeSystems
extends SimulatedSystem

static var _static_hp := 0
static var _static_joins := 0
static var _observed_hp := 0
static var _predicted := 0
static var _confirmed := 0
static var _lost := 0

# Test-only: external static ECS systems ordering across Stages.TICK and Stages.PHYSICS, and multi-component
# queries over Probe + ProbeHealth.


static func _ready() -> void:
	Simulated.on(func(p: Probe): return p.poked, hit)
	Simulated.local(func(p: Probe): return p.poked, show)
	Simulated.verified(func(p: Probe): return p.poked, confirm)
	Simulated.local(func(h: ProbeHealth): return h.health_lost, show_loss)
	Simulated.local(Simulated.player_joined, _join)
	Simulated.changed_local("hp", _health)
	Simulated.on(Simulated.tick, step_one).before(Stages.TICK)
	Simulated.on(Simulated.tick, step_two).after(step_one)
	Simulated.on(Simulated.tick, step_post).after(Stages.PHYSICS)


static func step_one(p: Probe, h: ProbeHealth) -> void:
	p.order_trace = 1
	h.ticks_seen += 1
	if h.ticks_seen == 1:
		h.hp -= 5


static func step_two(p: Probe) -> void:
	if p.order_trace > 0:
		p.order_trace = p.order_trace * 10 + 2


static func step_post(p: Probe) -> void:
	if p.order_trace > 0:
		p.order_trace = p.order_trace * 10 + 3


static func _process(_delta: float, p: Probe, h: ProbeHealth) -> void:
	if p.alive:
		_static_hp = h.hp


static func _join(_player: int, p: Probe, h: ProbeHealth) -> void:
	if p.alive and h.alive:
		_static_joins += 1


static func _health(value: int, h: ProbeHealth) -> void:
	if h.alive:
		_observed_hp = value


static func hit(by: int, p: Probe, h: ProbeHealth) -> void:
	if h.hp > 0:
		p.system_poked += by


static func show(by: int, p: Probe, h: ProbeHealth) -> void:
	if p.alive and h.alive:
		_predicted += by


static func confirm(by: int, p: Probe) -> void:
	if p.alive:
		_confirmed += by


static func show_loss(amount: int, p: Probe, h: ProbeHealth) -> void:
	if p.alive and h.alive and h.get_parent() == p:
		_lost += amount
