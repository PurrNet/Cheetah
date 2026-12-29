class_name RigIsland
extends SimulatedIdentity

# Test-only: ground with a region of its own, which nothing moves. In a scene code makes, it's where that puts it (rig.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
