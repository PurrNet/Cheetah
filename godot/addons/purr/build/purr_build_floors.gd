## A 3D scene's collision shapes that are no CollisionShape3D's, as PurrBuild reads them: a CollisionPolygon3D's, and the
## static body Godot itself makes of a CSG shape that uses collision and of a GridMap (docs/pages/physics.md)
@tool
class_name PurrBuildFloors
extends RefCounted


## A Shape3D as the build has one: {kind, and its sizes, points, faces or heights}
static func shape(of: Shape3D) -> Dictionary:
	if of is BoxShape3D:
		return {"kind": "Box", "size": (of as BoxShape3D).size}
	if of is SphereShape3D:
		return {"kind": "Sphere", "radius": (of as SphereShape3D).radius}
	if of is CapsuleShape3D:
		return {"kind": "Capsule", "radius": (of as CapsuleShape3D).radius, "height": (of as CapsuleShape3D).height}
	if of is ConvexPolygonShape3D:
		return {"kind": "Hull", "points": Array((of as ConvexPolygonShape3D).points)}
	if of is CylinderShape3D:
		# Box3D has no cylinder: a hull of its two rims, 16 points each
		var cy := of as CylinderShape3D
		var points := []
		for i in 16:
			var a := TAU * i / 16.0
			for y in [-cy.height / 2.0, cy.height / 2.0]:
				points.append(Vector3(cos(a) * cy.radius, y, sin(a) * cy.radius))
		return {"kind": "Hull", "points": points}
	if of is ConcavePolygonShape3D:
		var mesh := {"kind": "Mesh", "faces": (of as ConcavePolygonShape3D).get_faces()}
		if (of as ConcavePolygonShape3D).backface_collision:   # (only the front of a face is met in the match: PurrBuild._unplayed_backs)
			mesh["backs"] = true
		return mesh
	if of is HeightMapShape3D:
		var h := of as HeightMapShape3D
		return {"kind": "HeightField", "columns": h.map_width, "rows": h.map_depth, "heights": h.map_data}
	return {"kind": "Unsupported", "class": of.get_class()}


## ...where a transform puts it. Its scale and turn as its basis has them, which go together where it's mirrored
static func placed(of: Dictionary, at: Transform3D) -> Dictionary:
	return of.merged({"offset": at.origin, "rotation": at.basis.get_rotation_quaternion(), "scale": at.basis.get_scale()})


## What a shape's body rubs and bounces with, in 3D and 2D: its PhysicsMaterial's, and without one what Godot has, a Friction of 1
static func rubs(of: Dictionary, material: PhysicsMaterial) -> void:
	of["friction"] = material.friction if material else 1.0
	if material and material.bounce != 0.0:
		of["bounce"] = material.bounce
	if material and (material.rough or material.absorbent):
		of["mixing"] = [material.rough, material.absorbent]


## ...and what says its Rough and Absorbent, one of the components of the shape's entity: none where neither is on
static func mixing(of: Dictionary, box: String) -> Array:
	if not of.has("mixing"):
		return []
	var says := PackedStringArray()
	if of.mixing[0]:
		says.append("friction = %s.Mix.Own" % box)
	if of.mixing[1]:
		says.append("bounce = %s.Mix.Taken" % box)
	return ["%s.Mixing { %s }" % [box, ", ".join(says)]]


## A CollisionPolygon3D's shapes, as Godot makes them: a hull for each convex piece, as deep as it is
static func polygon(node: CollisionPolygon3D) -> Array:
	var out := []
	if node.disabled or node.polygon.size() < 3:
		return out
	for piece in Geometry2D.decompose_polygon_in_convex(node.polygon):
		var points := []
		for p in piece:
			for z in [node.depth / 2.0, -node.depth / 2.0]:
				points.append(Vector3(p.x, p.y, z))
		out.append(placed({"kind": "Hull", "points": points}, node.transform))
	return out


## The static body Godot makes of a CSG shape that uses collision, the outermost of its tree, or of a GridMap; {} for another node
static func body(node: Node) -> Dictionary:
	var shapes := []
	var material: PhysicsMaterial = null
	if node is CSGShape3D:
		var csg := node as CSGShape3D
		if not csg.use_collision or not csg.is_root_shape():
			return {}
		var baked := csg.bake_collision_shape()
		if baked != null and not baked.get_faces().is_empty():
			shapes.append(placed(shape(baked), Transform3D.IDENTITY))
	elif node is GridMap:
		material = (node as GridMap).physics_material
		shapes = _cells(node as GridMap)
	else:
		return {}
	if shapes.is_empty():
		return {}
	for s: Dictionary in shapes:
		s["from"] = node.get_class()
		rubs(s, material)
	return {"type": "Static", "native_class": node.get_class(), "layer": node.get("collision_layer"), "mask": node.get("collision_mask"),
		"shapes": shapes, "shapes_off": []}


# A GridMap's shapes: each of its cells' item's, where the cell puts it. Boxes that lie side by side are one, so that nothing
# catches on the seams of a floor, and all the triangles are one mesh
static func _cells(grid: GridMap) -> Array:
	var library := grid.mesh_library
	if library == null:
		return []
	var out := []
	var boxes: Array[AABB] = []
	var faces := PackedVector3Array()
	var backs := false
	var known := {}   # an item: its shapes, [shape, where] each
	for cell in grid.get_used_cells():
		var item := grid.get_cell_item(cell)
		if not known.has(item):
			known[item] = []
			var its := library.get_item_shapes(item) if item in library.get_item_list() else []
			for i in range(0, its.size() - 1, 2):
				if its[i] is Shape3D:
					known[item].append([shape(its[i]), its[i + 1]])
		var turn := grid.get_basis_with_orthogonal_index(grid.get_cell_item_orientation(cell))
		var at := Transform3D(turn.scaled(Vector3.ONE * grid.cell_scale), grid.map_to_local(cell))
		for one: Array in known[item]:
			var of: Dictionary = one[0]
			var there: Transform3D = at * (one[1] as Transform3D)
			if of.kind == "Mesh":
				faces.append_array(there * (of.faces as PackedVector3Array))
				backs = backs or of.has("backs")
			elif of.kind == "Box" and _square_on(there.basis):
				boxes.append(there * AABB(-of.size / 2.0, of.size))
			else:
				out.append(placed(of, there))
	for box in _merged(boxes):
		out.push_front(placed({"kind": "Box", "size": box.size}, Transform3D(Basis.IDENTITY, box.get_center())))
	if not faces.is_empty():
		out.append(placed({"kind": "Mesh", "faces": faces}.merged({"backs": true} if backs else {}), Transform3D.IDENTITY))
	return out


# Whether a box so turned still lies along the axes
static func _square_on(turn: Basis) -> bool:
	for axis in [turn.x, turn.y, turn.z]:
		var n: Vector3 = axis.normalized().abs()
		if n[n.max_axis_index()] < 0.99999:
			return false
	return true


# Boxes joined with those of the same width and height right beside them: along x, then z, then y
static func _merged(boxes: Array[AABB]) -> Array[AABB]:
	const NEAR := 0.0001
	for axis: int in [Vector3.AXIS_X, Vector3.AXIS_Z, Vector3.AXIS_Y]:
		var rows := {}   # the boxes that can join, by all of their sides but those along the axis
		for box in boxes:
			var start := box.position
			var size := box.size
			start[axis] = 0.0
			size[axis] = 0.0
			rows.get_or_add([Vector3i((start / NEAR).round()), Vector3i((size / NEAR).round())], []).append(box)
		var joined: Array[AABB] = []
		for key in rows:
			var row: Array = rows[key]
			row.sort_custom(func(a: AABB, b: AABB) -> bool: return a.position[axis] < b.position[axis])
			var run: AABB = row[0]
			for box: AABB in row.slice(1):
				if absf(box.position[axis] - run.end[axis]) <= NEAR:
					run = run.merge(box)
				else:
					joined.append(run)
					run = box
			joined.append(run)
		boxes = joined
	return boxes
