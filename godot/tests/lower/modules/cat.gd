class_name Cat
extends SimulatedIdentity

var nap := Dog.Cooldown.new()
var leash := Dog.Leash.new()
var purrs := Modules.Meter.new(0)


#@simulate
func _step(_delta: float) -> void:
	nap.step()
	purrs.add(Modules.twice(1))
	if nap.use():
		leash.step(self)
