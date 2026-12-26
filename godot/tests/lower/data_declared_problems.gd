class_name Crate
extends SimulatedIdentity
# What can't be a data class, or hold or carry one

signal filled(with: Lid)

class Lid:
	var next: Lid
	var others: Array[Lid] = []
	var latch: Latch

class Latch:
	var on: Lid

class Deep extends Lid:
	var size := 1

class Picture extends Resource:
	var size := 1

class Busy:
	var size := 1
	func _init(of: int) -> void:
		size = maxi(of, 1)

var busy := Busy.new(3)


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	pass
