@abstract
class_name Pickup
extends SimulatedIdentity

# Functions with no body, which each class under this one gives one (Godot 4.5's `@abstract`)

var taken := 0


@abstract func points() -> int


@abstract
func push(by: float) -> Vector3


@abstract func take(by: int) -> void


@abstract func _shown() -> void


#@simulate
func _count(_delta: float) -> void:
	taken += points()
	take(1)
	position += push(0.5)


func _process(_delta: float) -> void:
	_shown()
