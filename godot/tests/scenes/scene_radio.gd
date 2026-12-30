extends Node

# Test-only: a plain node of both levels, with the check many projects have on a music player: there is only one of it.
# A level whose old nodes are still there as it wakes has none.

static var instance: Node
static var heard := PackedStringArray()   # of every one of them, in order


func _ready() -> void:
	if is_instance_valid(instance) and instance != self:
		heard.append("too many")
		queue_free()
		return
	instance = self
	heard.append("ready" if get_tree().current_scene == owner else "ready in another scene")


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and instance == self:
		instance = null
		heard.append("gone")
