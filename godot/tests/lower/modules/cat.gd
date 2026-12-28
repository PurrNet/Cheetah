class_name Cat
extends SimulatedIdentity

var nap := Dog.Cooldown.new()
var leash := Dog.Leash.new()
var purrs := Modules.Meter.new(0)


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	nap.step()
	purrs.add(Modules.twice(1))
	if nap.use():
		leash.step(self)
