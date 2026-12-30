class_name Rules
extends SimulatedSystem


#@simulate
static func _step(_delta: float) -> void:
	for balloon: Balloon in Simulated.find_all(Balloon):
		lift(balloon)


# The balloon's own here, so what `lift` shows is of the balloon
#@simulate
static func _each(balloon: Balloon) -> void:
	lift(balloon)


# A system's function is of no node: it moves the one it's given
static func lift(node: Balloon) -> void:
	node.global_position = node.global_position + Vector3.UP
	node.position += node.basis * Vector3.UP
	node.position = node.to_global(Vector3.UP)
	node.rotation = Vector3(0, 1, 0)
	node.up += 1
	show_up(node)


static func show_up(node: Balloon) -> void:
	Simulated.view(func(): print(node.up, _FLAG.instantiate()))


# ...and it makes one beside the node it's given. One named `me` is a name as any
const SPARE := preload("res://balloon.tscn")
const _FLAG := preload("res://flag.tscn")   # (this machine's)


#@simulate
static func _spares(balloon: Balloon) -> void:
	spare_for(balloon)
	raise(balloon)


static func spare_for(node: Balloon) -> void:
	var spare := SPARE.instantiate() as Balloon
	node.add_child(spare)
	spare.up = node.up


static func raise(me: Balloon) -> void:
	me.up += 1
