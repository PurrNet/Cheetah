class_name Runner
extends SimulatedIdentity

# Problems said in GDScript's words and at the line that has them

signal died
var seeker := 0
var speed := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(died, _on_died)


func _step(_delta: float) -> void:
	var move := Input.get_vector("nope_left", "nope_right", "nope_up", "nope_down")
	speed = move.x
	var wrong: Array[int] = Simulated.find_all(Runner)
	speed += Simulated.find_all(Runner).count(self)
	_on_died()
	var p := 0
	p = Simulated.find_all(Runner).size()
	Simulated.snap(seeker)


func _on_died() -> void:
	speed = 0.0
