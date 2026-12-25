class_name Zone
extends SimulatedArea2D

# Counts bodies that enter and leave it, with body_entered and body_exited.

var entered := 0
var exited := 0
var inside := 0


func _ready() -> void:
	Simulated.on(body_entered, _entered)
	Simulated.on(body_exited, _exited)


func _entered(_body: Node2D) -> void:
	entered += 1
	inside += 1


func _exited(_body: Node2D) -> void:
	exited += 1
	inside -= 1


# Every frame on this machine: brighter while something is inside
func _process(_delta: float) -> void:
	var drawn := get_node_or_null("Look") as Polygon2D
	if drawn:
		drawn.color = Color(0.3, 0.8, 1.0, 0.45 if inside > 0 else 0.2)
