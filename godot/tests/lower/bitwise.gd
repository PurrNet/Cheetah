class_name Seating
extends SimulatedIdentity

var seats := 0

func _ready() -> void:
	Simulated.on(tick, _step)

func _step(_delta: float) -> void:
	for i in range(4):
		if seats & (1 << i) == 0:
			seats |= 1 << i
	if 0 != seats ^ 3 and seats | 2 > 4:
		seats = seats | 1 ^ 2 & 4
	if seats & 1:
		seats = (seats | 1) & 3
	if not seats & 2 == 0:
		seats = seats >> 1
