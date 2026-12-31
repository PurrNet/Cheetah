class_name NeverNull
extends SimulatedIdentity
# What Godot never has null, asked if it is

enum Kind { SMALL, BIG }

var title: String
var gems: Array[int]
var bag: Dictionary[int, int]
var pups: Dictionary[int, NeverNull]
var speed: Vector3
var kind: Kind
var other: NeverNull
var seen := 0


func held() -> Array[int]:
	return gems


#@simulate
func _step(_delta: float) -> void:
	if title == null:
		seen += 1
	if gems != null:
		seen += 1
	if bag.get(3, -1) == null:
		seen += 1
	if null == speed:
		seen += 1
	if kind == null or seen == null:
		seen += 1
	if owner_id == null:
		seen += 1
	if other == null and pups.get(3) == null:
		seen += 1
	if held().pop_back() == null:
		seen += 1
