## A class whose objects hold others of it, for packets_cases.gd: only one with a class_name can say so in a field
class_name PacketsLink
extends RefCounted

var number := 0
var next: PacketsLink


func _init(number_: int) -> void:
	number = number_
