class_name Pendulum
extends PendulumWeight

# Test-only: the root of pendulum.tscn, which PendulumMaker instantiates: two bobs on pins and a tag nested under it.
# Its tag is dragged into it in the Inspector, and it into the tag.

@export var tag: PendulumTag
var tag_ticks := 0


func _ready() -> void:
	Simulated.on(tick, _count)


func _count(_delta: float) -> void:
	if tag != null:
		tag_ticks = tag.ticks
