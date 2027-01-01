extends SimulatedComponent

# Test-only: a view block of a component runs on the component, not on the node it's under

var ticks := 0
var _got := ""


#@simulate
func _count(_delta: float) -> void:
	ticks += 1
	if ticks != 10:
		return
	Simulated.view(func():
		var above := get_parent()
		_got = "%s of %s" % [name, above.name]
	)
