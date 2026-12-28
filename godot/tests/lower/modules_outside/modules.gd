class_name Modules
extends RefCounted


class Cooldown:
	var length := 1.0
	var left := 0.0


	func step() -> void:
		if left > 0.0:
			left -= Match.delta_time


	func use() -> bool:
		if left > 0.0:
			return false
		left = length
		return true
