class_name HeroSystems
extends SimulatedSystem


static func _ready() -> void:
	Simulated.on(Simulated.tick, tire).before(Stages.PHYSICS)
	Simulated.on(func(h: Hero): return h.damaged, hit)
	Simulated.local(func(h: Hero): return h.damaged, show)
	Simulated.changed("hp", count)


static func tire(h: Hero, input: Look) -> void:
	h.hp -= input.steps


static func hit(amount: int, h: Hero) -> void:
	h.hp -= amount


static func show(_amount: int, _h: Hero) -> void:
	pass


static func count(now: int, h: Hero) -> void:
	h.turn = now
