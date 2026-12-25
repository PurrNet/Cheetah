class_name CommandWrites
extends SimulatedIdentity

var score := 0

func _ready() -> void:
	Simulated.command(choose).with_sender()

func choose(_sender: int, mode: int) -> void:
	mode += 1
	_finish()

func _finish() -> void:
	score += 1
	score += 2

func _process(_delta: float) -> void:
	score += 3
