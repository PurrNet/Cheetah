## What the match shows of who it tells the way, for this machine's own code that asks one: a PurrNavigationAgent3D's reads,
## in GDScript (purr_navigation_agent_3d.gd) and C# (csharp/Api/PurrNavigationAgent3D.cs) alike. Where it stands and its path
## are in the space of the ground it's on (packages/navigation/walker.purr), and are given in the world.
extends "res://addons/purr/runtime/part_shown.gd"


func _init(runner: Node) -> void:
	super(runner, "Navigation.Follower")


## Whether the match shows the node `agent` is a child of, with its agent
func shows(agent: Node) -> bool:
	return _field(agent, "pathDesired") != null


func _whose() -> String:
	return "PurrNavigationAgent3D, which the match tells the way"


## One of its settings, by the package's name for it (`sight.range`), or `own` where the match shows none
func setting(agent: Node, field: String, own: Variant) -> Variant:
	var now = _field(agent, field.get_slice(".", 0))
	return own if now == null else now if not field.contains(".") else now[field.get_slice(".", 1)]


func layers(agent: Node, own: int) -> int:
	var way = _field(agent, "way")
	return int(way.mask) & 0xFFFFFFFF if way != null else own


func target(agent: Node) -> Vector3:
	var way = _field(agent, "way")
	return _vector(way.destination) if way != null else Vector3.ZERO


func wanted(agent: Node) -> Vector3:
	var now = _field(agent, "velocity")
	return _vector(now) if now != null else Vector3.ZERO


## How it's to go, null where nothing in the match hears of that this tick (Navigation.Computed)
func safe(agent: Node) -> Variant:
	return _vector(_field(agent, "safe")) if setting(agent, "avoids", false) or setting(agent, "moved", false) else null


## Every corner of its path in the world, those it passed too
func path(agent: Node) -> PackedVector3Array:
	var out := PackedVector3Array()
	var way = _field(agent, "way")
	if way == null or not way.route.any:
		return out
	var turned := _turn(way.groundRotation)
	var from := _vector(way.groundPosition)
	for corner in way.route.corners:
		out.append(turned * _vector(corner) + from)
	return out


## Which of them it goes to now
func index(agent: Node) -> int:
	var way = _field(agent, "way")
	return int(way.route.next) if way != null and way.route.any else 0


## A corner of its path as high as its node is to be, `last` or the next, and where its node is with no path
func place(agent: Node, last: bool) -> Vector3:
	var corners := path(agent)
	if corners.is_empty():
		return Vector3.ZERO if last or not agent.get_parent() is Node3D else (agent.get_parent() as Node3D).global_position
	return corners[-1 if last else index(agent)] - Vector3(0, setting(agent, "heightOffset", 0.0), 0)


func finished(agent: Node) -> bool:
	return setting(agent, "finished", true)


func reached(agent: Node) -> bool:
	return setting(agent, "reached", false)


func reachable(agent: Node) -> bool:
	return setting(agent, "targetDesired", 1.0) >= place(agent, true).distance_to(target(agent))


func distance(agent: Node) -> float:
	return (agent.get_parent() as Node3D).global_position.distance_to(target(agent)) if agent.get_parent() is Node3D else 0.0


# A view's vectors as Godot's: the extension gives a field of a component as one, and one in a struct or a list as it has them
static func _vector(v: Variant) -> Vector3:
	return v if v is Vector3 else Vector3(v[0], v[1], v[2]) if v is Array or v is PackedFloat32Array else Vector3(v.x, v.y, v.z)


static func _turn(q: Variant) -> Quaternion:
	if q is Quaternion:
		return q
	if q is Dictionary and q.has("value"):
		q = q.value
	return Quaternion(q.x, q.y, q.z, q.w)
