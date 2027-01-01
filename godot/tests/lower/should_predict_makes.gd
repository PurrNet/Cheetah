class_name Hound
extends SimulatedCharacterBody3D

# A `#@should_predict` function makes lists, dictionaries and objects of its own, changes those as it likes and hands them
# to functions that do, and asks the match's physics. None of it is the match's

class Scent:
	var whose := 0
	var near := 3.0
	var at := Vector3.ZERO
	func is_of(player: int) -> bool:
		return whose == player

class Trail:
	var players: Array[int] = []
	var length := 0

var seen: Array[int] = []
var scents: Array[Scent] = []
var last_scent: Scent = null
var path: Array[Vector3] = []


#@simulate
func _sniff(_delta: float) -> void:
	seen.append(owner_id)
	path.append(global_position)
	last_scent = Scent.new()
	last_scent.whose = owner_id
	scents.append(last_scent)


#@should_predict
func _most_seen(player: int) -> bool:
	var times: Dictionary[int, int] = {}
	for who in seen:
		times[who] = times.get(who, 0) + 1
	times.erase(0)
	var most := 0
	for who in times:
		if most == 0 or times[who] > times[most]:
			most = who
	return most == player


#@should_predict
func _among(player: int) -> bool:
	for who in [owner_id, last_scent.whose if last_scent != null else 0]:
		if who == player:
			return true
	return false


#@should_predict
func _by_its_own(player: int) -> bool:
	var ids := seen.duplicate()
	ids.append(player)
	collect(ids, owner_id)
	var trail := Trail.new()
	trail.players = ids
	trail.players.append(player)
	trail.length = trail.players.size()
	return trail.length > 3 and player in ids


#@should_predict
func _by_a_scent(player: int) -> bool:
	var best := scent_of(player)
	best.near += 2.0
	best.at.x = 3.0
	var at := last_scent.at if last_scent else Vector3.ZERO
	at.y = 2.0
	return last_scent != null and last_scent.is_of(player) and best.at.distance_to(at) < best.near


#@should_predict
func _nearest_first(player: int) -> bool:
	var near: Array[Scent] = []
	for scent in scents:
		if scent.near < 9.0:
			near.append(scent)
	near.sort_custom(func(a: Scent, b: Scent) -> bool: return a.near < b.near)
	var steps: Array[Vector3] = path.duplicate()
	steps.append(global_position)
	steps[0].x = 3.0
	return not near.is_empty() and near[0].whose == player and steps.size() > 1


#@should_predict
func _by_sight(player: int) -> bool:
	var ball := SphereShape3D.new()
	ball.radius = 6.0
	var around := PhysicsShapeQueryParameters3D.new()
	around.shape = ball
	around.transform = global_transform
	for hit in get_world_3d().direct_space_state.intersect_shape(around):
		var other := hit.collider as Hound
		if other != null and other != self and other.owner_id == player:
			return true
	var ray := PhysicsRayQueryParameters3D.create(global_position, global_position + Vector3.FORWARD * 9.0)
	var ahead := get_world_3d().direct_space_state.intersect_ray(ray)
	return not ahead.is_empty() and ahead.collider is Hound


func collect(into: Array[int], who: int) -> void:
	into.append(who)


func scent_of(player: int) -> Scent:
	var made := Scent.new()
	made.whose = player
	return made
