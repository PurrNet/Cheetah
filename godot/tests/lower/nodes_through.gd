class_name NodesThrough
extends SimulatedIdentity

# A node is set by whatever gives it: another node's field, a list's item, a function. So is a part of what its fields hold

const MADE := preload("res://nodes_through.tscn")
const KINDS := [preload("res://nodes_through.tscn"), preload("res://spawn_later.tscn")]

@export var target: NodesThrough
var hp := 0
var many: Array[NodesThrough]
var aim := Vector3.ZERO
var bag: Array[int]


#@simulate
func _fields(_delta: float) -> void:
	target.target.hp = 1
	self.target.hp = 2
	many[0].hp = 3
	many[0].target.hp += 4
	target.many[1].hp = 5
	(target as NodesThrough).target.hp = 6
	nearest().hp = 7
	target.target.aim.x = 8
	target.target.position = Vector3.ONE
	target.target.position.y = 9


#@simulate
func _parts(_delta: float) -> void:
	target.bag[0] = 1
	target.bag.append(2)
	target.bag[target.hp] += target.hp
	target.bag.append(many[1].hp)
	many[0].target.bag.sort()
	nearest().bag.erase(3)
	hp = target.bag.pop_back()
	if target.bag.pop_front() > 3:
		bag.append(target.bag[0])


# ...and so is one it has just made, with what is in its scene
#@simulate
func _made(_delta: float) -> void:
	var made := MADE.instantiate() as NodesThrough
	add_child(made)
	made.target.hp = 1
	made.bag.append(2)
	made.target.bag.append(3)
	var other := KINDS[hp].instantiate() as NodesThrough
	add_child(other)


func nearest() -> NodesThrough:
	return target
