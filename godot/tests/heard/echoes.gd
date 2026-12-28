class_name Echoes
extends SimulatedSystem

# Test-only: changes each caller's echo (echo.gd) every tick


#@simulate
static func step(echo: Echo) -> void:
	echo.beat += 100
