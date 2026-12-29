class_name Plot
extends SimulatedIdentity
# Rect2, Rect2i and AABB, each answer added to `said`. rects.answers has them, and is held to both sides as data.gd's are

const BOUNDS := Rect2(0, 0, 100, 50)
const ROOM := AABB(Vector3(0, 0, 0), Vector3(4, 3, 6))
const ZONES: Array[Rect2i] = [Rect2i(0, 0, 4, 4), Rect2i(4, 0, 2, 8)]

static var claimed := Rect2i(1, 1, 3, 3)

var said: Array[int] = []
var area := Rect2(Vector2(2, 3), Vector2(10, 6))
var cells: Rect2i
var box := AABB(Vector3(1, 0, 1), Vector3(2, 2, 2))
var spots: Array[Rect2] = [Rect2(0, 0, 1, 1), Rect2(5, 5, 2, 3)]
var rooms: Dictionary[String, Rect2i] = {"hall": Rect2i(0, 0, 9, 3)}


func flat(r: Rect2) -> int:
	return int(r.position.x * 10.0) * 1000 + int(r.position.y * 10.0) * 100 + int(r.size.x * 10.0) * 10 + int(r.size.y * 10.0)


func whole(r: Rect2i) -> int:
	return r.position.x * 1000 + r.position.y * 100 + r.size.x * 10 + r.size.y


func solid(b: AABB) -> int:
	return int((b.position.x * 100.0 + b.position.y * 10.0 + b.position.z) * 1000.0 + b.size.x * 100.0 + b.size.y * 10.0 + b.size.z)


func yes(answer: bool) -> int:
	return 1 if answer else 0


func wider(r: Rect2, by: float) -> Rect2:
	r.size.x += by
	return r


#@simulate
func _step(_delta: float) -> void:
	if not said.is_empty():
		return
	# Its corners, and the points on its edges
	said.append(int(area.end.x) * 100 + int(area.end.y))
	said.append(yes(area.has_point(Vector2(2, 3))) * 10 + yes(area.has_point(area.end)))
	said.append(yes(box.has_point(box.position)) * 10 + yes(box.has_point(box.end)))
	said.append(int(area.get_center().x * 10.0) + int(area.get_area()))
	# Changed in place, one that is in an array and in a dictionary too
	area.position += Vector2(1, 1)
	area.size.x = 4
	said.append(flat(area))
	area.end = Vector2(20, 20)
	said.append(flat(area))
	area.end.x -= 5.0
	said.append(flat(area))
	spots[1].position.x = 8.0
	spots[1].size = Vector2(1, 1)
	said.append(flat(spots[1]) + spots.size())
	rooms["hall"].size.y = 5
	said.append(whole(rooms["hall"]))
	rooms["den"] = Rect2i(9, 0, 2, 2)
	for name in rooms:
		said.append(whole(rooms[name]))
	claimed.position.x += 1
	said.append(whole(claimed))
	cells = Rect2i(Vector2i(1, 2), Vector2i(3, 5))
	said.append(whole(cells) + cells.get_area())
	# A copy is its own
	var mine := area
	mine.position = Vector2.ZERO
	said.append(flat(mine) * 2 + flat(area))
	said.append(flat(wider(area, 2.0)) + flat(area))
	# Side by side, over each other and apart
	var a := Rect2(0, 0, 4, 4)
	var b := Rect2(4, 0, 4, 4)
	said.append(yes(a.intersects(b)) * 10 + yes(a.intersects(b, true)))
	said.append(yes(a.encloses(Rect2(1, 1, 3, 3))) * 10 + yes(a.encloses(b)))
	said.append(flat(a.intersection(Rect2(2, 1, 9, 9))) + flat(a.intersection(b)))
	said.append(flat(a.merge(b)))
	said.append(flat(a.expand(Vector2(-1, 6))))
	said.append(flat(a.grow(1.5)) + flat(a.grow_individual(1, 2, 3, 4)))
	said.append(flat(a.grow_side(SIDE_RIGHT, 2)) + flat(a.grow_side(SIDE_TOP, 1)))
	said.append(flat(Rect2(4, 4, -3, -2).abs()) + yes(Rect2(0, 0, -1, 1).has_area()))
	said.append(yes(a == Rect2(0, 0, 4, 4)) * 100 + yes(a != b) * 10 + yes(a.is_equal_approx(b)))
	said.append(yes(spots.has(Rect2(0, 0, 1, 1))) * 10 + spots.find(Rect2(8, 5, 1, 1)))
	said.append(flat(Rect2(cells)) + whole(Rect2i(Rect2(1.7, -1.7, 3.9, 2.2))) + flat(Rect2()))
	# The whole numbers' own
	var c := Rect2i(0, 0, 5, 3)
	said.append(c.get_center().x * 10 + c.get_center().y)
	said.append(whole(c.merge(cells)) + whole(c.intersection(cells)) + yes(c.intersects(cells)))
	said.append(whole(c.grow(1)) + whole(c.expand(Vector2i(7, 7))) + whole(c.grow_individual(1, 0, 1, 0)))
	said.append(yes(c.has_point(Vector2i(4, 2))) * 10 + yes(c.has_point(Vector2i(5, 2))))
	said.append(whole(Rect2i(3, 3, -2, -1).abs()) + yes(c.encloses(Rect2i(1, 1, 1, 1))) + yes(c.has_area()))
	# Boxes
	var d := AABB(Vector3(3, 0, 0), Vector3(2, 5, 1))
	said.append(yes(box.intersects(d)) * 10 + yes(box.intersects(AABB(Vector3(2, 1, 2), Vector3.ONE))))
	said.append(solid(box.intersection(AABB(Vector3(2, 1, 2), Vector3(4, 4, 4)))) + solid(box.intersection(d)))
	said.append(solid(box.merge(d)))
	said.append(solid(box.expand(Vector3(0, 4, 1))) + solid(box.grow(1)))
	said.append(yes(ROOM.encloses(box)) * 10 + yes(box.encloses(ROOM)))
	said.append(int(d.get_volume()) * 100 + yes(d.has_volume()) * 10 + yes(AABB(Vector3.ZERO, Vector3(0, 1, 0)).has_surface()))
	said.append(d.get_longest_axis_index() * 100 + d.get_shortest_axis_index() * 10 + int(d.get_longest_axis_size() + d.get_shortest_axis_size()))
	said.append(int(d.get_longest_axis().y * 10.0 + d.get_shortest_axis().z))
	for i in 8:
		said.append(int(d.get_endpoint(i).x * 100.0 + d.get_endpoint(i).y * 10.0 + d.get_endpoint(i).z))
	said.append(int(d.get_support(Vector3(1, -1, 1)).x * 100.0 + d.get_support(Vector3(1, -1, 1)).z))
	said.append(solid(AABB(Vector3(2, 2, 2), Vector3(-1, -2, 1)).abs()) + int(box.get_center().x * 10.0))
	box.end = Vector3(9, 9, 9)
	box.end.y -= 2.0
	said.append(solid(box) + yes(box == AABB(box.position, box.size)))
	# Constants
	said.append(int(BOUNDS.end.x) + yes(Plot.BOUNDS.has_point(Vector2(99, 49))) + yes(ROOM.has_point(Vector3(4, 3, 6))))
	for zone in ZONES:
		said.append(whole(zone))
