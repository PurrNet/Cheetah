class_name Child
extends Parent

# What inheritance doesn't lower: `super` of what no ancestor has. A helper written again that a parent's command calls does
# (a whole match's handler reading a parent's field lowers: global_node_state/)


func _ready() -> void:
	Simulated.on(early_spawned, _setup)


func heal() -> void:
	hp += 2


func _setup() -> void:
	super()
