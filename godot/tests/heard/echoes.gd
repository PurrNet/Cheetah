class_name Echoes
extends SimulatedSystem

# Test-only: changes each caller's echo (echo.gd) every tick


static func _ready() -> void:
	Simulated.on(Simulated.tick, step)


static func step(echo: Echo) -> void:
	echo.beat += 100
