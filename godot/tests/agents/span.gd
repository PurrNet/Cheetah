class_name RigSpan
extends SimulatedIdentity

# Test-only: a scene that code makes, whose three ways over a gap are open in turn: its own, one under a node that's turned, and
# one on a body that moves

@export var plank: NavigationLink3D

var walker: RigWalker


#@simulate
func _turns(_delta: float) -> void:
	$Way.enabled = walker.leg == 0 or walker.leg == 3
	$Arm/Over.enabled = walker.leg == 1
	plank.enabled = walker.leg == 2
