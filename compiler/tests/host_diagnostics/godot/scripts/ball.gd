extends SimulatedIdentity3D
var x := 0
var speed := 1.0
func _ready() -> void:
	Simulated.on(Simulated.tick, _tick)
func _tick() -> void:
	if x < 0: _reset()
	speed = _slow(speed)
func _reset() -> void:
	Simulated.snap(self)
func _slow(speed: float) -> float:
	speed = speed * 0.5
	return speed
