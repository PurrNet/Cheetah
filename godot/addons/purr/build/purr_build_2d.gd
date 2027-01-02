## What the match has of Godot's 2D physics nodes, for the lowering (PurrLower, its 2D half): a body's kind and settings
## and its shapes as Box2D's, already in the body's own frame (its place and turn, no scale), a TileMapLayer's tiles as
## a static body's shapes (full square tiles as one surface), and a Joint2D's ends and settings. Box2D's world is in
## Godot's own units, pixels (PurrLower.PIXELS_PER_METER is what Box2D is told a meter is).
@tool
class_name PurrBuild2D
extends RefCounted


## {path, class, fields, parent, flat: true, position (Vector2), angle, scale (Vector2), body ({} for none)}; a Joint2D's
## {path, class, joint}; {} for a node the match hasn't.
static func describe(root: Node, node: Node2D, simulated: Dictionary, pointed := {}, has_component := false) -> Dictionary:
	if node is Joint2D:
		return _joint(root, node as Joint2D)
	var script := node.get_script() as Script
	var cls := ""
	var fields := {}
	if script and simulated.has(script.resource_path):
		for p in script.get_script_property_list():
			if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
				fields[p.name] = node.get(p.name)
		cls = PurrSchema.class_of(script)
	var put := place_of(root, node)
	var d := {"path": str(root.get_path_to(node)), "class": cls, "fields": fields, "links": _build().links(root, fields), "parent": "", "flat": true,
		"position": put.position, "angle": put.angle, "scale": put.scale}
	if node != root and absf(node.rotation) > 3.14:
		d["turned"] = node.rotation   # whole rounds and all, which `put` leaves out
	var tiles := _tiles(root, node as TileMapLayer) if node is TileMapLayer else {}
	if node is TileMapLayer:
		var its := PurrBuildTiles.describe(node as TileMapLayer, _frame(root, node).affine_inverse() * world_of(root, node))
		if not its.is_empty():
			d["tilemap"] = its
		if tiles.is_empty() and its.get("collides", false):   # It has nothing to collide with till a tile is put in it
			tiles = {"type": "Static", "layer": 1, "mask": 1, "shapes": [], "tiles": 0}
			if not pointed.has(node) and not has_component and cls == "":
				d["only"] = true
		if tiles.is_empty() and not pointed.has(node) and not has_component and cls == "":
			return {}
	if not tiles.is_empty():
		d["body"] = tiles
		d["carried"] = PurrLowerCarried.above(root, node, simulated, tiles, pointed)
		d["above"] = _build().above_in_match(root, node, simulated, pointed)
		return d
	var body := _body(root, node)
	var spawner := PurrLowerSpawner.is_spawner(node)
	var bare: bool = cls == "" and not has_component and body.get("type", "") in ["", "Area"] and not spawner
	if bare and not pointed.has(node):
		return {}
	d["body"] = body
	d["carried"] = PurrLowerCarried.above(root, node, simulated, body, pointed)
	if bare and body.is_empty():
		d["pointed"] = true
	if not body.is_empty():
		d["above"] = _build().above_in_match(root, node, simulated, pointed)
	if spawner:
		d["spawner"] = PurrLowerSpawner.describe(node, world_of(root, node), func(n: Node2D) -> Transform2D: return world_of(root, n))
	if (cls != "" or spawner or pointed.has(node) or has_component) and body.is_empty():
		d["parent"] = _build().above_in_match(root, node, simulated, pointed)
	if d.carried == "":
		d["apart"] = PurrLowerCarried.broken(root, node, d.parent)
	if body.is_empty():
		d["plain"] = PurrLowerPlain.describe(root, node, func(n: Node2D) -> Transform2D: return world_of(root, n))
	return d


## From a scene's frame to its root's own place and turn, which code that makes the scene sets
static func from_root(root: Node2D) -> Transform2D:
	return Transform2D(root.rotation, root.position).affine_inverse()


## A node or a joint as `describe` says, put from there
static func put_from(to_root: Transform2D, at: Dictionary) -> void:
	at.position = to_root * (at.position as Vector2)
	at.angle = float(at.angle) + to_root.get_rotation()
	if at.has("down"):
		at.down = to_root.basis_xform(at.down)


## A node's transform in the scene's root's frame (the scene isn't in the tree, so global_transform isn't there)
static func world_of(root: Node, node: Node2D) -> Transform2D:
	var t := node.transform
	while node != root and not node.top_level and node.get_parent() is Node2D:   # (Top Level: its own is the world's already)
		node = node.get_parent()
		t = node.transform * t
	return t


## Where a node is in its scene: {position, angle, scale}. Godot tells a mirrored one by its turn, as `global_rotation`
## does: half a turn, and its height below zero. A scene's root is as the Inspector has it instead, since what makes the
## scene turns it by `rotation`
static func place_of(root: Node, node: Node2D) -> Dictionary:
	if node == root:
		return {"position": node.position, "angle": node.rotation, "scale": node.scale}
	var t := world_of(root, node)
	return {"position": t.origin, "angle": t.get_rotation(), "scale": t.get_scale()}


# The frame Box2D's body has: the node's place and turn, no scale (Box2D's bodies have none: the shapes take it)
static func _frame(root: Node, node: Node2D) -> Transform2D:
	var put := place_of(root, node)
	return Transform2D(put.angle, put.position)


# A physics node as Box2D's body: its kind, its settings, its CollisionShape2D and CollisionPolygon2D children's shapes
static func _body(root: Node, node: Node2D) -> Dictionary:
	var b := {}
	if node is RigidBody2D:
		var r := node as RigidBody2D
		var damp := PurrBuild.dampings(r, "2d", 1.0)
		b = {"type": "Dynamic", "mass": r.mass, "gravity_scale": r.gravity_scale, "linear_damp": damp[0],
			"angular_damp": damp[1], "lock_rotation": r.lock_rotation, "can_sleep": r.can_sleep, "sleeping": r.sleeping,
			"velocity": r.linear_velocity, "spin": r.angular_velocity,
			"continuous": r.continuous_cd != RigidBody2D.CCD_MODE_DISABLED, "inertia": r.inertia,
			"custom_center": r.center_of_mass_mode == RigidBody2D.CENTER_OF_MASS_MODE_CUSTOM,
			"pushed": r.constant_force != Vector2.ZERO or r.constant_torque != 0.0}
		if r.freeze:
			b.type = "Static" if r.freeze_mode == RigidBody2D.FREEZE_MODE_STATIC else "Kinematic"
			if b.type == "Kinematic":
				b["synced"] = false   # Godot leaves its node where code put it, so the angles set stay
	elif node is CharacterBody2D:
		var c := node as CharacterBody2D
		b = {"type": "Character", "character": {"up": c.up_direction, "floor_max_angle": c.floor_max_angle,
			"snap": c.floor_snap_length, "stop_on_slope": c.floor_stop_on_slope, "margin": c.safe_margin,
			"slides": c.max_slides, "floating": c.motion_mode == CharacterBody2D.MOTION_MODE_FLOATING,
			"wall_min_slide": c.wall_min_slide_angle, "on_leave": c.platform_on_leave,
			"velocity": c.velocity}}
	elif node is AnimatableBody2D:
		b = {"type": "Kinematic", "animatable": true, "synced": (node as AnimatableBody2D).sync_to_physics, "belt": PurrLowerBelt.of(node)}
	elif node is StaticBody2D:
		b = {"type": "Static", "belt": PurrLowerBelt.of(node)}
	elif node is Area2D:
		b = {"type": "Area", "deaf": not (node as Area2D).monitoring}
	else:
		return {}
	var co := node as CollisionObject2D
	b["native_class"] = node.get_class()
	b["layer"] = co.collision_layer
	b["mask"] = co.collision_mask
	if node.get("rewind") == true or node.get("Rewind") == true:   # null on a body without the property, which bool() can't take
		b["rewind"] = true
	b["sleep_speed"] = float(ProjectSettings.get_setting("physics/2d/sleep_threshold_linear", 2.0))
	var material: PhysicsMaterial = node.get("physics_material_override") if "physics_material_override" in node else null
	var frame := _frame(root, node).affine_inverse()
	var above := frame * world_of(root, node)
	var shapes := []
	var shapes_off := []   # those disabled in the scene, which only code that names one can turn on (PurrLowerShape.link)
	for child in node.get_children():
		if not (child is CollisionShape2D or child is CollisionPolygon2D):
			continue
		var local := above * (child as Node2D).transform
		var made := []
		if child is CollisionShape2D:
			var c := child as CollisionShape2D
			if c.shape == null:
				continue
			made = shapes_of(c.shape, local, str(c.name))
			if c.one_way_collision and not node is Area2D:   # an area is entered from anywhere, as in Godot
				for s in made:
					s["one_way"] = _up_of(local, c)
		else:
			var p := child as CollisionPolygon2D
			if p.polygon.size() < 2:
				continue
			made = polygon_shapes(p.polygon, local, p.build_mode == CollisionPolygon2D.BUILD_SEGMENTS)
			if p.one_way_collision and not node is Area2D:
				for s in made:
					s["one_way"] = _up_of(local, p)
		var sized := PurrLowerShape.sized(child, child.shape if child is CollisionShape2D else null)
		sized.merge({"local": local, "above": above})
		for s in made:
			s["sized"] = sized
			PurrBuildFloors.rubs(s, material)
			s.merge({"node": str(child.name), "unique": child.unique_name_in_owner, "at": shapes.size() + shapes_off.size()})
			(shapes_off if child.disabled else shapes).append(s)
	b["shapes"] = shapes
	b["shapes_off"] = shapes_off
	return b


# Which way a one-way shape is solid from, as the angle from +Y (Box2D.OneWay's, whose up is +Y): against its node's One
# Way Collision Direction (Godot 4.7's; its +Y otherwise, and a tile's)
static func _up_of(local: Transform2D, shape: Node2D = null) -> float:
	var through = shape.get("one_way_collision_direction") if shape else null
	var way := local.basis_xform(through if through is Vector2 and through != Vector2.ZERO else Vector2.DOWN)
	return atan2(way.x + 0.0, -way.y)   # + 0.0: a -0.0 would make a half turn the other way about


## A Shape2D as Box2D's shapes, its points put through `local` (the shape node in its body's frame, scale and all):
## [{kind: Box (size, offset) / Circle (radius, offset) / Capsule (a, b, radius) / Polygon (points) / Segment (a, b) /
## Unsupported (class, path)}], each with its `area` (0 for a segment)
static func shapes_of(shape: Shape2D, local: Transform2D, name: String) -> Array:
	if shape is RectangleShape2D:
		var h := (shape as RectangleShape2D).size / 2.0
		var square := absf(local.x.y) < 1e-6 and absf(local.y.x) < 1e-6
		if square:
			var size := Vector2(absf(local.x.x), absf(local.y.y)) * h * 2.0
			return [{"kind": "Box", "size": size, "offset": local.origin, "area": size.x * size.y}]
		return polygon_shapes(PackedVector2Array([-h, Vector2(h.x, -h.y), h, Vector2(-h.x, h.y)]), local, false)
	if shape is CircleShape2D:
		var r: float = (shape as CircleShape2D).radius * maxf(local.x.length(), local.y.length())
		return [{"kind": "Circle", "radius": r, "offset": local.origin, "area": PI * r * r}]
	if shape is CapsuleShape2D:
		var c := shape as CapsuleShape2D
		var half := maxf(c.height / 2.0 - c.radius, 0.0)
		var r: float = c.radius * local.x.length()
		var a := local * Vector2(0.0, -half)
		var b := local * Vector2(0.0, half)
		if a.distance_to(b) < 1e-4:
			return [{"kind": "Circle", "radius": r, "offset": local.origin, "area": PI * r * r}]
		return [{"kind": "Capsule", "a": a, "b": b, "radius": r, "area": PI * r * r + 2.0 * r * a.distance_to(b)}]
	if shape is ConvexPolygonShape2D:
		return polygon_shapes((shape as ConvexPolygonShape2D).points, local, false)
	if shape is ConcavePolygonShape2D:
		var s := (shape as ConcavePolygonShape2D).segments
		var out := []
		for i in range(0, s.size() - 1, 2):
			out.append({"kind": "Segment", "a": local * s[i], "b": local * s[i + 1], "area": 0.0})
		return out
	if shape is SegmentShape2D:
		var g := shape as SegmentShape2D
		return [{"kind": "Segment", "a": local * g.a, "b": local * g.b, "area": 0.0}]
	return [{"kind": "Unsupported", "class": shape.get_class(), "path": name}]


## A polygon's points as Box2D's polygons (`segments`: its edges, the last back to the first, as Segments): cut into
## convex pieces (Godot's own decomposition, as a CollisionPolygon2D's solids are) and each piece into fans of no more
## than Box2D's 8 points, each put through `local`
static func polygon_shapes(points: PackedVector2Array, local: Transform2D, segments: bool) -> Array:
	var out := []
	if segments:
		for i in points.size():
			out.append({"kind": "Segment", "a": local * points[i], "b": local * points[(i + 1) % points.size()], "area": 0.0})
		return out
	var pieces: Array = [points] if _convex(points) else Geometry2D.decompose_polygon_in_convex(points)
	for piece in pieces:
		var p: PackedVector2Array = piece
		var at := 1
		while at < p.size() - 1:
			var fan := PackedVector2Array([p[0]])
			var end := mini(at + 7, p.size())
			for i in range(at, end):
				fan.append(p[i])
			at = end - 1
			if fan.size() >= 3:
				var placed := []
				for v in fan:
					placed.append(local * v)
				out.append({"kind": "Polygon", "points": placed, "area": absf(_area(placed))})
			if end >= p.size():
				break
	return out


static func _convex(p: PackedVector2Array) -> bool:
	if p.size() < 3:
		return false
	var sign := 0.0
	for i in p.size():
		var a := p[i]
		var b := p[(i + 1) % p.size()]
		var c := p[(i + 2) % p.size()]
		var z := (b - a).cross(c - b)
		if absf(z) < 1e-9:
			continue
		if sign == 0.0:
			sign = signf(z)
		elif signf(z) != sign:
			return false
	return sign != 0.0


static func _area(points: Array) -> float:
	var s := 0.0
	for i in points.size():
		var a: Vector2 = points[i]
		var b: Vector2 = points[(i + 1) % points.size()]
		s += a.cross(b)
	return s / 2.0


# A TileMapLayer's tiles, a static body: each tile's collision polygons where the TileSet puts them, and the tiles whose
# one polygon is their whole square as one surface: the outline about them, so nothing catches between two that lie flat,
# and boxes for their inside. The body is on the first of the TileSet's physics layers with a tile here. The shapes of
# another say its collision layer and mask themselves: Godot has one node to touch and to leave, whatever they are on. So do
# those of a tile with a Linear Velocity say that.
# {} where it collides with nothing.
static func _tiles(root: Node, layer: TileMapLayer) -> Dictionary:
	var set := layer.tile_set
	if set == null or not layer.enabled or not layer.collision_enabled:
		return {}
	var frame := _frame(root, layer)
	var local := frame.affine_inverse() * world_of(root, layer)
	var size := Vector2(set.tile_size)
	var square := set.tile_shape == TileSet.TILE_SHAPE_SQUARE
	var out := {}
	for l in set.get_physics_layers_count():
		var full := {}   # Vector2i: how fast it carries what's on it, a tile whose collision is its whole square
		var ledges := {}   # ...and one-way, by [row, how fast]: merged along it only, since each row is stood on from above
		var shapes := []
		var tiles := 0
		for cell in layer.get_used_cells():
			var td := layer.get_cell_tile_data(cell)
			if td == null:
				continue
			var count := td.get_collision_polygons_count(l)
			if count == 0:
				continue
			tiles += 1
			var alt := layer.get_cell_alternative_tile(cell)
			var center := layer.map_to_local(cell)
			var speed := td.get_constant_linear_velocity(l)
			for i in count:
				var points := _transformed(td.get_collision_polygon_points(l, i), alt)
				var one_way := td.is_collision_polygon_one_way(l, i)
				if square and count == 1 and _whole(points, size):
					if one_way:
						ledges.get_or_add([cell.y, speed], {})[cell] = true
					else:
						full[cell] = speed
					continue
				var moved := PackedVector2Array()
				for p in points:
					moved.append(center + p)
				for s in polygon_shapes(moved, local, false):
					if one_way:
						s["one_way"] = _up_of(local)
					shapes.append(_carrying(s, speed))
		if tiles == 0:
			continue
		var merged := []
		var corner := layer.map_to_local(Vector2i.ZERO) - size / 2.0   # ...of the cell at 0, 0
		for r in inside_cells(full):
			merged.append_array(shapes_of(_rect(r.size * size), local * Transform2D(0.0, corner + r.get_center() * size), "tiles"))
		for run: Dictionary in outline_runs(full):
			var points := []
			for p in run.points:
				points.append(local * (corner + Vector2(p) * size))
			if local.determinant() < 0.0:
				points.reverse()   # Mirrored: the solid is on the left still
			merged.append(_carrying({"kind": "Chain", "points": points, "area": 0.0, "loop": run.loop}, run.of))
		for ledge: Array in ledges:
			for r in merge_cells(ledges[ledge]):
				for s in shapes_of(_rect(Vector2(r.w, r.h) * size), local * Transform2D(0.0, corner + (Vector2(r.x, r.y) + Vector2(r.w, r.h) / 2.0) * size), "tiles"):
					s["one_way"] = _up_of(local)
					merged.append(_carrying(s, ledge[1]))
		shapes = merged + shapes
		var material: PhysicsMaterial = set.get_physics_layer_physics_material(l)
		for s in shapes:
			PurrBuildFloors.rubs(s, material)
		var on := {"layer": set.get_physics_layer_collision_layer(l), "mask": set.get_physics_layer_collision_mask(l)}
		if out.is_empty():
			out = {"type": "Static", "shapes": shapes, "tiles": tiles}
			out.merge(on)
			continue
		if on.layer != out.layer or on.mask != out.mask:
			for s: Dictionary in shapes:
				s.merge(on)
		out.shapes.append_array(shapes)
		out.tiles += tiles
	return out


# A tile's shape, and how fast it carries what's on it
static func _carrying(shape: Dictionary, speed: Vector2) -> Dictionary:
	if speed != Vector2.ZERO:
		shape["belt"] = {"velocity": speed, "spin": 0.0}
	return shape


static func _rect(size: Vector2) -> RectangleShape2D:
	var r := RectangleShape2D.new()
	r.size = size
	return r


# A tile's polygon as the cell's alternative turns it: transposed, then flipped (TileSetAtlasSource's TRANSFORM_ bits)
static func _transformed(points: PackedVector2Array, alt: int) -> PackedVector2Array:
	var out := PackedVector2Array()
	for p in points:
		var v := p
		if alt & TileSetAtlasSource.TRANSFORM_TRANSPOSE:
			v = Vector2(v.y, v.x)
		if alt & TileSetAtlasSource.TRANSFORM_FLIP_H:
			v.x = -v.x
		if alt & TileSetAtlasSource.TRANSFORM_FLIP_V:
			v.y = -v.y
		out.append(v)
	return out


# Whether a tile's polygon is its whole square: four corners at half the tile's size from its middle
static func _whole(points: PackedVector2Array, size: Vector2) -> bool:
	if points.size() != 4:
		return false
	for p in points:
		if not (is_equal_approx(absf(p.x), size.x / 2.0) and is_equal_approx(absf(p.y), size.y / 2.0)):
			return false
	var corners := {}
	for p in points:
		corners[Vector2i(signi(int(signf(p.x))), signi(int(signf(p.y))))] = true
	return corners.size() == 4


## Cells merged into rectangles: each row's runs of cells side by side, and a run with the same one in the row below
## made one rectangle with it. [{x, y, w, h}] in cells, in the order they're found (by row, then column)
static func merge_cells(cells: Dictionary) -> Array:
	var rows := {}
	for c in cells:
		var v: Vector2i = c
		if not rows.has(v.y):
			rows[v.y] = []
		rows[v.y].append(v.x)
	var ys := rows.keys()
	ys.sort()
	var out := []
	var open := {}   # "x:w" of the row above: its rectangle
	for y in ys:
		var xs: Array = rows[y]
		xs.sort()
		var runs := []
		var start: int = xs[0]
		var last: int = xs[0]
		for i in range(1, xs.size()):
			if xs[i] != last + 1:
				runs.append([start, last - start + 1])
				start = xs[i]
			last = xs[i]
		runs.append([start, last - start + 1])
		var now := {}
		for run in runs:
			var key := "%d:%d" % run
			var r: Dictionary = open.get(key, {})
			if not r.is_empty() and r.y + r.h == y:
				r.h += 1
			else:
				r = {"x": run[0], "y": y, "w": run[1], "h": 1}
				out.append(r)
			now[key] = r
		open = now
	return out


## The outlines of the cells, each a loop of the grid's corners with the solid on its left (as Box2D's chains want it, by
## the numbers: y goes down here). Cells that meet at a corner alone are apart. An outline round cells of more than one value
## is a run for each: Box2D has an open chain go straight on past its ends, so that what slides over the seam feels none.
## [{points, loop, of (its cells' value)}]
static func outline_runs(cells: Dictionary) -> Array:
	var out := []
	for loop: Array in _outlines(cells):
		var starts := range(loop.size()).filter(func(i: int) -> bool: return loop[i][1] != loop[i - 1][1])
		if starts.is_empty():
			out.append({"points": loop.map(func(p: Array) -> Vector2i: return p[0]), "loop": true, "of": loop[0][1]})
		for k in starts.size():
			var end: int = starts[k + 1] if k + 1 < starts.size() else starts[0] + loop.size()
			out.append({"points": range(starts[k], end + 1).map(func(i: int) -> Vector2i: return loop[i % loop.size()][0]), "loop": false, "of": loop[starts[k]][1]})
	return out


# ...each as its corners, and where the value goes over into another: [the point, the value of the cell from there on]
static func _outlines(cells: Dictionary) -> Array:
	# The sides of a cell, by the way they go: right along its low y, on along its high x, back, and up its low x
	const STEP: Array[Vector2i] = [Vector2i(1, 0), Vector2i(0, 1), Vector2i(-1, 0), Vector2i(0, -1)]
	const OUT: Array[Vector2i] = [Vector2i(0, -1), Vector2i(1, 0), Vector2i(0, 1), Vector2i(-1, 0)]
	const CORNER: Array[Vector2i] = [Vector2i(0, 0), Vector2i(1, 0), Vector2i(1, 1), Vector2i(0, 1)]
	var order := cells.keys()
	order.sort()
	var seen := {}   # Vector3i(cell, side)
	var loops := []
	for start: Vector2i in order:
		for first in 4:
			if cells.has(start + OUT[first]) or seen.has(Vector3i(start.x, start.y, first)):
				continue
			var cell := start
			var side := first
			var from := -1   # The way the side before went
			var loop := []
			while not seen.has(Vector3i(cell.x, cell.y, side)):
				seen[Vector3i(cell.x, cell.y, side)] = true
				if side != from or cells[cell] != loop[-1][1]:
					loop.append([cell + CORNER[side], cells[cell]])
				from = side
				var next := cell + STEP[side]
				if not cells.has(next):
					side = (side + 1) % 4   # Round this cell's corner
				elif not cells.has(next + OUT[side]):
					cell = next   # On along the next cell
				else:   # Into the cell that stands in the way
					cell = next + OUT[side]
					side = (side + 3) % 4
			if from == first and loop[-1][1] == loop[0][1]:
				loop.pop_front()   # It began in the middle of a side
			loops.append(loop)
	return loops


## How much of a tile the boxes inside an outline keep from it
const INSET := 0.25


## The solid of the cells with INSET of a cell taken off all round, as few rectangles, in cells: between neighbours there
## is no gap, so all of the inside is solid.
static func inside_cells(cells: Dictionary) -> Array[Rect2]:
	# A finer grid: a cell's middle at each even place, and at each odd one what joins it to the next
	var fine := {}
	for cell: Vector2i in cells:
		fine[cell * 2] = true
		var right := cells.has(cell + Vector2i(1, 0))
		var under := cells.has(cell + Vector2i(0, 1))
		if right:
			fine[cell * 2 + Vector2i(1, 0)] = true
		if under:
			fine[cell * 2 + Vector2i(0, 1)] = true
		if right and under and cells.has(cell + Vector2i(1, 1)):
			fine[cell * 2 + Vector2i(1, 1)] = true
	var from := func(i: int) -> float: return (i >> 1) + (1.0 - INSET if i & 1 else INSET)
	var out: Array[Rect2] = []
	for r in merge_cells(fine):
		var at := Vector2(from.call(r.x), from.call(r.y))
		out.append(Rect2(at, Vector2(from.call(r.x + r.w), from.call(r.y + r.h)) - at))
	return out


# A Joint2D as the match has it: {path, class: "", joint: {kind, a, b (paths from the root, "" for the world),
# position, angle (its frame in the scene), collide, and its settings}}, flat
static func _joint(root: Node, j: Joint2D) -> Dictionary:
	var t := world_of(root, j)
	var d := {"kind": "", "a": _end(root, j, j.node_a), "b": _end(root, j, j.node_b), "position": t.origin,
		"angle": t.get_rotation(), "down": t.y.normalized(), "collide": not j.disable_collision, "flat": true}
	if j is PinJoint2D:
		var p := j as PinJoint2D
		d.kind = "Pin"
		d["softness"] = p.softness
		d["limit"] = p.angular_limit_enabled
		d["lower"] = p.angular_limit_lower
		d["upper"] = p.angular_limit_upper
		d["motor"] = p.motor_enabled
		d["speed"] = p.motor_target_velocity
	elif j is GrooveJoint2D:
		var g := j as GrooveJoint2D
		d.kind = "Groove"
		d["length"] = g.length * t.y.length()
		d["offset"] = g.initial_offset * t.y.length()
	elif j is DampedSpringJoint2D:
		var s := j as DampedSpringJoint2D
		d.kind = "DampedSpring"
		d["length"] = s.length * t.y.length()
		d["rest"] = s.rest_length * t.y.length()
		d["stiffness"] = s.stiffness
		d["damping"] = s.damping
	else:
		d.kind = j.get_class()
	return {"path": str(root.get_path_to(j)), "class": "", "joint": d}


static func _end(root: Node, j: Joint2D, path: NodePath) -> String:
	if path.is_empty():
		return ""
	var n := j.get_node_or_null(path)
	return str(root.get_path_to(n)) if n else "?" + str(path)


# PurrBuild, which isn't named here: it names this class, and a cycle of names leaks both scripts at exit
static func _build() -> Script:
	return load("res://addons/purr/build/purr_build.gd")
