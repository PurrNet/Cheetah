## Asks Godot for every setting of every node and resource the match plays, changes each, and looks at what the build makes of the
## scene then. A setting has to change the match, or be said to do nothing there (PurrBuildSettings), or be of HARMLESS below, which
## is what the match has no use for. So one that a new Godot adds fails here until it's one of the three. One that's listed
## and changes the match by now fails too. Run by purr_godot_lower.
extends "res://tests/navigation_cases.gd"

## What's this machine's alone, or does nothing in Godot either where it's changed by itself: [the class, its settings, why]. A `*`
## stands for any letters, and by itself for all that the class adds to what it is
const HARMLESS := [
	["Resource", ["resource_*"], "the editor's"],
	["Node", ["unique_name_in_owner", "editor_description", "auto_translate_mode", "physics_interpolation_mode", "process_priority", "process_thread_*"],
		"how this machine draws and runs a node"],
	["Node3D", ["visible", "visibility_parent", "rotation_edit_mode", "rotation_order"], "how it's drawn, and what its transform has"],
	["CanvasItem", ["*"], "how it's drawn"],
	["VisualInstance3D", ["*"], "how it's drawn"],
	["GeometryInstance3D", ["*"], "how it's drawn"],
	["CSGShape3D", ["autosmooth", "smoothing_angle", "calculate_tangents"], "how it's drawn"],
	["CSGBox3D", ["material"], "how it's drawn"],
	["CollisionObject3D", ["input_*"], "the mouse"],
	["CollisionObject2D", ["input_*"], "the mouse"],
	["StaticBody3D", ["axis_lock_*"], "physics never moves it"],
	["CharacterBody3D", ["axis_lock_angular_*"], "physics never turns it"],
	["AnimatableBody3D", ["sync_to_physics"], "a body moves in the physics step in the match, always"],
	["AnimatableBody2D", ["sync_to_physics"], "a body moves in the physics step in the match, always"],
	["RigidBody3D", ["contact_monitor", "max_contacts_reported"], "a simulated body hears all it touches"],
	["RigidBody2D", ["contact_monitor", "max_contacts_reported"], "a simulated body hears all it touches"],
	["RigidBody2D", ["center_of_mass"], "of a Center of Mass Mode that's said"],
	["PinJoint2D", ["scale", "skew"], "it's a point, and how that's turned"],
	["Area3D", ["priority", "gravity", "gravity_direction", "gravity_point*", "linear_damp", "angular_damp"], "a Space Override's, which is said"],
	["Area2D", ["priority", "gravity", "gravity_direction", "gravity_point*", "linear_damp", "angular_damp"], "a Space Override's, which is said"],
	["Area3D", ["monitorable"], "an area hears no other in the match, and code that would is told so"],
	["Area2D", ["monitorable"], "an area hears no other in the match, and code that would is told so"],
	["Area3D", ["wind_*", "audio_*", "reverb_*"], "cloth and sound"],
	["Area2D", ["audio_*"], "sound"],
	["Shape3D", ["margin"], "how Godot's physics holds shapes apart"],
	["CollisionPolygon3D", ["margin"], "how Godot's physics holds shapes apart"],
	["CollisionShape3D", ["debug_*", "process_mode"], "how it's drawn, and a shape does nothing by itself"],
	["CollisionPolygon3D", ["debug_*", "process_mode"], "how it's drawn, and a shape does nothing by itself"],
	["CollisionShape2D", ["debug_*", "process_mode"], "how it's drawn, and a shape does nothing by itself"],
	["CollisionPolygon2D", ["debug_*", "process_mode"], "how it's drawn, and a shape does nothing by itself"],
	["Joint3D", ["process_mode"], "a joint does nothing by itself"],
	["Joint2D", ["process_mode"], "a joint does nothing by itself"],
	["Generic6DOFJoint3D", ["linear_drive_?/force_limit", "angular_drive_?/torque_limit"], "Jolt's alone, with which the match has them (_with_jolt)"],
	["VehicleWheel3D", ["process_mode"], "its car does it all"],
	["RayCast3D", ["debug_*", "hit_back_faces"], "how it's drawn, and the match's meshes are met from the front alone, which its Backface Collision is said for"],
	["GridMap", ["cell_octant_size", "collision_visibility_mode", "debug_*"], "how it's drawn"],
	["NavigationMesh", ["agent_max_*", "border_size", "cell_*", "detail_*", "edge_*", "filter_*", "geometry_*", "region_*", "sample_*", "vertices_per_polygon"],
		"what the editor bakes the ground by, which the match has as baked"],
	["TileMapLayer", ["occlusion_enabled", "y_sort_origin", "x_draw_order_reversed", "rendering_quadrant_size", "physics_quadrant_size", "use_kinematic_bodies",
		"collision_visibility_mode", "navigation_*"], "how it's drawn and made, and 2D navigation, which code that asks for it is told of"],
	["TileSet", ["tile_layout", "tile_offset_axis", "uv_clipping", "occlusion_layer_*", "navigation_layer_*"], "how it's drawn, and the grids that aren't of squares are said"],
	["TileData", ["texture_origin", "modulate", "material", "z_index", "y_sort_origin", "probability", "occlusion_layer_*", "navigation_layer_*"], "how it's drawn"],
	["AnimationMixer", ["active", "process_mode", "reset_on_save", "audio_max_polyphony", "callback_mode_*"], "how Godot plays it, and the match plays it itself, each tick"],
	["AnimationPlayer", ["autoplay", "blend_times", "clear_cache_on_stop", "deterministic", "movie_quit_on_finish", "playback_*", "root_motion_*", "speed_scale"], "its AnimationTree plays what it has, by its own"],
	["AnimationTree", ["advance_expression_base_node", "parameters/playback"], "Godot's own, and code asks the match's"],
	["AnimationNodeStateMachine", ["allow_transition_to_self", "graph_offset", "states/*/position"], "the editor's, and what travel() does, which the match hasn't"],
	["AnimationNode", ["filter*"], "a filter's, which those the match plays haven't"],
	["AnimationNodeBlendSpace1D", ["min_space", "max_space", "snap", "value_label", "blend_point_?/name"], "the editor's"],
	["AnimationNodeBlendSpace2D", ["min_space", "max_space", "snap", "x_label", "y_label", "blend_point_?/name"], "the editor's"],
	["Animation", ["step", "tracks/?/imported"], "the editor's"],
	["Skeleton3D", ["bones/?/position", "bones/?/rotation", "bones/?/scale", "modifier_callback_mode_process", "animate_physical_bones"],
		"the pose the scene was saved in, which its animations set each tick"],
	["Skeleton3D", ["bones/?/skin_scale"], "how thick its skin is drawn, which moves no bone"],
	["PurrNavigationAgent3D", ["debug_*", "process_mode"], "how it's drawn"],
	["PurrAnimator", ["process_mode"], "the match plays it, whether Godot runs the node or not"],
]
## What the thing is made of, or what none of the values tried here changes. Top Level, which is said where it matters, has cases of its own
## (pointed_cases.gd, rays_cases.gd)
const UNTRIED := [
	["Object", ["script"]], ["Node3D", ["top_level"]], ["CanvasItem", ["top_level"]], ["TileSet", ["sources/*", "tile_proxies/*"]], ["TileData", ["flip_*", "transpose", "terrain*"]], ["TileMapLayer", ["tile_map_data"]],
	["GridMap", ["data"]], ["NavigationMesh", ["polygons", "filter_baking_aabb"]], ["AnimationMixer", ["root_node", "libraries/*"]], ["AnimationTree", ["tree_root", "anim_player"]], ["PurrAnimator", ["animation_tree"]],
	["AnimationNodeStateMachine", ["states/*/node", "transitions"]], ["AnimationNodeBlendSpace1D", ["blend_point_?/node", "cyclic_length"]], ["AnimationNodeBlendSpace2D", ["blend_point_?/node", "cyclic_length"]],
	["Animation", ["tracks/?/type", "tracks/?/path", "markers", "capture_included"]], ["Skeleton3D", ["bones/?/name"]],
]
## What these take, of what's of no use to others of their class
const USED := [["CSGShape3D", ["visible"]]]
## ...and the Project Settings
const HARMLESS_OF_PROJECT := {
	"physics/?d/run_on_separate_thread": "how this machine runs its own physics",
	"physics/common/*": "read as the game starts, the tick rate among them, or how this machine draws and hears the mouse",
	"physics/3d/physics_interpolation/*": "how this machine draws",
	"physics/2d/physics_engine": "Godot has one",
	"physics/jolt_physics_3d/simulation/soft_body_*": "a SoftBody3D is this machine's alone",
	"physics/jolt_physics_3d/simulation/body_pair_contact_cache_*": "how fast Jolt is",
	"physics/jolt_physics_3d/queries/enable_ray_cast_face_index": "code that asks for the face is told of it",
	"physics/jolt_physics_3d/limits/temporary_memory_buffer_size": "Jolt's own memory",
	"physics/jolt_physics_3d/limits/world_boundary_shape_size": "a WorldBoundaryShape3D is said",
	"physics/jolt_physics_3d/limits/max_bod*": "Jolt's own memory",
	"physics/jolt_physics_3d/limits/max_contact_constraints": "Jolt's own memory",
	"navigation/2d/*": "2D navigation, which code that asks for it is told of",
	"navigation/avoidance/*": "how this machine runs its own", "navigation/baking/*": "how the editor bakes", "navigation/pathfinding/*": "how this machine runs its own",
	"navigation/world/*": "how this machine runs its own", "navigation/3d/warnings/*": "the editor's", "navigation/3d/navigation_engine": "Godot has one",
	"navigation/3d/default_cell_*": "what the editor bakes the ground by", "navigation/3d/merge_rasterizer_cell_scale": "what the editor bakes the ground by",
}
const ENGINE := "physics/3d/physics_engine"
const CUTS_ANOTHER := "CSGBox3D that cuts another"

var texts := {}   # a script's text: it, in a file of its own, made once


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	var engine: Variant = ProjectSettings.get_setting(ENGINE)
	ProjectSettings.set_setting(ENGINE, "GodotPhysics3D")
	var of := {}   # a class: its setups, {name: what makes one}
	var setups := _setups()
	for name: String in setups:
		var made: Array = setups[name].call()
		of.get_or_add(_class(made[1]), {})[name] = setups[name]
		made[0].free()
	for cls: String in of:
		_settings(cls, of[cls])
	_with_jolt()
	_project()
	_texts()
	ProjectSettings.set_setting(ENGINE, engine)
	print("%d of %d checks of Godot's settings hold" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


# --- what the match plays, each as [a scene's root, the thing whose settings are tried, the scene's scripts]


func _setups() -> Dictionary:
	var all := {}
	for d: String in ["3D", "2D"]:
		_setups_of_bodies(all, d, d == "2D")
	_setups_of_ground(all)
	_setups_of_animations(all)
	return all


func _setups_of_bodies(all: Dictionary, d: String, flat: bool) -> void:
	var alone := func(cls: String, settings := {}, script := {}, beside: Array = []) -> Array:
		var it := _node(_body(cls + d), "It", script, [])
		for name: String in settings:
			it.set(name, settings[name])
		return [_root([it] + beside, flat), it, [] if script.is_empty() else [script]]
	for cls: String in ["StaticBody", "AnimatableBody", "RigidBody", "CharacterBody"] + ([] if flat else ["VehicleBody"]):
		all[cls + d] = alone.bind(cls)
		all["%s%s, off" % [cls, d]] = alone.bind(cls, {"process_mode": Node.PROCESS_MODE_DISABLED})
	for cls: String in ["RigidBody"] + ([] if flat else ["VehicleBody"]):
		all["%s%s with a center of mass of its own" % [cls, d]] = alone.bind(cls, {"center_of_mass_mode": RigidBody3D.CENTER_OF_MASS_MODE_CUSTOM})
	all["CharacterBody%s that code moves" % d] = func() -> Array:
		return alone.call("CharacterBody", {}, _once("extends SimulatedCharacterBody%s%s\tvelocity += get_gravity() * _delta\n\tmove_and_slide()\n" % [d, TICKS]))
	all["AnimatableBody%s that code moves" % d] = func() -> Array: return alone.call("AnimatableBody", {}, _once("extends SimulatedAnimatableBody%s%s\tposition.x += 0.1\n" % [d, TICKS]))
	all["Area" + d] = func() -> Array: return alone.call("Area", {}, _once("extends SimulatedArea%s\n\n\n#@on(body_entered)\nfunc _in(_body: Node%s) -> void:\n\tpass\n" % [d, d]))
	all["Area%s, off" % d] = func() -> Array: return alone.call("Area", {"process_mode": Node.PROCESS_MODE_DISABLED}, _once("extends SimulatedArea%s\n\n\n#@on(body_entered)\nfunc _in(_body: Node%s) -> void:\n\tpass\n" % [d, d]))
	for cls: String in ["PinJoint2D", "GrooveJoint2D", "DampedSpringJoint2D"] if flat else ["PinJoint3D", "HingeJoint3D", "SliderJoint3D", "ConeTwistJoint3D", "Generic6DOFJoint3D"]:
		all[cls] = _joint.bind(cls, d, {})
	if not flat:
		for way: String in ["linear", "angular"]:
			for axis: String in ["x", "y", "z"]:
				var free := "%s_%s" % [way, axis]
				all["Generic6DOFJoint3D free in " + free] = _joint.bind("Generic6DOFJoint3D", d, {way + "_limit_" + axis + "/enabled": false,
					way + "_motor_" + axis + "/enabled": true, way + "_motor_" + axis + "/target_velocity": 1.0,
					way + "_spring_" + axis + "/enabled": true, way + "_spring_" + axis + "/stiffness": 2.0, way + "_spring_" + axis + "/equilibrium_point": 0.5})
	for shape: Resource in _shapes(flat):
		all[shape.get_class()] = func() -> Array:
			var it := shape.duplicate()
			return [_root([_node(_body("StaticBody" + d, it), "Body", {}, [])], flat), it, []]
	all["CollisionShape" + d] = func() -> Array:
		var body := _node(_body("StaticBody" + d), "Body", {}, [])
		return [_root([body], flat), body.get_child(0), []]
	all["CollisionPolygon" + d] = func() -> Array:
		var it := _node(ClassDB.instantiate("CollisionPolygon" + d), "It", {}, [])
		it.polygon = PackedVector2Array([Vector2(-10, 0), Vector2(10, 0), Vector2(0, 10)])
		return [_root([_node(ClassDB.instantiate("StaticBody" + d), "Body", {}, [it])], flat), it, []]
	all["PhysicsMaterial of a StaticBody" + d] = func() -> Array:
		var its := PhysicsMaterial.new()
		var made: Array = alone.call("StaticBody", {"physics_material_override": its})
		return [made[0], its, []]
	all["RayCast" + d] = func() -> Array:
		var asks := _once("extends SimulatedIdentity%s\n\n@onready var it: RayCast%s = $It\nvar seen := 0%s\tseen += 1 if it.is_colliding() else 0\n" % ["2D" if flat else "", d, TICKS])
		var it := _node(ClassDB.instantiate("RayCast" + d), "It", {}, [])
		return [_root([_node(_body("RigidBody" + d), "Body", {}, []), _node(ClassDB.instantiate("Node" + d), "Eye", asks, [it])], flat), it, [asks]]


func _setups_of_ground(all: Dictionary) -> void:
	all["VehicleWheel3D"] = func() -> Array:
		var it := _node(VehicleWheel3D.new(), "It", {}, [])
		return [_root([_node(_body("VehicleBody3D"), "Car", {}, [it])]), it, []]
	all["CSGBox3D"] = func() -> Array:
		var it := _node(CSGBox3D.new(), "It", {}, []) as CSGBox3D
		it.use_collision = true
		return [_root([it]), it, []]
	all[CUTS_ANOTHER] = func() -> Array:
		var it := _node(CSGBox3D.new(), "It", {}, []) as CSGBox3D
		it.position = Vector3(0.5, 0, 0)
		var whole := _node(CSGBox3D.new(), "Whole", {}, [it]) as CSGBox3D
		whole.use_collision = true
		return [_root([whole]), it, []]
	all["GridMap"] = func() -> Array:
		var it := _node(GridMap.new(), "It", {}, []) as GridMap
		it.mesh_library = MeshLibrary.new()
		it.mesh_library.create_item(0)
		it.mesh_library.set_item_shapes(0, [BoxShape3D.new(), Transform3D.IDENTITY])
		it.set_cell_item(Vector3i.ZERO, 0)
		return [_root([it]), it, []]
	for what: String in ["layer", "set", "data"]:
		all["TileMapLayer's " + what] = func() -> Array:
			var made := _tiles()
			return [_root([made.layer], true), made[what], []]
	var asks := func(ground: Array, it: Object, script := ASKS, children: Array = []) -> Array:
		var s := _once(script)
		return [_root(ground + [_node(Node3D.new(), "Asker", s, children)]), it, [s]]
	all["NavigationRegion3D"] = func() -> Array:
		var it := _region("It")
		return asks.call([it], it)
	all["NavigationMesh"] = func() -> Array:
		var region := _region("Ground")
		return asks.call([region], region.navigation_mesh)
	all["NavigationObstacle3D that cuts the ground"] = func() -> Array:
		var it := _obstacle(CUTS, "It")
		return asks.call([_region("Ground", Vector3.ZERO, 6.0), it], it)
	all["NavigationLink3D"] = func() -> Array:
		var it := _link({}, "It")
		return asks.call([_region("Ground"), _region("Far", Vector3(6, 0, 0)), it], it)
	var walks := ASKS_WAY.replace("position = agent.get_next_path_position()\n", "agent.velocity = agent.get_next_path_position() - position\n") \
		+ "\n\n#@on(agent.velocity_computed)\nfunc _safe(safe_velocity: Vector3) -> void:\n\tposition += safe_velocity\n"
	all["NavigationObstacle3D that agents go around"] = func() -> Array:
		var it := _obstacle({"radius": 1.5, "avoidance_enabled": true}, "It")
		return asks.call([_region("Ground", Vector3.ZERO, 6.0), it], it, walks, [_agent({"avoidance_enabled": true, "avoidance_mask": 0x7FFFFFFF})])
	all["PurrNavigationAgent3D"] = func() -> Array:
		var it := _agent({"avoidance_enabled": true})
		return asks.call([_region("Ground", Vector3.ZERO, 6.0), _obstacle({"radius": 1.5, "avoidance_enabled": true, "vertices": PackedVector3Array([Vector3(-1, 0, -1), Vector3(1, 0, -1), Vector3(1, 0, 1), Vector3(-1, 0, 1)])})], it, walks, [it])


func _setups_of_animations(all: Dictionary) -> void:
	for part: String in ["player", "tree", "machine", "state", "transition", "space", "plane", "walk", "skeleton", "animator"]:
		all["animated character's " + part] = func() -> Array:
			var its := _animated()
			return [its.root, its[part], its.scripts]
	var more := func(part: String, settings: Dictionary) -> Array:
		var its := _animated()
		for at: Array in settings:
			its[at[0]].set(at[1], settings[at])
		return [its.root, its[part], its.scripts]
	all["state with a timeline of its own"] = more.bind("state", {["state", "use_custom_timeline"]: true, ["state", "timeline_length"]: 1.5})
	all["state of an animation that loops"] = more.bind("walk", {["walk", "loop_mode"]: Animation.LOOP_LINEAR})
	all["transition at a state's end"] = more.bind("transition", {["transition", "switch_mode"]: AnimationNodeStateMachineTransition.SWITCH_MODE_AT_END, ["walk", "loop_mode"]: 1})
	all["AnimationTree with root motion"] = more.bind("tree", {["animator", "apply_root_motion"]: true, ["tree", "root_motion_track"]: ^"Rig:Hips"})
	all["PurrAnimator with root motion"] = more.bind("animator", {["animator", "apply_root_motion"]: true, ["tree", "root_motion_track"]: ^"Rig:Hips"})


func _body(cls: String, shape: Resource = null) -> Node:
	var body: Node = ClassDB.instantiate(cls)
	if body is Node2D:
		body.add_child(_shape2d("Shape", shape if shape != null else RectangleShape2D.new()))
	else:
		body.add_child(_shape("Shape", shape if shape != null else BoxShape3D.new()))
	return body


func _joint(cls: String, d: String, settings: Dictionary) -> Array:
	var it := _node(ClassDB.instantiate(cls), "It", {}, [])
	it.node_a = ^"../A"
	it.node_b = ^"../B"
	for name: String in settings:
		it.set(name, settings[name])
	return [_root([_node(_body("RigidBody" + d), "A", {}, []), _node(_body("RigidBody" + d), "B", {}, []), it], d == "2D"), it, []]


func _shapes(flat: bool) -> Array:
	if flat:
		var hull := ConvexPolygonShape2D.new()
		hull.points = PackedVector2Array([Vector2(-10, 0), Vector2(10, 0), Vector2(0, 10)])
		var lines := ConcavePolygonShape2D.new()
		lines.segments = PackedVector2Array([Vector2(-10, 0), Vector2(10, 0)])
		return [RectangleShape2D.new(), CircleShape2D.new(), CapsuleShape2D.new(), SegmentShape2D.new(), hull, lines]
	var solid := ConvexPolygonShape3D.new()
	solid.points = PackedVector3Array([Vector3(-1, 0, -1), Vector3(1, 0, -1), Vector3(1, 0, 1), Vector3(-1, 0, 1), Vector3(0, 1, 0)])
	var mesh := ConcavePolygonShape3D.new()
	mesh.set_faces(PackedVector3Array([Vector3(-1, 0, -1), Vector3(1, 0, -1), Vector3(1, 0, 1)]))
	return [BoxShape3D.new(), SphereShape3D.new(), CapsuleShape3D.new(), CylinderShape3D.new(), solid, mesh, HeightMapShape3D.new()]


func _tiles() -> Dictionary:
	var set := TileSet.new()
	set.add_physics_layer()
	var source := TileSetAtlasSource.new()
	source.texture = PlaceholderTexture2D.new()
	source.texture.size = Vector2(16, 16)
	source.texture_region_size = Vector2i(16, 16)
	set.add_source(source, 0)
	source.create_tile(Vector2i.ZERO)
	var data := source.get_tile_data(Vector2i.ZERO, 0)
	data.add_collision_polygon(0)
	data.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-8, -8), Vector2(8, -8), Vector2(8, 8), Vector2(-8, 8)]))
	var layer := _node(TileMapLayer.new(), "It", {}, []) as TileMapLayer
	layer.tile_set = set
	layer.set_cell(Vector2i.ZERO, 0, Vector2i.ZERO)
	return {"layer": layer, "set": set, "data": data}


# A character that an AnimationTree plays, with a state, a blend space of each kind and a hitbox on a bone
func _animated() -> Dictionary:
	var its := {"player": AnimationPlayer.new(), "tree": AnimationTree.new(), "machine": AnimationNodeStateMachine.new(), "animator": PurrAnimator.new(),
		"skeleton": Skeleton3D.new(), "walk": Animation.new()}
	var walk: Animation = its.walk
	walk.length = 1.0
	for track: Array in [[Animation.TYPE_POSITION_3D, ^"Rig:Hips", Vector3.ZERO, Vector3(0, 0, 2)], [Animation.TYPE_ROTATION_3D, ^"Rig:Hand", Quaternion.IDENTITY, Quaternion(Vector3.UP, 1.0)]]:
		var t := walk.add_track(track[0])
		walk.track_set_path(t, track[1])
		walk.track_insert_key(t, 0.25, track[2])
		walk.track_insert_key(t, 0.75, track[3])
	var library := AnimationLibrary.new()
	library.add_animation("Walk", walk)
	library.add_animation("Stand", Animation.new())
	its.player.add_animation_library("", library)
	var plays := func(name: String) -> AnimationNodeAnimation:
		var node := AnimationNodeAnimation.new()
		node.animation = name
		return node
	its["state"] = plays.call("Walk")
	its["space"] = AnimationNodeBlendSpace1D.new()
	its["plane"] = AnimationNodeBlendSpace2D.new()
	for at in [0.0, 1.0]:
		its.space.add_blend_point(plays.call("Walk" if at > 0.0 else "Stand"), at)
	for at in [Vector2.ZERO, Vector2.RIGHT, Vector2.UP]:
		its.plane.add_blend_point(plays.call("Stand" if at == Vector2.ZERO else "Walk"), at)
	var machine: AnimationNodeStateMachine = its.machine
	for state: Array in [["Stand", plays.call("Stand")], ["Walk", its.state], ["Move", its.space], ["Strafe", its.plane]]:
		machine.add_node(state[0], state[1])
	for go: Array in [["Start", "Stand", ""], ["Walk", "Move", "speed > 1.0"], ["Walk", "Stand", "speed < 0.5"], ["Stand", "Walk", "speed > 0.5"], ["Stand", "Strafe", "speed > 2.0"]]:
		var transition := AnimationNodeStateMachineTransition.new()
		transition.advance_mode = AnimationNodeStateMachineTransition.ADVANCE_MODE_AUTO
		transition.advance_expression = go[2]
		transition.xfade_time = 0.2
		machine.add_transition(go[0], go[1], transition)
		if go[1] == "Move":
			transition.advance_condition = "jump"
			its["transition"] = transition
	its.tree.tree_root = machine
	its.tree.anim_player = ^"../AnimationPlayer"
	its.animator.blend_parameters = {"Move": "speed", "Strafe": "x,y"}
	its.animator.triggers = PackedStringArray(["jump"])
	its.skeleton.add_bone("Hips")
	its.skeleton.add_bone("Hand")
	its.skeleton.set_bone_parent(1, 0)
	var held := _node(BoneAttachment3D.new(), "Held", {}, [_node(_body("AnimatableBody3D"), "Blade", {}, [])]) as BoneAttachment3D
	_node(its.skeleton, "Rig", {}, [held])
	held.bone_name = "Hand"
	var s := _once("extends SimulatedIdentity\n\n@onready var anim: PurrAnimator = $PurrAnimator" + TICKS + "\tanim.set_float(\"speed\", 1.0)\n\tanim.set_float(\"x\", 1.0)\n\tanim.set_float(\"y\", 1.0)\n")
	its["scripts"] = [s]
	its["root"] = _root([_node(Node3D.new(), "Hero", s, [_node(its.player, "AnimationPlayer", {}, []), _node(its.tree, "AnimationTree", {}, []),
		_node(its.animator, "PurrAnimator", {}, []), its.skeleton])])
	return its


func _once(text: String) -> Dictionary:
	if not texts.has(text):
		texts[text] = _script(text)
	return texts[text]


# --- what the build makes of a scene, and the values a setting is tried with


# [the match's Purr with its ground and its animations, what's said]
func _built(made: Array) -> Array:
	var lower := _lower_as_build(made[0], made[2])
	var text := lower.text
	for its: Dictionary in lower.baked_animators.values():
		text += JSON.stringify([its.controller, its.clips])
	if not lower.navigation_asks.is_empty():
		build._navigation.write(out, "godot", lower.navigation_asks, lower.met.classes, lower.met.scenes)
		text += FileAccess.get_file_as_string(out + "/navmeshes.purrbake")
	return [text, (build.diagnostics + lower.errors + build._navigation.problems(false)).map(func(d: Dictionary) -> String: return d.message)]


func _lower_as_build(root: Node, scripts: Array) -> PurrLower:
	var scene := []
	build = PurrBuild.new()
	var simulated := {}
	for s: Dictionary in scripts:
		simulated[s.path] = true
	build._walk(root, root, simulated, scene)
	build.bake_curves(root, scene)
	build._navigation.read(root, PurrLower.main_scene_path(), PurrBuild._world_of)
	var lower := PurrLower.new()
	lower.navigation = build._navigation
	lower.kind_finder = build._kind_in_scenes
	PurrBuild._project_settings(lower)
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	build._say_warnings(lower)
	return lower


# A setup with these of its settings changed: {setting: value}
func _changed(make: Callable, changes: Dictionary) -> Array:
	var made: Array = make.call()
	for name: String in changes:
		made[1].set(name, changes[name])
	return _built(made)


# The values a setting of a setup can have instead of its own: none where the Inspector hides it, as others make it
func _takes(make: Callable, name: String) -> Array:
	var first: Array = make.call()
	var was: Variant = first[1].get(name)
	var ps: Array = first[1].get_property_list().filter(func(p: Dictionary) -> bool: return p.name == name)
	var of := ClassDB.class_get_property_list(first[1].get_class()).filter(func(p: Dictionary) -> bool: return p.name == name)
	first[0].free()
	if ps.is_empty() or not of.is_empty() and of[0].usage & PROPERTY_USAGE_EDITOR and not ps[0].usage & PROPERTY_USAGE_EDITOR:
		return []
	return _values(was, ps[0]).filter(func(value: Variant) -> bool:
		var made: Array = make.call()
		made[1].set(name, value)
		var now: Variant = made[1].get(name)
		made[0].free()
		return typeof(now) != typeof(was) or now != was)


func _values(was: Variant, p: Dictionary) -> Array:
	match typeof(was) if was != null else p.type:
		TYPE_BOOL:
			return [not was]
		TYPE_INT, TYPE_FLOAT when p.hint == PROPERTY_HINT_ENUM:
			var all := []
			for one: String in p.hint_string.split(","):
				all.append(int(one.get_slice(":", 1)) if ":" in one else all.size())
			return all.filter(func(one: int) -> bool: return one != was)
		TYPE_INT:
			return [was + 2, 0 if was != 0 else 5]
		TYPE_FLOAT:
			return [was * 0.5, was * 1.5, 0.0] if was != 0.0 else [0.25, 0.75, -0.5]
		TYPE_STRING, TYPE_STRING_NAME:
			return Array(p.hint_string.split(",")).filter(func(one: String) -> bool: return one != str(was)) if p.hint in [PROPERTY_HINT_ENUM, PROPERTY_HINT_ENUM_SUGGESTION] and p.hint_string != "" else ["Other"]
		TYPE_VECTOR2:
			return [was + Vector2(0.25, 0.5), was * 2.0 + Vector2(3, 5)]
		TYPE_VECTOR2I:
			return [was + Vector2i(1, 2)]
		TYPE_VECTOR3:
			return [was + Vector3(0.25, 0.5, 0.75)]
		TYPE_VECTOR3I:
			return [was + Vector3i(1, 2, 3)]
		TYPE_QUATERNION:
			return [Quaternion(Vector3.UP, 0.5)]
		TYPE_TRANSFORM3D:
			return [Transform3D(Basis(Vector3.UP, 0.5), Vector3.ONE)]
		TYPE_TRANSFORM2D:
			return [Transform2D(0.5, Vector2.ONE)]
		TYPE_AABB:
			return [AABB(Vector3.ZERO, Vector3.ONE)]
		TYPE_COLOR:
			return [Color(0.1, 0.2, 0.3)]
		TYPE_NODE_PATH:
			return [^".."]
		TYPE_DICTIONARY:
			return [{}]
		TYPE_ARRAY, TYPE_PACKED_STRING_ARRAY:
			return [["other"]]
		TYPE_PACKED_VECTOR2_ARRAY:
			return [PackedVector2Array([Vector2(-20, 0), Vector2(20, 0), Vector2(20, 20), Vector2(0, 30)])]
		TYPE_PACKED_VECTOR3_ARRAY:
			return [PackedVector3Array([Vector3(-2, 0, -1), Vector3(1, 0, -1), Vector3(1, 0, 1), Vector3(-1, 0, 1), Vector3(0, 1, 0), Vector3(0, 2, 0)])]
		TYPE_PACKED_FLOAT32_ARRAY:
			return [PackedFloat32Array(range(was.size()).map(func(i: int) -> float: return i * 0.5))]
		TYPE_OBJECT:
			if p.hint_string == "PhysicsMaterial":
				var its := PhysicsMaterial.new()
				its.friction = 0.3
				return [its]
			# (a class, or from Godot 4.8 on each kind of it: one that it isn't already, where there is one)
			var kinds := Array(p.hint_string.split(",")).map(func(cls: String) -> String:
				return {"Shape3D": "SphereShape3D", "Shape2D": "CircleShape2D", "Material": "StandardMaterial3D"}.get(cls, cls)).filter(func(cls: String) -> bool: return ClassDB.can_instantiate(cls))
			var others := kinds.filter(func(cls: String) -> bool: return was == null or cls != was.get_class())
			return [ClassDB.instantiate((others + kinds)[0])] if not kinds.is_empty() else []
	return []


# --- the checks


# A class as its Inspector heads it: a script's of the addon by its own name
static func _class(it: Object) -> String:
	var script := it.get_script() as Script
	return script.get_global_name() if script != null and script.resource_path.begins_with("res://addons/purr/") else it.get_class()


static func _in(list: Array, it: Object, name: String) -> bool:
	return list.any(func(one: Array) -> bool: return (it.is_class(one[0]) or one[0] == _class(it)) and one[1].any(func(some: String) -> bool:
		return name.match(some) if some != "*" else ClassDB.class_get_property_list(one[0], true).any(func(p: Dictionary) -> bool: return p.name == name)))


static func _ignored(it: Object, name: String) -> bool:
	return [PurrBuildSettings.IGNORED, PurrBuildSettings.IGNORED_OF_GODOT_PHYSICS].any(func(list: Dictionary) -> bool:
		return list.keys().any(func(cls: String) -> bool: return it.is_class(cls) and list[cls].keys().any(func(some: String) -> bool: return name.match(some))))


func _settings(cls: String, setups: Dictionary) -> void:
	var first: Array = setups.values()[0].call()
	var it: Object = first[1]
	var names := []   # what a scene's file has of it, and what a TileSet's own list shows
	var ours := _class(it) != it.get_class()
	for p in it.get_property_list():
		if (p.usage & PROPERTY_USAGE_STORAGE or p.name.contains("/") and p.usage & PROPERTY_USAGE_EDITOR) and (ours or not p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE) \
				and not p.usage & PROPERTY_USAGE_INTERNAL and p.name != "Shape" and not _in(UNTRIED, it, p.name):
			names.append(p.name)
	var harmless := names.filter(func(name: String) -> bool: return _in(HARMLESS, it, name) and not _in(USED, it, name))
	var ignored := names.filter(func(name: String) -> bool: return _ignored(it, name) and not name in harmless)
	# (a tick's order is of a node that has one)
	if it is Node and not setups.values().any(func(make: Callable) -> bool: return _ticks(make)):
		ignored.erase("process_physics_priority")
		harmless.append("process_physics_priority")
	var taken := names.filter(func(name: String) -> bool: return not name in harmless and not name in ignored)
	var node := it is Node
	first[0].free()
	var left := {}   # those that no setup showed to be used, or that it's said they aren't
	for name: String in taken:
		left[name] = true
	var on := {}   # a setup: its switches that do something, turned
	for setup: String in setups:
		on[setup] = _look(setups[setup], left)
	for setup: String in setups:
		_look(setups[setup], left, on[setup])
	_held("%s: %d settings change the match, or are said not to" % [cls, taken.size()], left.is_empty(),
		"%s nothing in the match, and nobody says so. Take it, or add it to PurrBuildSettings.IGNORED, or to HARMLESS here where it's this machine's alone." % ", ".join(left.keys()))
	for setup: String in setups:
		_nothing(setup, setups[setup], harmless, false)
		if setup == CUTS_ANOTHER:   # (the one it cuts has the collision for both)
			continue
		_nothing(setup, setups[setup], ignored if not node or _ticks(setups[setup]) else ignored.filter(func(name: String) -> bool: return name != "process_physics_priority"), true)


func _ticks(make: Callable) -> bool:
	var made: Array = make.call()
	var script: Script = made[1].get_script()
	var ticks: bool = script != null and made[2].any(func(s: Dictionary) -> bool: return s.path == script.resource_path)
	made[0].free()
	return ticks


# Takes out of `left` what a setup shows to be used or said: each setting changed by itself, or with `beside` changed too and the
# others that are left, as one can need another to do anything. Returns its switches that do something: {setting: turned}
func _look(make: Callable, left: Dictionary, beside: Variant = null) -> Dictionary:
	var on := {}
	var values := {}
	for name: String in left:
		values[name] = _takes(make, name)
	var plain := _changed(make, {}) if beside == null and not left.is_empty() else []
	for name: String in left.keys():
		var others: Dictionary = {} if beside == null else beside.duplicate()
		for other: String in left if beside != null else {}:
			if other != name and not values[other].is_empty() and (values[other][0] is bool or values[other][0] is float):
				others[other] = values[other][0]
		var with := plain if beside == null else _changed(make, others)
		for value: Variant in values[name]:
			var got := _changed(make, others.merged({name: value})) if left.has(name) else with
			if got == with:
				continue
			left.erase(name)
			if value is bool and got[1] == with[1] and not name in ["disabled", "enabled"]:
				on[name] = value
	return on


# Holds where changing all of these at once makes the same match, and, `said`, each is named in what's said
func _nothing(setup: String, make: Callable, names: Array, said: bool) -> void:
	var changes := {}
	for name: String in names:
		var takes := _takes(make, name)
		if not takes.is_empty():
			changes[name] = takes[0]
	if changes.is_empty():
		return
	var plain := _built(make.call())
	var got := _changed(make, changes)
	var used := changes.keys() if got[0] != plain[0] else []
	while used.size() > 1:   # which one it is
		var half := used.slice(0, used.size() / 2)
		var some := {}
		for name: String in half:
			some[name] = changes[name]
		used = half if _changed(make, some)[0] != plain[0] else used.slice(half.size())
	_held("%s: %s nothing in the match" % [setup, ", ".join(changes.keys()) + (" does" if changes.size() == 1 else " do")], used.is_empty(), "%s does by now. Take it out of the list." % [used])
	var more: Array = got[1].filter(func(one: String) -> bool: return not one in plain[1])
	if said:
		var unsaid := changes.keys().filter(func(name: String) -> bool: return not more.any(func(one: String) -> bool: return PurrBuildSettings.called(name).get_slice(" > ", name.count("/")) in one and "nothing in the match" in one))
		_held("...as is said", unsaid.is_empty(), "nothing is said of %s: %s" % [unsaid, more])
	else:
		_held("...of which nothing is said", more.is_empty(), more)


# With Jolt, Godot doesn't take the settings of GodotPhysics3D either, and its console says so
func _with_jolt() -> void:
	ProjectSettings.set_setting(ENGINE, "Jolt Physics")
	var made := _joint("HingeJoint3D", "3D", {"angular_limit/bias": 0.5, "params/bias": 0.5, "solver_priority": 4})
	var said: Array = _built(made)[1]
	_held("GodotPhysics3D's settings of a joint aren't said with Jolt", said.is_empty(), said)
	# What a Generic6DOFJoint3D's Drive may give (Godot 4.8), which Jolt alone goes by
	for way: Array in [["linear", "force", "maxMotorForce"], ["angular", "torque", "maxMotorTorque"]]:
		for axis: String in ["x", "y", "z"]:
			var limit := "%s_drive_%s/%s_limit" % [way[0], axis, way[1]]
			if not ClassDB.class_get_property_list("Generic6DOFJoint3D").any(func(p: Dictionary) -> bool: return p.name == limit):
				continue
			var free := {way[0] + "_limit_" + axis + "/enabled": false, way[0] + "_motor_" + axis + "/enabled": true, way[0] + "_motor_" + axis + "/force_limit": 7.0,
				way[0] + "_spring_" + axis + "/enabled": true, way[0] + "_spring_" + axis + "/stiffness": 2.0}
			var without: Array = _built(_joint("Generic6DOFJoint3D", "3D", free))
			var with: Array = _built(_joint("Generic6DOFJoint3D", "3D", free.merged({limit: 3.0})))
			_held("%s is the most its motor and its spring give" % limit, without[0].contains(way[2] + " = 7.0") and not without[0].contains("maxForce")
				and with[0].contains(way[2] + " = 3.0") and with[0].contains("maxForce = 3.0") and with[1].is_empty(), with)
	ProjectSettings.set_setting(ENGINE, "GodotPhysics3D")


func _project() -> void:
	var setups := {"3D bodies": func() -> Array:
		var s := _once("extends SimulatedCharacterBody3D%s\tmove_and_slide()\n" % TICKS)
		var hinge := _joint("HingeJoint3D", "3D", {"node_b": ^"", "angular_limit/enable": true, "angular_limit/upper": 1.0})
		hinge[0].add_child(_node(_body("CharacterBody3D"), "Hero", s, []))
		return [hinge[0], null, [s]],
		"2D bodies": func() -> Array: return [_root([_node(_body("RigidBody2D"), "Ball", {}, [])], true), null, []],
		"ground": func() -> Array:
			var s := _once(ASKS)
			return [_root([_region("Ground"), _region("Far", Vector3(6, 0, 0)), _link({}, "Over"), _node(Node3D.new(), "Asker", s, [])]), null, [s]]}
	var values := {}
	var left := []
	var listed := []
	var idle := []   # what's listed, here or there
	for p in ProjectSettings.get_property_list():
		if not p.name.begins_with("physics/") and not p.name.begins_with("navigation/"):
			continue
		values[p.name] = _values(ProjectSettings.get_setting(p.name), p)
		if PurrBuildSettings.PROJECT.values().any(func(names: Array) -> bool: return names.any(func(name: String) -> bool: return p.name.match(name))):
			listed.append(p.name)
			idle.append(p.name)
		elif HARMLESS_OF_PROJECT.keys().any(func(name: String) -> bool: return p.name.match(name)):
			idle.append(p.name)
		else:
			left.append(p.name)
	var used := []
	var unsaid := listed.duplicate()
	for engine: String in ["Jolt Physics", "GodotPhysics3D"]:
		ProjectSettings.set_setting(ENGINE, engine)
		for setup: String in setups:
			var plain := _built(setups[setup].call())
			var with := func(names: Array, value := 0) -> Array:
				var was := {}
				for name: String in names:
					was[name] = ProjectSettings.get_setting(name)
					ProjectSettings.set_setting(name, values[name][mini(value, values[name].size() - 1)])
				var got := _built(setups[setup].call())
				for name: String in names:
					ProjectSettings.set_setting(name, was[name])
				return got
			for name: String in left.duplicate():
				if range(values[name].size()).any(func(i: int) -> bool: return with.call([name], i)[0] != plain[0]):
					left.erase(name)
			if with.call(idle)[0] != plain[0]:
				used.append_array(idle.filter(func(name: String) -> bool: return with.call([name])[0] != plain[0]))
			unsaid = unsaid.filter(func(name: String) -> bool: return with.call([name])[1] == plain[1])
	_held("each of the Project Settings of physics and navigation changes the match, or is listed", left.is_empty(),
		"%s nothing in the match. Take it, or add it to PurrBuildSettings.PROJECT or to HARMLESS_OF_PROJECT here." % [left])
	_held("...those that are listed don't", used.is_empty(), "%s do by now. Take them out of the list." % [used])
	_held("...and are said", unsaid.is_empty(), unsaid)


# What's said of the animations that set something of the match's which isn't where it is, each once
func _texts_of_tracks(says: Callable) -> void:
	# A sword: an Area with a shape and `hp`, a light beside it, and an AnimationPlayer whose animations have `tracks`, {an
	# animation: [a path, its keys' values]...}. `with`: what the AnimationPlayer is under, and the scripts
	var script := _once("extends SimulatedArea2D\n\nvar hp := 3\nvar _glow := 1.0\n\n\n#@on(body_entered)\nfunc _in(_body: Node2D) -> void:\n\thp -= 1\n")
	var sword := func(animations: Dictionary, settings := {}, count := 1) -> Array:
		var library := _library(animations)
		var all := []
		for i in count:
			var it := _node(_body("Area2D"), "Sword%s" % (i + 1 if count > 1 else ""), script, [_node(PointLight2D.new(), "Light", {}, [])])
			var player := AnimationPlayer.new()
			player.add_animation_library("", library)
			it.add_child(_node(player, "AnimationPlayer", {}, []))
			for name: String in settings:
				it.set_indexed(name, settings[name])
			all.append(it)
		return [_root(all, true), null, [script]]
	var shape := str((sword.call({})[0].get_node("Sword").get_children().filter(PurrBuild._is_shape)[0] as Node).name)
	var says_of := func(what: String, animations: Dictionary, want: Array, settings := {}, count := 1) -> void:
		says.call("an animation that sets " + what, sword.call(animations, settings, count), want.map(func(text: String) -> String: return text.replace("SHAPE", "Sword/" + shape)))
	says_of.call("an area's Monitoring", {"attack": [[".:monitoring", [false, true, false]]]},
		["The animation attack sets Monitoring of Sword, which does nothing in the match. Set it in a tick instead."])
	says_of.call("...and Monitorable, and its shape", {"attack": [[".:monitoring", [false, true]], [".:monitorable", [false, true]], [shape + ":disabled", [true, false]]]},
		["The animation attack sets Monitoring and Monitorable of Sword and 1 more, which does nothing in the match. Set them in a tick instead."])
	says_of.call("a shape's Disabled and its size", {"attack": [[shape + ":disabled", [true, false]]], "grow": [[shape + ":shape:size", [Vector2(1, 1), Vector2(2, 2)]]]},
		["The animation attack sets Disabled of SHAPE, which does nothing in the match. Set it in a tick instead.",
		"The animation grow sets Shape > Size of SHAPE, which does nothing in the match. Set it in a tick instead."])
	says_of.call("where its shape is", {"swing": [[shape + ":position", [Vector2.ZERO, Vector2.ONE]]], "turn": [[shape + ":rotation", [0.0, 1.0]]], "grow": [[shape + ":scale", [Vector2.ONE, Vector2(2, 2)]]]},
		["The animation grow sets Scale of SHAPE, which does nothing in the match. Set the size of its Shape in a tick instead.",
		"The animation swing sets Position of SHAPE, which does nothing in the match. Set it in a tick instead.",
		"The animation turn sets Rotation of SHAPE, which does nothing in the match. Turn its body instead."])
	says_of.call("a simulated field", {"heal": [[".:hp", [1, 2]], [".:_glow", [1.0, 2.0]]]},
		["The animation heal sets `hp` of Sword, which does nothing in the match. Set it in a tick instead."])
	says_of.call("the Monitoring of three", {"attack": [[".:monitoring", [false, true]]]},
		["The animation attack sets Monitoring of Sword1 and 2 more, which does nothing in the match. Set them in a tick instead."], {}, 3)
	says_of.call("looks, what stays as the scene has it, and RESET", {"glow": [["Light:energy", [0.0, 1.0]], [".:modulate", [Color.RED, Color.BLUE]], [".:visible", [false, true]]],
		"stay": [[".:monitoring", [true, true]], [".:hp", [3]]], "RESET": [[".:monitoring", [false]]]}, [])
	# One the match plays sets what a track says of a shape and the like, and hears its Call Method keys. `tracks`: [a path, its
	# keys' values, or what it is at each second]
	var hero := func(tracks: Array) -> Array:
		var its := _animated()
		var lamp := OmniLight3D.new()
		its.root.find_child("Rig", true, false).add_child(_node(lamp, "Lamp", {}, []))
		for track: Array in tracks:
			var t: int = its.walk.add_track(Animation.TYPE_VALUE)
			its.walk.track_set_path(t, NodePath(track[0]))
			its.walk.value_track_set_update_mode(t, Animation.UPDATE_DISCRETE if track[1] is Dictionary else Animation.UPDATE_CONTINUOUS)
			for i in track[1].size():
				its.walk.track_insert_key(t, track[1].keys()[i] if track[1] is Dictionary else 0.1 * i, track[1].values()[i] if track[1] is Dictionary else track[1][i])
		if tracks.is_empty():
			its.walk.track_set_path(its.walk.add_track(Animation.TYPE_AUDIO), ^"Rig/Lamp")
			its.walk.audio_track_insert_key(its.walk.get_track_count() - 1, 0.0, AudioStreamWAV.new())
		return [its.root, null, its.scripts]
	says.call("an animation that the match plays", hero.call([["Rig/Held/Blade:collision_layer", [2]]]),
		["The animation Walk sets Collision Layer of Hero/Rig/Held/Blade, which does nothing in the match. Set it in a tick or on a Call Method key's signal."])
	says.call("...and that changes looks too, which each machine plays", hero.call([["Rig/Lamp:visible", [true, false]], ["Rig/Held/Blade:collision_layer", [2]]]),
		["The animation Walk sets Collision Layer of Hero/Rig/Held/Blade, which does nothing in the match. Set it in a tick or on a Call Method key's signal."])
	var at := "Rig/Held/Blade/Shape:"
	says.call("...that turns a hitbox on and sizes it", hero.call([[at + "disabled", {0.0: true, 0.2: false, 0.4: true}], [at + "shape:size", [Vector3.ONE, Vector3.ONE * 2]], [at + "position", [Vector3.ZERO, Vector3.UP]]]), [])
	says.call("...on for less than a tick", hero.call([[at + "disabled", {0.0: true, 0.2: false, 0.21: true}]]),
		["Walk has Rig/Held/Blade/Shape on for 0.01 s, less than a tick (0.017 s), so it can hit nothing. Make it longer, or raise the tick rate."])
	# One that the scene has off is on without RESET, as in Godot, which doesn't say so
	var resting := func(off: bool, rest := [], deterministic := true, of := "disabled") -> Array:
		var made: Array = hero.call([[at + "disabled", {0.0: off, 0.2: not off, 0.4: off}]])
		var root: Node = made[0]
		root.find_child("Blade", true, false).get_node("Shape").disabled = off
		(root.find_child("AnimationTree", true, false) as AnimationTree).deterministic = deterministic
		if not rest.is_empty():
			(root.find_child("AnimationPlayer", true, false) as AnimationPlayer).get_animation_library("").add_animation("RESET",
				_library({"RESET": [[at + of, rest]]}).get_animation("RESET"))
		return made
	says.call("...that turns one on which the scene has off, with no RESET", resting.call(true), ["There is no RESET animation, so Hero/Rig/Held/Blade/Shape is on while Stand plays. Add one with a track for Disabled, on."])
	says.call("...with one that hasn't the track", resting.call(true, [Vector3.ZERO], true, "position"),
		["The RESET animation has no track for Disabled of Hero/Rig/Held/Blade/Shape, so the shape is on while Stand plays. Add one, with Disabled on."])
	says.call("...with one", resting.call(true, [true]), [])
	says.call("...in a tree that isn't Deterministic", resting.call(true, [], false), ["Hero's AnimationTree has Deterministic off, but in the match a bone that an animation doesn't move goes back to its rest. Give every animation tracks for the same bones."])
	says.call("...that turns one off which the scene has on", resting.call(false), [])
	says.call("...that turns a shape", hero.call([[at + "rotation", [Vector3.ZERO, Vector3.UP]]]),
		["The animation Walk sets Rotation of Hero/Rig/Held/Blade/Shape, which does nothing in the match. Turn its body instead."])
	says.call("...that scales one", hero.call([[at + "scale", [Vector3.ONE, Vector3.ONE * 2]]]),
		["The animation Walk sets Scale of Hero/Rig/Held/Blade/Shape, which does nothing in the match. Animate the size of its Shape instead."])
	says.call("...and that plays a sound", hero.call([]),
		["The animation Walk plays a sound, which a PurrAnimator doesn't. Play it on a Call Method key's signal."])


func _library(animations: Dictionary) -> AnimationLibrary:
	var library := AnimationLibrary.new()
	for name: String in animations:
		var animation := Animation.new()
		for track: Array in animations[name]:
			var t := animation.add_track(Animation.TYPE_VALUE)
			animation.track_set_path(t, track[0])
			for i in track[1].size():
				animation.track_insert_key(t, 0.25 * i, track[1][i])
		library.add_animation(name, animation)
	return library


# What's said, as it's read: once for a thing with all it has, and once a scene for things alike
func _texts() -> void:
	var says := func(what: String, made: Array, want: Array) -> void:
		var said: Array = _built(made)[1]
		_held(what, said == want, said)
	var crates := func(count: int, settings: Dictionary) -> Array:
		var all := []
		for i in count:
			all.append(_node(_body("RigidBody3D"), "Crate%d" % (i + 1), {}, []))
			for name: String in settings:
				all[-1].set(name, settings[name])
		return [_root(all), null, []]
	says.call("a crate's Collision Priority", crates.call(1, {"collision_priority": 2.0}), ["Crate1 has Collision Priority set, which does nothing in the match. Set it back to 1.0."])
	says.call("...and that of 40", crates.call(40, {"collision_priority": 2.0}), ["Crate1 and 39 more have Collision Priority set, which does nothing in the match. Set it back to 1.0."])
	says.call("...and of none", crates.call(40, {}), [])
	says.call("two settings of one joint", _joint("HingeJoint3D", "3D", {"params/bias": 0.5, "solver_priority": 4}), ["It has Params > Bias and Solver Priority set, which do nothing in the match. Set them back to Godot's defaults."])
	var script := _once("extends SimulatedRigidBody3D" + TICKS + "\tpass\n")
	var first := _node(_body("RigidBody3D"), "First", script, [])
	first.process_physics_priority = -1
	var csharp := PurrBuild.new()   # (as PurrBuildCSharp walks a scene)
	csharp.fields_held = func(_node: Node) -> Array: return []
	var own := _root([first.duplicate()])
	csharp._walk(own, own, {script.path: true}, [])
	_held("a C# node's tick order", csharp.diagnostics.size() == 1 and csharp.diagnostics[0].message.ends_with("Order its tick with `[Before]` or `[After]` instead."), csharp.diagnostics)
	own.free()
	says.call("a simulated node's tick order", [_root([first]), null, [script]], ["First has Process Physics Priority set, which does nothing in the match. Order its tick with `#@before` or `#@after` instead."])
	var spaces := func(settings: Dictionary, walk := 1.0, loop := Animation.LOOP_LINEAR) -> Array:
		var its := _animated()
		its.walk.length = walk
		its.walk.loop_mode = loop
		for name: String in settings:
			its.space.set(name, settings[name])
			its.plane.set(name, settings[name])
		return [its.root, null, its.scripts]
	var beside := ["Hero's state Move and 1 more have Ping-Pong animations beside others, which the match doesn't play as Godot does. Make them all Ping-Pong."]
	says.call("blend spaces whose animations are of two lengths", spaces.call({}, 2.0), [])
	says.call("...and of two kinds", spaces.call({}, 2.0, Animation.LOOP_PINGPONG), [])
	says.call("...and carried on from one to the other", spaces.call({"blend_mode": 2}, 2.0, Animation.LOOP_PINGPONG), beside)
	if "sync_mode" in AnimationNodeBlendSpace1D.new():
		for mode in [2, 3]:
			says.call("...or kept in step", spaces.call({"sync_mode": mode, "cyclic_length": 4.0}, 2.0, Animation.LOOP_PINGPONG), beside)
			says.call("...of one kind", spaces.call({"sync_mode": mode, "cyclic_length": 4.0}, 2.0), [])
	if ClassDB.class_exists("AnimationNodeObserverBlendSpace"):   # From Godot 4.8 on
		var its := _animated()
		its.tree.set("parameters/Move/observer", ClassDB.instantiate("AnimationNodeObserverBlendSpace"))
		says.call("an observer of one", [its.root, null, its.scripts],
			["Hero's AnimationTree has an Observer on Move, which hears nothing under a PurrAnimator. Read the blend position in code instead."])
	_texts_of_tracks(says)
	var sleep := "physics/2d/time_before_sleep"
	var was: Variant = ProjectSettings.get_setting(sleep)
	ProjectSettings.set_setting(sleep, 2.0)
	says.call("a Project Setting", [_root([_node(_body("RigidBody2D"), "Ball", {}, []), _node(_body("RigidBody2D"), "Other", {}, [])], true), null, []],
		["Project Settings has Physics > 2D > Time Before Sleep changed, which does nothing in the match. Reset it."])
	ProjectSettings.set_setting(sleep, was)
	var up := "navigation/3d/default_up"
	ProjectSettings.set_setting(up, Vector3.BACK)
	var asks := _once(ASKS)
	var made := _built([_root([_region("Ground"), _node(Node3D.new(), "Asker", asks, [])]), null, [asks]])
	var codes: Array = build._navigation.problems(false).map(func(d: Dictionary) -> String: return d.code)
	_held("one of navigation's", made[1] == ["Project Settings has Navigation > 3D > Default Up changed, which does nothing in the match. Reset it."] and codes == ["PGD0092"], [made[1], codes])
	ProjectSettings.set_setting(up, Vector3.UP)
