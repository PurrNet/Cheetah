class_name Rules
extends SimulatedSystem

#@on(damaged)
static func a(_amount: int, h: Hero) -> void:
	h.hp += 1

#@on(Hero.gone)
static func b(h: Hero) -> void:
	h.hp += 1

#@simulate
func c(h: Hero) -> void:
	h.hp += 1

#@command @sender
static func d(_sender: int) -> void:
	pass
