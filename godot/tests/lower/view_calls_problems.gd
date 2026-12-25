class_name ViewCallProblems
extends SimulatedIdentity

# Each view call here is refused where it is registered, and each call below it where it is made

var hp := 10
var other: ViewCallProblems


func _ready() -> void:
	Simulated.view_call(_missing)
	Simulated.view_call(shown)
	Simulated.view_call(_says)
	Simulated.view_call(_untyped)
	Simulated.view_call(_holds)
	Simulated.view_call(_preset)
	Simulated.view_call(_takes)
	Simulated.view_call_verified(_takes)
	Simulated.view_call(_plays).after(_takes)
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	_takes()
	_takes(1, 2, 3)
	_takes("one")
	ViewCallProblems._takes(1)
	other._takes(1.5)


func shown() -> void:
	pass


func _says() -> int:
	return 1


func _untyped(amount) -> void:
	print(amount)


func _holds(items: Array[int]) -> void:
	print(items)


func _preset(amount: int = hp) -> void:
	print(amount)


func _takes(amount: int, loud := 1.0) -> void:
	print(amount, loud)


func _plays() -> void:
	pass
