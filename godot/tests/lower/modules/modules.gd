class_name Modules
extends SimulatedIdentity

# A script of shared code, on no node
class Meter:
	var value := 0

	func _init(first: int) -> void:
		value = first

	func add(by: int) -> void:
		value += by


static func twice(of: int) -> int:
	return of * 2
