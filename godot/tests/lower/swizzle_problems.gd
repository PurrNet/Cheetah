class_name Swizzled
extends SimulatedIdentity

# GDScript has no swizzles: each is refused with what to write

var v := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var a := v.xy
	v.xz = Vector2.ONE
	position.xy = Vector2(a.x, delta)
