class_name NullOrNumber
extends SimulatedIdentity

# Only a node may be null in the match: a number that may be would read as 0

@export var near: Array[Node3D]
var seen := 0


#@simulate
func _step(_delta: float) -> void:
	var at = null if near.is_empty() else near.find(self)
	if at == null:
		seen += 1
	var place = near[0].position if not near.is_empty() else null
	if place != null and place.x <= 0.0:
		seen += 1
