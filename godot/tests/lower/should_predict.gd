class_name Seeker
extends SimulatedRigidBody3D

# `#@should_predict`: a function asked of each node whether the machine of a player predicts it. It's the match's, so it
# reads what any tick may, it calls the script's own functions, and the match's other code calls it

enum Mode { WAIT, CHASE, FLEE }
const REACH := 12.5

@export var shown_from := 30.0
var mode := Mode.WAIT
var target := 0
var helpers: Array[int] = []
var hits: Dictionary[int, float] = {}
var leader: Seeker
var near_hit: bool:
	get: return target != 0
var wanted := false
static var hunted := 0


#@should_predict
func _chases_me(player: int) -> bool:
	return target == player


#@should_predict   # untyped, and asked of whoever `helpers` has
func is_helper(player) -> bool:
	return player in helpers and not near_hit


# Who sees it: by the camera of the player it's asked about
#@should_predict
func _is_seen(player: int) -> bool:
	var cam := PlayerCamera.of(player)
	assert(shown_from > 0.0, "nobody would see it")
	if not in_front(cam):
		print("behind ", player, " at ", cam.position)   # (a line in the log changes nothing)
		return false
	return cam.position.distance_to(global_position) < shown_from


#@should_predict
func _by_mode(player: int) -> bool:
	match mode:
		Mode.CHASE:
			return hits.get(player, 0.0) > 1.5
		Mode.FLEE:
			return true if player else false
		_:
			return player == hunted or leader != null and leader._chases_me(player)


# The nearest of its kind is this player's
#@should_predict
func _nearest_is_theirs(player: int) -> bool:
	var nearest: Seeker = null
	var far := REACH
	for other: Seeker in Simulated.find_all(Seeker):
		var away := other.linear_velocity.length() + absf(other.shown_from)
		if other != self and away < far:
			far = away
			nearest = other
	if nearest == null:
		return false
	return nearest.target == player


# An id is a player's where it isn't 0, as any number is true
#@should_predict
func _has_any(_player: int) -> bool:
	if not target:
		return false
	return target


# (Named as a handler is, and it's none)
#@should_predict
func _on_their_side(player: int) -> bool:
	return PlayerCamera.of(player).position.x * global_position.x > 0.0


func in_front(cam: PlayerCamera) -> bool:
	return (global_position - cam.position).dot(cam.rotation * Vector3.FORWARD) > 0.0


#@simulate
func _seek(_delta: float) -> void:
	wanted = _chases_me(owner_id) or is_helper(owner_id)
	if leader and leader._chases_me(owner_id):
		target = leader.target
