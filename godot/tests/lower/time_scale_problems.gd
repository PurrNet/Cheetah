class_name TimeScaleProblems
extends SimulatedIdentity


func _ready() -> void:
	Simulated.command(bad_low).with_sender()
	Simulated.command(bad_high).with_sender()


func bad_low(_sender: int) -> void:
	Match.time_scale = -1.0


func bad_high(_sender: int) -> void:
	Match.time_scale = 2.0
