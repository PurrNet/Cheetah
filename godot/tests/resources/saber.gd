## A blade with more to it: a field that holds a blade may hold one of these
class_name RigSaber
extends RigBlade

@export var edge := 3


func strength() -> int:
	return super() * 10 + edge
