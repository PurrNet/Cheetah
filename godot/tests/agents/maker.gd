class_name RigMaker
extends SimulatedIdentity

# Test-only: makes a scene with ways over a gap in it, here and turned as this is, and frees it as somebody is on the way to one

@export var span: PackedScene
@export var walker: RigWalker

var ticks := 0
var left := 10   # ticks of its last leg, till it's freed
var freed := 0   # ...in which
var made: RigSpan


#@simulate
func _make(_delta: float) -> void:
	ticks += 1
	if ticks == 5:
		var one := span.instantiate() as RigSpan
		one.position = position
		one.rotation = rotation
		one.walker = walker
		get_parent().add_child(one)
		made = one
	if walker.leg == 3 and made != null:
		left -= 1
		if left == 0:
			made.queue_free()
			freed = ticks
			made = null
