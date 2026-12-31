## What Godot's Inspector and Project Settings have for what the match plays that does nothing there, so the build can say it of
## one that's changed (PGD0092). tests/settings_cases.gd changes every setting of every node the match plays, and fails where one
## does nothing and isn't here, as a new Godot's may, or is here and does something by now
@tool
class_name PurrBuildSettings
extends RefCounted


## {class: {setting: what to do about it, "" to set it back}}. A `?` stands for any one letter
const IGNORED := {
	"CollisionObject3D": {"collision_priority": ""},
	"CollisionObject2D": {"collision_priority": ""},
	"CSGShape3D": {"collision_priority": ""},
	"GridMap": {"collision_priority": "", "bake_navigation": "Bake a NavigationRegion3D over it instead."},
	"ConcavePolygonShape3D": {"backface_collision": ""},
	"Shape2D": {"custom_solver_bias": ""},
	"CollisionShape2D": {"one_way_collision_margin": ""},
	"CollisionPolygon2D": {"one_way_collision_margin": ""},
	"RayCast2D": {"skew": ""},
	"Joint2D": {"bias": ""},
	"PinJoint2D": {"softness": "Use a DampedSpringJoint2D for a soft one."},
	"TileSet": {"physics_layer_?/collision_priority": ""},
	"TileData": {"physics_layer_?/angular_velocity": "", "physics_layer_?/polygon_?/one_way_margin": ""},
	"AnimationTree": {"deterministic": "", "root_motion_local": ""},
	"AnimationNodeStateMachine": {"state_machine_type": "", "reset_ends": ""},
	"AnimationNodeStateMachineTransition": {"xfade_curve": "", "reset": ""},
	"AnimationNodeAnimation": {"advance_on_start": ""},
	"AnimationNodeBlendSpace1D": {"sync": "", "sync_mode": "Set it to Cyclic Mutable."},
	"AnimationNodeBlendSpace2D": {"sync": "", "sync_mode": "Set it to Cyclic Mutable."},
	"Node": {"process_physics_priority": "Order its tick with %s instead."},   # (of a simulated one)
}
## ...and with GodotPhysics3D. With Jolt they do nothing in Godot either
const IGNORED_OF_GODOT_PHYSICS := {
	"Shape3D": {"custom_solver_bias": ""},
	"Joint3D": {"solver_priority": ""},
	"PinJoint3D": {"params/bias": "", "params/damping": "", "params/impulse_clamp": ""},
	"HingeJoint3D": {"params/bias": "", "angular_limit/bias": "", "angular_limit/softness": "", "angular_limit/relaxation": ""},
	"SliderJoint3D": {"*/softness": "", "*/restitution": "", "*/damping": ""},
	"ConeTwistJoint3D": {"bias": "", "softness": "", "relaxation": ""},
	"Generic6DOFJoint3D": {"*_limit_?/softness": "", "*_limit_?/restitution": "", "*_limit_?/damping": "", "angular_limit_?/force_limit": "",
		"angular_limit_?/erp": ""},
}
## The Project Settings of physics the match steps without, by what it has: 2D bodies, 3D ones with GodotPhysics3D, or with Jolt
const PROJECT := {
	"2d": ["physics/2d/sleep_threshold_angular", "physics/2d/time_before_sleep", "physics/2d/solver/*"],
	"3d": ["physics/3d/sleep_threshold_angular", "physics/3d/time_before_sleep", "physics/3d/solver/*"],
	"jolt": ["physics/jolt_physics_3d/simulation/velocity_steps", "physics/jolt_physics_3d/simulation/position_steps",
		"physics/jolt_physics_3d/simulation/generate_all_kinematic_contacts", "physics/jolt_physics_3d/simulation/penetration_slop",
		"physics/jolt_physics_3d/simulation/speculative_contact_distance", "physics/jolt_physics_3d/simulation/baumgarte_stabilization_factor",
		"physics/jolt_physics_3d/simulation/sleep_time_threshold", "physics/jolt_physics_3d/simulation/continuous_cd_*",
		"physics/jolt_physics_3d/*/use_enhanced_internal_edge_removal", "physics/jolt_physics_3d/motion_queries/recovery_*",
		"physics/jolt_physics_3d/collisions/*", "physics/jolt_physics_3d/limits/max_linear_velocity"],
	"navigation": ["navigation/3d/default_up"],
}
## Those the match has as one of Godot's other values has them
const PLAYED_AS := {"sync_mode": 2}   # (Cyclic Mutable)

static var _of := {}   # [a class, whether with Jolt]: [[a setting's property, Godot's value, what to do about it], ...]


## Those of `it`, a node or a resource, that aren't as Godot has them: [[its property, Godot's value, what to do about it], ...]
static func changed(it: Object, jolt: bool) -> Array:
	var key := [it.get_class(), jolt]
	if not _of.has(key):
		_of[key] = _listed(key[0], jolt)
	var out: Array = _of[key].filter(func(one: Array) -> bool:
		var value: Variant = it.get(one[0].name)
		return not _same(value, one[1]) and value != PLAYED_AS.get(one[0].name))
	if out.is_empty():
		return out
	# (one the Inspector hides or greys out, as others of its settings make it, does nothing in Godot either. A blend space's
	# Sync Mode is never there: its own editor has it)
	var usage := {}
	for p in it.get_property_list():
		usage[p.name] = p.usage
	return out.filter(func(one: Array) -> bool:
		var now: int = usage.get(one[0].name, 0)
		return not now & PROPERTY_USAGE_READ_ONLY and now & PROPERTY_USAGE_EDITOR == one[0].usage & PROPERTY_USAGE_EDITOR)


static func _same(a: Variant, b: Variant) -> bool:
	return is_equal_approx(a, b) if a is float and b is float else a == b


static func _listed(cls: String, jolt: bool) -> Array:
	var names := {}
	var at := cls
	while at != "":
		names.merge(IGNORED.get(at, {}))
		if not jolt:
			names.merge(IGNORED_OF_GODOT_PHYSICS.get(at, {}))
		at = ClassDB.get_parent_class(at)
	var out := []
	for p in ClassDB.class_get_property_list(cls):
		for name: String in names:
			if p.usage & PROPERTY_USAGE_STORAGE and p.name.match(name):
				out.append([p, ClassDB.class_get_property_default_value(cls, p.name), names[name]])
	return out


## ...of a TileSet and its tiles, which have a setting for each physics layer, stored where it isn't as Godot has it
static func changed_of_tiles(set: TileSet, tiles: Array) -> Array:
	var out := {}
	for it: Object in [set] + tiles:
		for p in it.get_property_list():
			if p.usage & PROPERTY_USAGE_STORAGE and p.name.begins_with("physics_layer_"):
				for name: String in IGNORED[it.get_class()]:
					if p.name.match(name):
						var called := p.duplicate()
						called.name = p.name.get_slice("/", p.name.get_slice_count("/") - 1)
						out[called.name] = [called, 0.0 if called.name == "angular_velocity" else 1.0, IGNORED[it.get_class()][name]]
	return out.values()


## What to say of the Project Settings of a kind of PROJECT that aren't as Godot has them, "" where all are
static func said_of_project(kind: String) -> String:
	var names := []
	for p in ProjectSettings.get_property_list():
		if PROJECT[kind].any(func(name: String) -> bool: return p.name.match(name)) and not _same(ProjectSettings.get_setting(p.name), ProjectSettings.property_get_revert(p.name)):
			names.append(called(p.name).replace("2d", "2D").replace("3d", "3D"))
	if names.is_empty():
		return ""
	return "Project Settings has %s changed, which do%s nothing in the match. Reset %s." % [_all(names), "es" if names.size() == 1 else "", "it" if names.size() == 1 else "them"]


## What to say of `changed`, after the name of what has them: "Bias and Softness set, which do nothing in the match. Set ..."
static func said(changed: Array) -> String:
	var by := {"on": [], "off": [], "set": []}
	for one: Array in changed:
		by["set" if one[0].type != TYPE_BOOL else "off" if one[1] else "on"].append(called(one[0].name))
	var parts := []
	for how: String in by:
		if not by[how].is_empty():
			parts.append("%s %s" % [_all(by[how]), how])
	var one := changed.size() == 1
	var fix: String = changed[0][2]
	if not one:
		fix = "Turn them %s." % ("off" if by.off.is_empty() else "on") if by.set.is_empty() and (by.on.is_empty() or by.off.is_empty()) else "Set them back to Godot's defaults."
	elif fix == "":
		fix = "Turn it on." if not by.off.is_empty() else "Turn it off." if not by.on.is_empty() else "Clear it." if changed[0][0].type == TYPE_OBJECT \
			else "Set it back to %s." % _shown(changed[0][1], changed[0][0])
	return "%s, which do%s nothing in the match. %s" % [_all(parts), "es" if one else "", fix]


## A property as the Inspector has it: `angular_limit/bias` is Angular Limit > Bias
static func called(name: String) -> String:
	return " > ".join(Array(name.split("/")).map(func(part: String) -> String: return part.capitalize()))


static func _all(names: Array) -> String:
	return names[0] if names.size() == 1 else ", ".join(names.slice(0, -1)) + " and " + names[-1]


static func _shown(value: Variant, p: Dictionary) -> String:
	if p.hint == PROPERTY_HINT_ENUM:
		return p.hint_string.get_slice(",", int(value)).get_slice(":", 0)
	return String.num(value, 3) if value is float else str(value)
