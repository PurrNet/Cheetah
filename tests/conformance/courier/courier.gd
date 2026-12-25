class_name Courier
extends SimulatedIdentity

var age: int = 0
var distance: int = 0
var speed: int = 0
var cargo: int = 0
var score: int = 0
var lap: int = 0
var boost: int = 0
var spent: int = 0
var digest: int = 0


func _ready() -> void:
	Simulated.on(tick, Tick)


func Tick(_delta: float) -> void:
	if age >= 1200:
		return
	age += 1
	var goal: int = 80 + (lap % 3) * 20
	if cargo == 0:
		speed += 1
	else:
		speed -= 1
	if speed > 4:
		speed = 4
	if speed < -4:
		speed = -4
	if age >= 240 and boost == 1 and cargo == 0 and spent == 0:
		speed = 12
		spent = 1
	distance += speed
	if distance >= goal:
		distance = goal
		speed = 0
		cargo = 1 + lap % 3
	if distance <= 0 and cargo > 0:
		distance = 0
		speed = 0
		score += cargo
		cargo = 0
		lap += 1
	digest = digest * 31 + distance + cargo * 128 + score * 512
