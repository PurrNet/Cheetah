class_name Dog
extends SimulatedIdentity

# Classes with methods that other scripts use too, one of them handed the node it's on, of whatever class
class Cooldown:
	var length := 1.0
	var left := 0.0
	var uses := 0

	func step() -> void:
		if left > 0.0:
			left -= Match.delta_time

	func use() -> bool:
		if left > 0.0:
			return false
		left = length
		return true

	func scratch(times: int) -> int:
		uses += times
		return uses

class Leash:
	var pull := Cooldown.new()
	var last: SimulatedIdentity
	var home := Vector3.ZERO
	var pulls := 0
	var meter := Modules.Meter.new(2)   # its script is read after this one

	func step(on: SimulatedIdentity) -> void:
		pull.step()
		if not pull.use():
			return
		last = on
		pulls += 1
		if pulls == 1:
			home = on.global_position
		on.position.y += 1.0
		if on is Dog:
			(on as Dog).pulled += 1
		if pulls > 9:
			on.queue_free()

var bark := Cooldown.new()
var tricks: Array[Cooldown] = []
var by_name: Dictionary[String, Cooldown] = {}
var leash := Leash.new()
var pulled := 0
var barks := 0
var at := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	bark.step()
	if bark.use():
		barks += 1
	# One in an array is taken out for each line that changes it, and after what the line hands it is worked out
	for trick in tricks:
		trick.step()
		if trick.scratch(1) > 3:
			trick.use()
			trick.scratch(trick.scratch(-3))
	var held := tricks[at + 1]
	held.step()
	held.step()
	if by_name.has("roll"):
		by_name["roll"].scratch(by_name["roll"].scratch(1))
	leash.step(self)
