## GDScript's own math in the match: what Purr's has no function for, or another rule for, which packages/godot has as
## Godot's source does. PurrLowerCtx asks for a call by its name.
@tool
class_name PurrLowerMath
extends RefCounted

# How many values it takes (the last may be left out where it has one of its own), its type ("" the first value's) and
# the Purr: {0}, {1} its values, {s} the vector it's called on
const GLOBALS := {
	"round": [1, "", "Godot.Round({0})"], "roundf": [1, "float", "Godot.Round({0})"], "roundi": [1, "int", "int(Godot.Round({0}))"],
	"acos": [1, "float", "Math.Acos(Math.Clamp({0}, -1.0, 1.0))"], "asin": [1, "float", "Math.Asin(Math.Clamp({0}, -1.0, 1.0))"],
	"fmod": [2, "float", "Godot.FMod({0}, {1})"], "fposmod": [2, "float", "Godot.FPosMod({0}, {1})"],
	"posmod": [2, "int", "Godot.PosMod({0}, {1})"], "wrapf": [3, "float", "Godot.Wrap({0}, {1}, {2})"],
	"wrapi": [3, "int", "Godot.WrapInt({0}, {1}, {2})"], "pingpong": [2, "float", "Godot.PingPong({0}, {1})"],
	"snapped": [2, "", "Godot.Snapped({0}, {1})"], "snappedf": [2, "float", "Godot.Snapped({0}, {1})"],
	"snappedi": [2, "int", "int(Godot.Snapped({0}, {1}))"], "inverse_lerp": [3, "float", "Godot.InverseLerp({0}, {1}, {2})"],
	"remap": [5, "float", "Godot.Remap({0}, {1}, {2}, {3}, {4})"],
	"angle_difference": [2, "float", "Godot.AngleDifference({0}, {1})"], "lerp_angle": [3, "float", "Godot.LerpAngle({0}, {1}, {2})"],
	"rotate_toward": [3, "float", "Godot.RotateToward({0}, {1}, {2})"], "ease": [2, "float", "Godot.Ease({0}, {1})"],
	"cubic_interpolate": [5, "float", "Godot.CubicInterpolate({0}, {1}, {2}, {3}, {4})"],
	"bezier_interpolate": [5, "float", "Godot.BezierInterpolate({0}, {1}, {2}, {3}, {4})"],
	"is_equal_approx": [2, "bool", "Godot.IsEqualApprox({0}, {1})"], "is_zero_approx": [1, "bool", "Godot.IsZeroApprox({0})"], "hash": [1, "int", "Godot.Hash({0})"]}

# What `hash` takes in the match: text, arrays and nodes have none there
const HASHED := ["int", "float", "bool", "Vector2", "Vector3", "Vector2i", "Vector3i", "Quaternion", "Color"]

const BOTH := {
	"direction_to": [1, "", "Math.Normalize({0} - {s})"], "limit_length": [1, "", "Godot.LimitLength({s}, {0})", "1.0"],
	"slide": [1, "", "Godot.Slide({s}, {0})"], "project": [1, "", "Godot.Project({s}, {0})"],
	"reflect": [1, "", "Godot.MirrorAbout({s}, {0})"], "sign": [0, "", "Math.Sign({s})"], "round": [0, "", "Godot.Round({s})"],
	"clamp": [2, "", "Math.Clamp({s}, {0}, {1})"], "clampf": [2, "", "Math.Clamp({s}, {0}, {1})"],
	"min": [1, "", "Math.Min({s}, {0})"], "max": [1, "", "Math.Max({s}, {0})"], "minf": [1, "", "Math.Min({s}, {0})"],
	"maxf": [1, "", "Math.Max({s}, {0})"], "snapped": [1, "", "Godot.Snapped({s}, {0})"], "snappedf": [1, "", "Godot.Snapped({s}, {0})"],
	"slerp": [2, "", "Godot.Slerp({s}, {0}, {1})"], "cubic_interpolate": [4, "", "Godot.CubicInterpolate({s}, {0}, {1}, {2}, {3})"],
	"bezier_interpolate": [4, "", "Godot.BezierInterpolate({s}, {0}, {1}, {2}, {3})"],
	"inverse": [0, "", "(1.0 / {s})"], "is_equal_approx": [1, "bool", "Godot.IsEqualApprox({s}, {0})"],
	"max_axis_index": [0, "int", "Godot.MaxAxis({s})"], "min_axis_index": [0, "int", "Godot.MinAxis({s})"],
	"is_zero_approx": [0, "bool", "Godot.IsZeroApprox({s})"], "is_normalized": [0, "bool", "(Math.Abs(Math.LengthSq({s}) - 1.0) < 0.001)"]}
const FLAT := {
	"rotated": [1, "", "Godot.Rotated({s}, {0})"], "orthogonal": [0, "", "Godot.Orthogonal({s})"], "cross": [1, "float", "Godot.Cross({s}, {0})"],
	"angle": [0, "float", "Godot.Angle({s})"], "angle_to": [1, "float", "Godot.AngleTo({s}, {0})"],
	"angle_to_point": [1, "float", "Godot.Angle({0} - {s})"], "aspect": [0, "float", "Godot.Aspect({s})"]}
const SOLID := {
	"rotated": [2, "", "(quaternion.AxisAngle({0}, {1}) * {s})"], "angle_to": [1, "float", "Godot.AngleTo({s}, {0})"],
	"signed_angle_to": [2, "float", "Godot.SignedAngleTo({s}, {0}, {1})"]}
# A Vector2i's and a Vector3i's, which give whole numbers
const WHOLE := {
	"length_squared": [0, "int", "Godot.LengthSq({s})"], "distance_squared_to": [1, "int", "Godot.DistanceSq({s}, {0})"],
	"sign": [0, "", "Math.Sign({s})"], "clamp": [2, "", "Math.Clamp({s}, {0}, {1})"], "clampi": [2, "", "Math.Clamp({s}, {0}, {1})"],
	"min": [1, "", "Math.Min({s}, {0})"], "mini": [1, "", "Math.Min({s}, {0})"], "max": [1, "", "Math.Max({s}, {0})"],
	"maxi": [1, "", "Math.Max({s}, {0})"], "snapped": [1, "", "Godot.Snapped({s}, {0})"], "snappedi": [1, "", "Godot.Snapped({s}, {0})"],
	"max_axis_index": [0, "int", "Godot.MaxAxis({s})"], "min_axis_index": [0, "int", "Godot.MinAxis({s})"]}

## What a call of this name is: [how many values, type, Purr], [] where the name isn't one of these. `on`: the type of
## the vector it's called on, "" for a global function
static func of(name: String, on := "") -> Array:
	if on == "":
		return GLOBALS.get(name, [])
	if on in ["Vector2i", "Vector3i"]:
		return FLAT.aspect if name == "aspect" and on == "Vector2i" else WHOLE.get(name, [])
	if not on in ["Vector2", "Vector3"]:
		return []
	return BOTH.get(name, (FLAT if on == "Vector2" else SOLID).get(name, []))


## The Purr of one, for `lower`'s game. Each value is [Purr, type]
static func written(call: Array, on: String, args: Array, lower) -> String:
	var said := {"s": _whole(on)}
	for i in args.size():
		said[str(i)] = args[i][0] if not "{%d} -" % i in call[2] else _whole(args[i][0])
	if args.size() < call[0]:
		said[str(args.size())] = call[3]
	return call[2].format(said)


# One operand of what's written around it
static func _whole(text: String) -> String:
	return "(%s)" % text if " " in text and not (text.begins_with("float") and text.ends_with(")") and text.count("(") == 1) else text
