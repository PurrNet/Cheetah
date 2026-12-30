class_name RigFlyer
extends SimulatedIdentity

# Test-only: what riders.gd's static functions fly, by the velocity its agent hands back

@export var to: Vector3

var flown := 0
var trail: Array[Vector3] = []
