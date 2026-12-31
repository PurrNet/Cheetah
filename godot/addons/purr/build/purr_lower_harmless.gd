## What does nothing: Godot's members and Cheetah's that only give a value, so that it's the same whether they're called or
## not. It's one list, by each member's full name, and all that isn't in it is taken to do something: a call of it that comes to
## no line is said (PUR0001), it keeps its place among other calls, and it's made once. The game's own functions are never in it.
##
## A member goes in when it changes nothing at all, its own next answer included: `randi` gives another each time, and an
## agent's `get_next_path_position` moves it on along its path, so neither is here.
## (tests/effects_coverage.gd: each name is a member there is, and one that nobody listed does something.)
@tool
class_name PurrLowerHarmless
extends RefCounted

const LIST := {
	# Godot's own functions and GDScript's, called by a name alone
	"": "abs absf absi acos acosh angle_difference asin asinh atan atan2 atanh bezier_derivative bezier_interpolate ceil ceilf ceili char clamp clampf clampi convert cos cosh "
			+ "cubic_interpolate cubic_interpolate_angle cubic_interpolate_angle_in_time cubic_interpolate_in_time db_to_linear deg_to_rad ease error_string exp floor floorf floori fmod "
			+ "fposmod hash inverse_lerp is_equal_approx is_finite is_inf is_instance_of is_instance_valid is_nan is_same is_zero_approx len lerp lerp_angle lerpf linear_to_db load log "
			+ "max maxf maxi min minf mini move_toward nearest_po2 ord pingpong posmod pow preload rad_to_deg range remap rotate_toward round roundf roundi sign signf signi sin sinh "
			+ "smoothstep snapped snappedf snappedi sqrt step_decimals str tan tanh type_convert type_exists type_string typeof wrap wrapf wrapi",
	"String": "begins_with bigrams casecmp_to contains containsn count countn ends_with find findn format get_slice hash is_empty is_valid_float is_valid_int join left length lpad match "
			+ "matchn nocasecmp_to pad_decimals pad_zeros repeat replace replacen reverse rfind rfindn right rpad similarity split strip_edges substr to_float to_int to_lower to_upper "
			+ "trim_prefix trim_suffix unicode_at",
	"Array": "all any back bsearch count duplicate filter find find_custom front get has hash is_empty is_read_only map max min reduce rfind size slice",
	"Dictionary": "duplicate find_key get has has_all hash is_empty is_read_only keys size values",
	"Vector2": "abs angle angle_to angle_to_point aspect bezier_derivative bezier_interpolate bounce ceil clamp clampf cross cubic_interpolate cubic_interpolate_in_time direction_to "
			+ "distance_squared_to distance_to dot floor from_angle is_equal_approx is_finite is_normalized is_zero_approx length length_squared lerp limit_length max max_axis_index maxf "
			+ "min min_axis_index minf move_toward normalized orthogonal posmod posmodv project reflect rotated round sign slerp slide snapped snappedf",
	"Vector3": "abs angle_to bezier_derivative bezier_interpolate bounce ceil clamp clampf cross cubic_interpolate cubic_interpolate_in_time direction_to distance_squared_to distance_to "
			+ "dot floor inverse is_equal_approx is_finite is_normalized is_zero_approx length length_squared lerp limit_length max max_axis_index maxf min min_axis_index minf "
			+ "move_toward normalized octahedron_encode outer posmod posmodv project reflect rotated round sign signed_angle_to slerp slide snapped snappedf",
	"Vector4": "abs ceil clamp clampf distance_squared_to distance_to dot floor inverse is_equal_approx is_finite is_normalized is_zero_approx length length_squared lerp max min "
			+ "normalized round sign snapped",
	"Vector2i": "abs aspect clamp clampi distance_squared_to distance_to length length_squared max max_axis_index maxi min min_axis_index mini sign snapped snappedi",
	"Vector3i": "abs clamp clampi distance_squared_to distance_to length length_squared max max_axis_index maxi min min_axis_index mini sign snapped snappedi",
	"Quaternion": "angle_to dot exp from_euler get_angle get_axis get_euler inverse is_equal_approx is_finite is_normalized length length_squared log normalized slerp slerpni "
			+ "spherical_cubic_interpolate",
	"Basis": "determinant from_euler get_euler get_rotation_quaternion get_scale inverse is_equal_approx looking_at orthonormalized rotated scaled slerp transposed",
	"Transform2D": "affine_inverse basis_xform basis_xform_inv get_origin get_rotation get_scale interpolate_with inverse is_equal_approx looking_at orthonormalized rotated rotated_local "
			+ "scaled scaled_local translated translated_local",
	"Transform3D": "affine_inverse interpolate_with inverse is_equal_approx looking_at orthonormalized rotated rotated_local scaled scaled_local translated translated_local",
	"Color": "blend clamp darkened from_hsv get_luminance inverted is_equal_approx lerp lightened to_html",
	"Rect2": "abs encloses expand get_area get_center grow grow_individual grow_side has_area has_point intersection intersects is_equal_approx is_finite merge",
	"Rect2i": "abs encloses expand get_area get_center grow grow_individual grow_side has_area has_point intersection intersects merge",
	"AABB": "abs encloses expand get_center get_endpoint get_longest_axis get_longest_axis_index get_longest_axis_size get_shortest_axis get_shortest_axis_index get_shortest_axis_size "
			+ "get_support get_volume grow has_point has_surface has_volume intersection intersects intersects_plane intersects_ray intersects_segment is_equal_approx is_finite merge",
	# The scene's nodes and what they give
	"Object": "get get_class get_instance_id get_meta has_meta has_method has_signal is_class is_queued_for_deletion",
	"Node": "can_process find_child find_children find_parent get_child get_child_count get_children get_groups get_index get_multiplayer_authority get_node get_node_or_null get_parent "
			+ "get_path get_path_to get_physics_process_delta_time get_process_delta_time get_tree get_viewport has_node is_ancestor_of is_greater_than is_in_group is_inside_tree "
			+ "is_node_ready",
	"Node3D": "get_global_basis get_global_position get_global_rotation get_global_transform get_parent_node_3d get_position get_quaternion get_rotation get_scale get_transform "
			+ "get_world_3d is_visible is_visible_in_tree to_global to_local",
	"Node2D": "get_angle_to get_global_position get_global_rotation get_global_scale get_position get_rotation get_scale to_global to_local",
	"CanvasItem": "get_canvas_transform get_global_mouse_position get_global_transform get_local_mouse_position get_transform get_viewport_rect get_world_2d is_visible is_visible_in_tree",
	"CollisionObject2D": "get_collision_layer_value get_collision_mask_value get_rid",
	"CollisionObject3D": "get_collision_layer_value get_collision_mask_value get_rid",
	"PhysicsBody2D": "get_gravity test_move",
	"PhysicsBody3D": "get_axis_lock get_gravity test_move",
	"CharacterBody2D": "get_floor_angle get_floor_normal get_last_motion get_last_slide_collision get_platform_velocity get_position_delta get_real_velocity get_slide_collision "
			+ "get_slide_collision_count get_wall_normal is_on_ceiling is_on_ceiling_only is_on_floor is_on_floor_only is_on_wall is_on_wall_only",
	"CharacterBody3D": "get_floor_angle get_floor_normal get_last_motion get_last_slide_collision get_platform_angular_velocity get_platform_velocity get_position_delta get_real_velocity "
			+ "get_slide_collision get_slide_collision_count get_wall_normal is_on_ceiling is_on_ceiling_only is_on_floor is_on_floor_only is_on_wall is_on_wall_only",
	"RigidBody2D": "get_colliding_bodies get_contact_count",
	"RigidBody3D": "get_colliding_bodies get_contact_count get_inverse_inertia_tensor",
	"Area2D": "get_overlapping_areas get_overlapping_bodies has_overlapping_areas has_overlapping_bodies overlaps_area overlaps_body",
	"Area3D": "get_overlapping_areas get_overlapping_bodies has_overlapping_areas has_overlapping_bodies overlaps_area overlaps_body",
	"KinematicCollision2D": "get_angle get_collider get_collider_velocity get_depth get_normal get_position get_remainder get_travel",
	"KinematicCollision3D": "get_angle get_collider get_collider_velocity get_collision_count get_depth get_normal get_position get_remainder get_travel",
	"RayCast2D": "get_collider get_collision_mask_value get_collision_normal get_collision_point is_colliding",
	"RayCast3D": "get_collider get_collision_face_index get_collision_mask_value get_collision_normal get_collision_point is_colliding",
	"ShapeCast3D": "get_closest_collision_safe_fraction get_closest_collision_unsafe_fraction get_collider get_collision_count get_collision_normal get_collision_point is_colliding",
	"VehicleWheel3D": "get_contact_body get_contact_normal get_contact_point get_rpm get_skidinfo is_in_contact",
	"NavigationObstacle3D": "get_avoidance_layer_value get_radius get_rid",
	"NavigationRegion3D": "get_navigation_layer_value get_rid is_enabled",
	"NavigationLink3D": "get_end_position get_enter_cost get_global_end_position get_global_start_position get_navigation_layer_value get_navigation_layers get_start_position get_travel_cost "
			+ "is_bidirectional is_enabled",
	"TileMapLayer": "get_cell_alternative_tile get_cell_atlas_coords get_cell_source_id get_cell_tile_data get_neighbor_cell get_surrounding_cells get_used_cells get_used_cells_by_id "
			+ "get_used_rect is_cell_flipped_h is_cell_flipped_v is_cell_transposed is_collision_enabled is_enabled local_to_map map_to_local",
	"TileData": "get_collision_polygons_count get_custom_data get_custom_data_by_layer_id get_probability get_terrain get_terrain_set has_custom_data",
	"Viewport": "get_camera_2d get_camera_3d get_mouse_position get_visible_rect",
	"Camera2D": "get_screen_center_position get_target_position",
	"Camera3D": "is_position_behind is_position_in_frustum project_local_ray_normal project_position project_ray_normal project_ray_origin unproject_position",
	"PhysicsDirectSpaceState2D": "cast_motion collide_shape get_rest_info intersect_point intersect_ray intersect_shape",
	"PhysicsDirectSpaceState3D": "cast_motion collide_shape get_rest_info intersect_point intersect_ray intersect_shape",
	"PhysicsRayQueryParameters2D": "create",
	"PhysicsRayQueryParameters3D": "create",
	"PackedScene": "can_instantiate instantiate",
	"SceneTree": "create_timer get_current_scene get_first_node_in_group get_frame get_node_count_in_group get_nodes_in_group get_root has_group",
	"ResourceLoader": "exists load",
	"Input": "get_action_raw_strength get_action_strength get_axis get_joy_axis get_vector is_action_just_pressed is_action_just_released is_action_pressed is_anything_pressed "
			+ "is_joy_button_pressed is_key_pressed is_mouse_button_pressed is_physical_key_pressed",
	"Curve": "sample sample_baked",
	# Cheetah's
	"Simulated": "find_all rewind_2d rewind_3d",
	"Audience": "contains from only",
	"Chunks": "chunk_at",
	"Navigation": "nearest raycast",
	"Navigation.NavMesh": "from_mesh",
	"Geometry.Bounds": "center extents",
	"Geometry.MeshData": "get_bounds triangle_count valid",
	"PlayerCamera": "of",
	"PurrAnimator": "get_bool get_current_state_info get_float get_integer get_layer_index get_layer_name get_layer_weight get_next_state_info get_transition_info has_state is_in_transition "
			+ "string_to_hash",
	"PurrAnimator.StateInfo": "is_name is_tag",
	"PurrAnimator.TransitionInfo": "is_user_name",
	"PurrNavigationAgent3D": "distance_to_target get_avoidance_layer_value get_avoidance_mask_value get_current_navigation_path get_current_navigation_path_index get_navigation_layer_value "
			+ "is_target_reached",
}
## What `new` only makes a value of, or a call of its name
const MADE := "AABB Array Basis Callable Color Dictionary NodePath PackedByteArray PackedColorArray PackedFloat32Array PackedInt32Array PackedStringArray PackedVector2Array PackedVector3Array " \
		+ "Plane Projection Quaternion Rect2 Rect2i String StringName Transform2D Transform3D Vector2 Vector2i Vector3 Vector3i Vector4 Vector4i bool float int " \
		+ "Audience BoxShape3D CapsuleShape2D CapsuleShape3D CircleShape2D CylinderShape3D Geometry.Bounds Geometry.MeshData Navigation.NavMesh NavigationObstacle3D " \
		+ "PhysicsPointQueryParameters2D PhysicsPointQueryParameters3D PhysicsRayQueryParameters2D PhysicsRayQueryParameters3D PhysicsShapeQueryParameters2D PhysicsShapeQueryParameters3D " \
		+ "RandomNumberGenerator RectangleShape2D SphereShape3D TrackedTransform"

static var _listed := {}


## Every name listed: `Vector3.dot`, `.absf` of a function called by its name alone, and `new Vector3`
static func names() -> Dictionary:
	if _listed.is_empty():
		var all := {}
		for type: String in LIST:
			for member: String in LIST[type].split(" "):
				all["%s.%s" % [type, member]] = true
		for type in MADE.split(" "):
			all["new " + type] = true
		_listed = all
	return _listed


## Whether the call `e` is of a member on the list
static func has(ctx: PurrLowerCtx, e: Dictionary) -> bool:
	var named := full_name(ctx, e)
	return names().has(named) and not (named.ends_with(".test_move") and e.args.size() > 2)   # (which writes what it met in the third)


## The full name of what `e` calls, "" for a function of the game's or one nothing is known of
static func full_name(ctx: PurrLowerCtx, e: Dictionary) -> String:
	var c: Dictionary = e.callee
	if c.k == "name":
		if ctx.lower.has_function(c.id) or c.id == "super":
			return ""
		var base: String = ctx.info.get("base", "")
		var own := _of_node(base, c.id) if base != "" else ""
		return own if own != "" else "new " + c.id if names().has("new " + c.id) else "." + c.id
	if c.k != "attr":
		return ""
	var type := _named(ctx, c.obj)
	if c.name == "new":
		return "new " + type if type != "" else ""   # (one of the game's with an `_init` is a function by now: PurrLowerData)
	if type == "":
		type = _type(ctx, c.obj)
	if type == "" or type.begins_with("Entity") and ctx.lower.has_function(c.name):
		return ""
	if type.begins_with("Entity"):
		var cls := type.get_slice(":", 1) if ":" in type else ""
		var of := _of_node(ctx.lower._classes[cls].base if ctx.lower._classes.has(cls) else cls, c.name)
		return of
	return "%s.%s" % [type, c.name]


# The class or type `e` names, "" where it's a value
static func _named(ctx: PurrLowerCtx, e: Dictionary) -> String:
	var text := PurrLowerOrder.text(e) if e.k in ["name", "attr"] else ""
	if text == "" or ctx.locals.has(text.get_slice(".", 0)):
		return ""
	if ctx._enum_of(e) != "":
		return "Dictionary"
	if text in ["Geometry.Mesh", "Geometry.MeshData"]:
		return "Geometry.MeshData"
	return text if LIST.has(text) or names().has("new " + text) or ClassDB.class_exists(text) and not ctx.lower._classes.has(text) else ""


# What a value is
static func _type(ctx: PurrLowerCtx, e: Dictionary) -> String:
	var type: String = ctx.locals.get(e.id, "") if e.k == "name" else ""
	if not type in ["Ray", "Collision", "Space", "Waypoint", "Crossing", "ShapeHits"]:   # (whose names say whether there is one, or what it has)
		type = ctx._quietly(e)[1].trim_suffix("?")
	if type == "":
		type = {"viewport": "Viewport", "camera_3d": "Camera3D", "camera_2d": "Camera2D"}.get(ctx._screenish(e).get("object", ""), "")
	if type == "":
		type = _godots(ctx, e)
	for sort in ["Array", "Dictionary"]:
		if type.begins_with(sort + "["):
			return sort
	if type.begins_with("Query:"):
		return "Array"
	return {"ShapeHits": "Array", "Ray": "Dictionary", "Waypoint": "Dictionary", "Crossing": "Dictionary", "Collision": "KinematicCollision3D", "Space": "PhysicsDirectSpaceState3D", "StringName": "String", "Geometry.Mesh": "Geometry.MeshData", "PurrAnimatorStateInfo": "PurrAnimator.StateInfo", "PurrAnimatorTransitionInfo": "PurrAnimator.TransitionInfo"}.get(type, type)


# What a value is that the match has no type for, as Godot says it: `get_viewport().get_camera_3d()` is a Camera3D
static func _godots(ctx: PurrLowerCtx, e: Dictionary) -> String:
	match e.k:
		"paren":
			return _godots(ctx, e.e)
		"name":
			return _part(_native(ctx.info.get("base", "")), e.id)
		"attr":
			return _part(_native(ctx.info.get("base", "")) if e.obj.k == "name" and e.obj.id == "self" else _type(ctx, e.obj), e.name)
		"call":
			var named := full_name(ctx, e)
			var of := named.get_slice(".", 0)
			for method in ClassDB.class_get_method_list(of, true) if ClassDB.class_exists(of) else []:
				if method.name == named.get_slice(".", 1):
					return _said(method["return"])
			return of if named.ends_with(".create") else ""
	return ""


static func _part(of: String, member: String) -> String:
	if of.begins_with("Transform") and member == "basis":
		return "Basis"
	for property in ClassDB.class_get_property_list(of) if ClassDB.class_exists(of) else []:
		if property.name == member:
			return _said(property)
	return ""


static func _said(value: Dictionary) -> String:
	return str(value["class_name"]) if value.type == TYPE_OBJECT else type_string(value.type) if value.type != TYPE_NIL else ""


const NODES := ["Node3D", "Node2D", "CharacterBody3D", "RigidBody3D", "AnimatableBody3D", "VehicleBody3D", "Area3D", "CharacterBody2D", "RigidBody2D", "AnimatableBody2D", "Area2D"]


# Godot's class under one of Cheetah's: CharacterBody3D of SimulatedCharacterBody3D
static func _native(cls: String) -> String:
	var godots := cls.trim_prefix("Simulated")
	return godots if ClassDB.class_exists(godots) else {"SimulatedIdentity": "Node3D", "SimulatedIdentity2D": "Node2D", "SimulatedComponent": "Node"}.get(cls, "")


# `member` of a node of the class `cls`, by the class of Godot's that has it: `Node.get_parent`. Of any node's where `cls` is ""
static func _of_node(cls: String, member: String) -> String:
	var godots := _native(cls)
	var from: Array = [godots] if godots != "" else NODES
	for of: String in from:
		if ClassDB.class_has_method(of, member):
			while ClassDB.class_has_method(ClassDB.get_parent_class(of), member):
				of = ClassDB.get_parent_class(of)
			return "%s.%s" % [of, member]
	return ""
