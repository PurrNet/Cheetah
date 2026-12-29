class_name Avatar
extends SimulatedIdentity

# A headset, hands and a foot in the player's input, each a TrackedTransform: read, copied, made, and handed on

var head_at := Vector3.ZERO
var look := Quaternion.IDENTITY
var left_at := Vector3.ZERO
var foot_at := Vector3.ZERO


#@simulate
func _follow(delta: float, rig: Rig) -> void:
	position += quaternion * Vector3(rig.move.x, 0.0, rig.move.y) * delta
	head_at = position + quaternion * rig.head.position
	look = quaternion * rig.head.rotation
	left_at = in_world(rig.left_hand)
	var foot := rig.left_foot
	if rig.move.x > 0.0:
		foot = TrackedTransform.new(rig.head.position, rig.head.rotation)
	foot_at = foot.position


func in_world(hand: TrackedTransform) -> Vector3:
	return position + quaternion * hand.position
