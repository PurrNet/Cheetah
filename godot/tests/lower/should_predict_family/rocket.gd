class_name Rocket
extends Seen

var fuel := 3.0


# Above it in Seen: the attribute is its too
func _is_theirs(player: int) -> bool:
	return owner_id == player


# `close` is asked of a Rocket by this one
func ready() -> bool:
	return fuel > 1.0
