class_name Pearl
extends SimulatedIdentity


func _ready() -> void:
	Simulated.command(tint).with_ownership()


func tint(nacre_tone: int, core_tone: int) -> void:
	Events.tinted.emit(owner_id, nacre_tone, core_tone)
