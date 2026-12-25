class_name Wolf
extends SimulatedIdentity

var x := 0.0


func _ready() -> void:
	Simulated.on(tick, _prep)
	Simulated.on(tick, _chase).after(_prep).after(Player)
	Simulated.on(spawned, _howl)


func _prep(_delta: float) -> void:
	x += 1.0


func _chase(delta: float) -> void:
	x += delta * 2.0


func _howl() -> void:
	x = 2.0
