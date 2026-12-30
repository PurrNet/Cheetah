class_name Fires
extends SimulatedSystem


#@simulate
static func douse(burning: Burning) -> void:
	if burning.ticks > 40:
		burning.queue_free()
