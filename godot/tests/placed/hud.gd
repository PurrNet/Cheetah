extends Label

@export var target: Duel.Player


func _process(_delta: float) -> void:
	text = "%d" % target.health
