## Collision layers and masks as Godot has them, in the Purr of a GDScript game's scenes (PurrLower) and a C# game's
## (PurrBuildCSharp). What a body, a ray, a wheel or a character meets is a mark in the text till every body is known,
## and `resolve` writes them all. packages/godot/filters.purr has the rule, and does the same for what code sets.
@tool
class_name PurrLowerLayers
extends RefCounted


## A body's CollisionFilter, one of its entity's components. `deaf`: an Area's whose Monitoring is off
static func body(b: Dictionary) -> String:
	return "@@filter:%d:%d:%s@@" % [int(b.get("layer", 1)) & 0xFFFFFFFF, int(b.get("mask", 1)) & 0xFFFFFFFF,
		{"Area": "deaf" if b.get("deaf", false) else "area", "Static": "still", "Kinematic": "still", "Character": "still"}.get(b.get("type", ""), "solid")]


## ...and that of a shape past its first of a kind, an entity of its own (a Part): its body's, or its own where the shape
## has a layer and mask itself (a TileMapLayer's, of another physics layer than its first)
static func part(b: Dictionary, shape := {}) -> String:
	if shape.has("layer"):
		return apart({"layer": shape.layer, "mask": shape.mask, "type": b.get("type", "")})
	return body(b).trim_suffix("@@") + "-part@@"


## ...and that of a part with layers of its own, whatever its body's are: a TileMapLayer's further physics layers
static func apart(b: Dictionary) -> String:
	return body(b).trim_suffix("@@") + "-apart@@"


## A ray's QueryFilter, the last of its call's arguments, with the comma before it
static func ray(mask: int) -> String:
	return ", @@ray:%d@@" % mask


## A field of a character's component, and those of a wheel's, with others before them
static func character(mask: int) -> String:
	return "@@character:%d@@" % mask


static func wheel(mask: int) -> String:
	return "@@wheel:%d@@" % mask


## ...and of a RayCast node's (Godot.RayCast), with the comma before it
static func raycast(mask: int) -> String:
	return ", @@raycast:%d@@" % mask


## `text` with its marks written, and in `lower` what that takes of packages/godot. Nothing is written where every body is
## on layer 1 with mask 1, as Godot's are at first, which is Box's own filter. What the match's code does of layers: it
## reads or sets them (`kept`: each body has its own too), a query's mask may leave layer 1 out, which the scenes don't say
## (`masked`), and it asks which bodies are Areas (`tagged`)
static func resolve(lower, text: String, code := {}) -> String:
	var kept: bool = code.get("kept", false)
	# (Box3D has a shape with no filter on every layer, and Box2D on the first)
	var active: bool = kept or (code.get("masked", false) and not lower.flat)
	var bodies := {}   # each mark: [layer, mask, whether it's an Area's, whose part it is ("-part", "-apart" or "" for a body's own), the mask Box's filter asks by, whether its Monitoring is off]
	for m in RegEx.create_from_string("@@filter:(\\d+):(\\d+):(solid|still|area|deaf)(-part|-apart)?@@").search_all(text):
		var b := [int(m.get_string(1)), int(m.get_string(2)), m.get_string(3) in ["area", "deaf"], m.get_string(4)]
		b.append(0 if m.get_string(3) in ["still", "deaf"] else b[1])   # A body physics doesn't move is held up by nothing
		b.append(m.get_string(3) == "deaf")
		bodies[m.get_string(0)] = b
		active = active or b[0] != 1 or b[1] != 1 or b[5]
	for mark: String in bodies:
		var b: Array = bodies[mark]
		var has := PackedStringArray()
		if active:
			has.append("%s.CollisionFilter { category = %s, mask = %s }" % [lower.box(), literal(category(b[0], b[4])), literal(mask_of(b[0], b[4], b[2]))])
		if kept and b[3] == "-part":
			has.append(lower.box() + ".FiltersAsBody")
		elif kept and b[3] == "":
			has.append("Godot.Layers { layer = %s, mask = %s%s }" % [literal(b[0]), literal(b[1]), ", deaf = true" if b[5] else ""])
			if b[2] and code.get("tagged", false):
				has.append("Godot.Area")
		# One of a list of components, or a line of its own in a prefab
		text = RegEx.create_from_string("(?m)^( *)%s;\\n" % mark).sub(text, "".join(Array(has).map(func(c: String) -> String: return "$1%s;\n" % c)), true)
		text = text.replace(", " + mark, "" if has.is_empty() else ", " + ", ".join(has))
	for m in RegEx.create_from_string(", @@(ray|character|wheel|raycast):(-?\\d+)@@").search_all(text):
		var mask := int(m.get_string(2)) & 0xFFFFFFFF
		var written := ""
		# Where no body has a filter they're all on layer 1: a query that meets it meets them all, as it does with none of its
		# own, and another meets nothing
		if not active and (mask & 1) == 0:
			mask = 0
		if active or mask == 0:
			written = {"ray": ", %s.QueryFilter { category = -1, mask = %s }" % [lower.box(), literal(mask)], "character": ", meets = " + literal(mask),
				"wheel": ", category = -1, mask = " + literal(mask), "raycast": "" if mask == 1 else ", mask = " + literal(mask)}[m.get_string(1)]
		text = text.replace(m.get_string(0), written)
	return text


# Godot.Category and Godot.MaskOf, of a body whose layers the scene says
static func category(layer: int, mask: int) -> int:
	return layer | (mask << 32)


static func mask_of(layer: int, mask: int, area: bool) -> int:
	return mask if area else mask | (layer << 32)


## As Purr: a hex literal with layer 32 set would be an int's below zero, and one with the top bit no long's
static func literal(value: int) -> String:
	if value < 0:
		return "((0x%xL << 32) | 0x%xL)" % [(value >> 32) & 0xFFFFFFFF, value & 0xFFFFFFFF]
	return "0x%x%s" % [value, "L" if value >= 0x80000000 and value <= 0xFFFFFFFF else ""]
