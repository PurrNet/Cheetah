class_name Continued
extends SimulatedIdentity

# A line that goes on on the next one, `\` at its end, as GDScript allows

var total := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	total = 1 + \
		2 + \
		3
	if total > 5 and \
			total < 10:
		total += 1
