@abstract
class_name Seen
extends SimulatedIdentity

# What each kind of these says of itself: `_is_theirs` is asked of every node of a class under this one, by its own
# function where it has one, and `close` of them all

var target := 0


#@should_predict
@abstract func _is_theirs(player: int) -> bool


#@should_predict
func close(player: int) -> bool:
	return target == player and ready()


func ready() -> bool:
	return true


# Where this node is, and where the player looks from
#@should_predict
func by_camera(player: int) -> bool:
	return global_position.distance_to(PlayerCamera.of(player).position) < 30.0
