class_name EverydayProblems
extends SimulatedIdentity

var hp := 3
var list: Array[int] = []
var full: bool:
	get:
		return hp == 3


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	full = true
	hit()
	hit(1, 2, 3)
	one()
	match [hp, 2]:
		[1]:
			hp = 1
		3:
			hp = 2
	match hp:
		[1, 2]:
			hp = 1
	match list:
		4:
			hp = 1
	both(list)


func hit(by: int, more := 1) -> void:
	hp -= by + more


func one(by: int) -> void:
	hp -= by


func both(to: Array[int]) -> void:
	to.append(1)
	to = []
