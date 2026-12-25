class_name Herd
extends SimulatedSystem

# A node's helpers called for it, which use what the system's own code never names: its body, its animator


static func _ready() -> void:
	Simulated.on(Simulated.tick, _drive)


static func _drive(walker: Walker) -> void:
	if walker.walk():
		walker.tired += 1.0
	walker.show_speed()
