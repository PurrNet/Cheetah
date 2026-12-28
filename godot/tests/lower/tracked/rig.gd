class_name Rig
extends SimulatedInput

var head := TrackedTransform.new()
var left_hand: TrackedTransform
#@precision(0.001)
var right_hand := TrackedTransform.new(Vector3(0.2, 1.0, -0.3))
#@precision(0.01)
#@dont_extrapolate
var left_foot := TrackedTransform.new()
var move := Vector2.ZERO
