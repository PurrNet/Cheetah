## What meets the back of a triangle mesh, with its Backface Collision off and on, and of a height map, from below
extends "res://harness/cases_3d.gd"


func _mesh(both: bool) -> ConcavePolygonShape3D:
	var made := ConcavePolygonShape3D.new()
	made.set_faces(PackedVector3Array([Vector3(-9, 0, -9), Vector3(9, 0, -9), Vector3(9, 0, 9), Vector3(-9, 0, -9), Vector3(9, 0, 9), Vector3(-9, 0, 9)]))
	made.backface_collision = both
	return made


func _map() -> HeightMapShape3D:
	var made := HeightMapShape3D.new()
	made.map_width = 9
	made.map_depth = 9
	return made


func cases() -> void:
	for kind: Array in [["mesh", _mesh(false)], ["both_sides", _mesh(true)], ["height_map", _map()]]:
		for from: Array in [["above", 1.0], ["below", -1.0]]:
			var side: float = from[1]
			var said := "%s, from %s" % [{"mesh": "A mesh", "both_sides": "A mesh with Backface Collision on", "height_map": "A height map"}[kind[0]], from[0]]
			var name := "%s_from_%s" % [kind[0], from[0]]
			scenario("ball_at_%s" % name, 1.5, "%s: a ball thrown at it." % said, {"place": {"within": 0.05, "ticks": 2}})
			body(StaticBody3D.new(), "Floor", kind[1], Vector3.ZERO)
			var thrown := body(RigidBody3D.new(), "Ball", ball(0.4), Vector3(0.3, 2 * side, 0.7)) as RigidBody3D
			thrown.gravity_scale = 0.0
			thrown.linear_velocity = Vector3(0, -4 * side, 0)
			watch(thrown, "place")
			if name != "mesh_from_below":   # (Godot's own is caught halfway through the triangle)
				scenario("character_at_%s" % name, 1.5, "%s: a character that flies at it." % said, {"place": {"within": 0.05, "ticks": 2}})
				body(StaticBody3D.new(), "Floor", kind[1], Vector3.ZERO)
				var hero := body(CharacterBody3D.new(), "Hero", ball(0.4), Vector3(0.3, 2 * side, 0.7)) as CharacterBody3D
				hero.motion_mode = CharacterBody3D.MOTION_MODE_FLOATING
				watch(script(hero, "walker", {"run": Vector3(0, -3 * side, 0), "falls": false}), "place")
			for how in ["all", "fronts", "inside"]:
				scenario("ray_%s_at_%s" % [how, name], 0.2, "%s: a ray (%s)." % [said, how])
				after(0.05)
				body(StaticBody3D.new(), "Floor", kind[1], Vector3.ZERO)
				var eye := add(Node3D.new(), "Eye") as Node3D
				eye.position = Vector3(0.3, 2 * side, 0.7)
				watch(script(eye, "seer_fronts" if how == "fronts" else "seer", {"to": Vector3(0, -4 * side, 0)} if how == "fronts" else {"how": how, "to": Vector3(0, -4 * side, 0)}), "hit at normal")
			for backs in [true, false]:
				scenario("raycast_node_%s_at_%s" % ["backs" if backs else "fronts", name], 0.2, "%s: a RayCast3D whose Hit Back Faces is %s." % [said, "on" if backs else "off"])
				after(0.05)
				body(StaticBody3D.new(), "Floor", kind[1], Vector3.ZERO)
				var held := add(Node3D.new(), "Eye") as Node3D
				held.position = Vector3(0.3, 2 * side, 0.7)
				var ray := add(RayCast3D.new(), "Ray", held) as RayCast3D
				ray.target_position = Vector3(0, -4 * side, 0)
				ray.hit_back_faces = backs
				watch(script(held, "watcher", {}), "hit at normal")
			scenario("shape_at_%s" % name, 0.3, "%s: how far a ball goes to it." % said, {"number": {"within": 0.01, "ticks": 1}})
			after(0.05)
			body(StaticBody3D.new(), "Floor", kind[1], Vector3.ZERO)
			var probe := add(Node3D.new(), "Probe") as Node3D
			probe.position = Vector3(0.3, 2 * side, 0.7)
			watch(script(probe, "prober", {"shape": "ball", "size": 0.4, "motion": Vector3(0, -4 * side, 0)}), "free")
