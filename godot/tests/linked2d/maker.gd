class_name LinkedMaker
extends SimulatedIdentity2D

# Test-only: makes car.tscn, turned a quarter, and gun.tscn, a node with no body.

@export var car_scene: PackedScene
@export var gun_scene: PackedScene

var ticks := 0
var guns := 0
var wheels := 0
var placements := 0


func _ready() -> void:
	Simulated.on(spawned, _placed)
	Simulated.on(tick, _step)


func _placed() -> void:
	placements += 1


func _step(_delta: float) -> void:
	ticks += 1
	guns = 0
	wheels = 0
	for gun: LinkedGun in Simulated.find_all(LinkedGun):
		guns += 1
	for wheel: LinkedWheel in Simulated.find_all(LinkedWheel):
		wheels += 1
	if ticks != 3:
		return
	var car := car_scene.instantiate() as LinkedCar
	car.position = Vector2(0, 1000)
	car.rotation = PI / 2
	car.ends = true
	add_sibling(car)
	var gun := gun_scene.instantiate() as LinkedGun
	gun.position = Vector2(300, 400)
	gun.rotation = 0.5
	add_sibling(gun)
