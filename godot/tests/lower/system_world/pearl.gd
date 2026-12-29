class_name Pearl
extends SimulatedIdentity


#@command @with_ownership
func tint(nacre_tone: int, core_tone: int) -> void:
	Events.tinted.emit(owner_id, nacre_tone, core_tone)
