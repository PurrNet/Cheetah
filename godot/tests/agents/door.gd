class_name RigDoor
extends SimulatedIdentity

# Test-only: a door that shuts and opens again, by a hole its obstacle cuts in the ground

@export var shuts := 100
@export var opens := 700

@onready var block: NavigationObstacle3D = $Block

var ticks := 0


#@simulate
func _swing(_delta: float) -> void:
	ticks += 1
	block.affect_navigation_mesh = ticks >= shuts and ticks < opens
