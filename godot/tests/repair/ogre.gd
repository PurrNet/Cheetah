class_name RepairOgre
extends SimulatedIdentity

# Test-only: what a component burns (burning.gd), and what takes components off itself.

@export var burning: RepairBurning
@export var dazed: RepairDazed
@export var quenches := 0
var ticks := 0
var health := 100
var lit := false


#@simulate
func _live(_delta: float) -> void:
	ticks += 1
	lit = burning != null
	if burning and quenches > 0 and burning.ticks == quenches:
		burning.queue_free()
	if ticks == 25 and dazed != null:
		dazed.queue_free()
