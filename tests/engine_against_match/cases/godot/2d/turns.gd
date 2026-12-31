## Nodes turned by their angle, which Godot keeps as a script set it: past a whole round
extends "res://harness/cases_2d.gd"

const ANGLES := {"number": {"within": 0.005, "ticks": 0}, "turn": {"within": 0.5, "ticks": 0}, "count": {"ticks": 0}}
const WAYS := 17   # those of scripts/turner.gd
# Plain nodes that others stand on: where one is, how it's turned (degrees) and scaled
const PLAIN := {
	"turned": [Vector2(100, 200), 60.0, Vector2.ONE],
	"scaled": [Vector2(100, 200), 60.0, Vector2(2, 2)],
	"uneven": [Vector2(100, 200), 0.0, Vector2(3, 1)],
	"mirrored": [Vector2(100, 200), 60.0, Vector2(-1, 1)],
}


func _node(name: String, file: String, values := {}, turned := 0.0, under: Node = null) -> Node:
	var node := add(Node2D.new(), name, under) as Node2D
	node.rotation = turned
	return script(node, file, values)


func _plain(which: String) -> Node2D:
	var node := add(Node2D.new(), "Plain") as Node2D
	node.position = PLAIN[which][0]
	node.rotation_degrees = PLAIN[which][1]
	node.scale = PLAIN[which][2]
	return node


# 60 random ways to turn a node, for scripts/turner.gd
func _ways(seed_of_it: int) -> Dictionary:
	var random := RandomNumberGenerator.new()
	random.seed = seed_of_it
	var ways: Array[int] = []
	var by: Array[float] = []
	for tick in 60:
		ways.append(random.randi() % WAYS)
		by.append(random.randf_range(-7, 7))
	return {"ways": ways, "by": by}


func _tiles(solid: bool) -> TileMapLayer:
	var tiles := TileSet.new()
	tiles.tile_size = Vector2i(16, 16)
	if solid:
		tiles.add_physics_layer()
	var atlas := TileSetAtlasSource.new()
	atlas.texture = PlaceholderTexture2D.new()
	atlas.texture.size = Vector2(16, 16)
	atlas.texture_region_size = Vector2i(16, 16)
	tiles.add_source(atlas, 0)
	atlas.create_tile(Vector2i.ZERO)
	if solid:
		var tile := atlas.get_tile_data(Vector2i.ZERO, 0)
		tile.add_collision_polygon(0)
		tile.set_collision_polygon_points(0, 0, [Vector2(-8, -8), Vector2(8, -8), Vector2(8, 8), Vector2(-8, 8)])
	var layer := TileMapLayer.new()
	layer.tile_set = tiles
	for x in 3:
		layer.set_cell(Vector2i(x, 0), 0, Vector2i.ZERO)
	return layer


func cases() -> void:
	scenario("wheel_rolls", 4.0, "A wheel rolls by `rotation += turn`, and counts its rounds.", ANGLES)
	watch(_node("Wheel", "wheel", {}, 0.5), "turn angle rounds")
	scenario("wheel_starts_turned", 0.5, "A wheel that the scene has turned three rounds already.", ANGLES)
	watch(_node("Wheel", "wheel", {}, 20.0), "turn angle rounds")

	scenario("children_start_turned", 0.5, "Wheels under a turned node, one of them turned three rounds already and one just past half a turn.", ANGLES)
	var above := _node("Above", "turned", {}, 0.4)
	watch(_node("Rounds", "wheel", {}, 20.0, above), "turn angle rounds")
	watch(_node("Half", "wheel", {}, -3.5, above), "turn angle rounds")
	scenario("made_with_a_child_turned", 1.0, "A node makes a scene that has a node turned three rounds already.",
		ANGLES.merged({"number": {"within": 0.005, "ticks": 1}}, true))   # (which of the two runs first is another matter)
	after(0.1)
	watch(_node("Nester", "nester", {}, 0.5), "angle")

	for how: String in ["itself", "through_a_function"]:
		for whose: String in ["child", "other"]:
			scenario("turns_a_%s_%s" % [whose, how], 3.0, "A node turns a %s node of its by its angle, %s." % [whose, how.replace("_", " ")], ANGLES)
			var turns := _node("Turns", "turns_others", {"by": 4.0, "through": how != "itself"}, 0.4)
			var on := _node("On", "turned", {}, 0.7, turns if whose == "child" else null)
			turns.set("on", on)
			watch(turns, "angle")
			watch(on, "turn")

	scenario("turns_those_in_a_list", 3.0, "A node turns a child and another node by the angle each has, each from a list it was put in.", ANGLES)
	var lists := _node("Lists", "turns_a_list", {"by": 4.0}, 0.4)
	var first := _node("One", "turned", {}, 0.7, lists)
	var second := _node("Other", "turned", {}, 0.7)
	lists.set("one", first)
	lists.set("other", second)
	watch(lists, "angle other_angle")
	watch(first, "turn")
	watch(second, "turn")

	scenario("aims_one_under_a_turned_node", 3.0, "A node has another, under a turned node, look at a place that goes round it.", ANGLES)
	var above_it := _node("Above", "turned", {}, 0.9)
	var aimed := _node("On", "turned", {}, 0.2, above_it)
	var aims := _node("Aims", "aims_another")
	aims.set("on", aimed)
	watch(aims, "angle")
	watch(aimed, "turn")

	for solid: bool in [false, true]:
		scenario("turns_tiles%s" % ("_that_collide" if solid else ""), 3.0, "A node turns a TileMapLayer%s by its angle, past whole rounds." % (" whose tiles collide" if solid else ""), ANGLES)
		var turns := _node("Turns", "turns_tiles", {"by": 4.0})
		var tiles := add(_tiles(solid), "Tiles") as TileMapLayer
		tiles.rotation = 0.7
		turns.set("tiles", tiles)
		watch(turns, "angle degrees heading")
		watch(tiles, "turn")

	scenario("made_with_an_angle", 1.0, "A node makes another with an angle past a round, and turns it on.", ANGLES)
	after(0.1)   # (when a node made in a tick first runs is another matter)
	watch(_node("Maker", "maker", {}, 0.5), "angle heading")

	# Every way there is to set a node's angle, or to have Godot work it out anew, one a tick
	for i in 8:
		scenario("turned_every_way_%d" % (i + 1), 1.0, "A node sets its angle and turns and moves itself, 60 random ways, and reads its angle after each.", ANGLES)
		watch(_node("Turner", "turner", _ways(i + 1), 0.8), "turn angle")

	# The same on a plain node: the angle is the one on it, as a script set it
	for plain: String in PLAIN:
		scenario("wheel_rolls_under_%s" % plain, 4.0, "A wheel under a %s parent rolls by `rotation += turn`, and counts its rounds." % plain, ANGLES)
		watch(_node("Wheel", "wheel", {}, 0.5, _plain(plain)), "turn angle rounds")
		scenario("wheels_start_turned_under_%s" % plain, 0.5, "Wheels under a %s parent, one of them turned three rounds already and one just past half a turn." % plain, ANGLES)
		var on_it := _plain(plain)
		watch(_node("Rounds", "wheel", {}, 20.0, on_it), "turn angle rounds")
		watch(_node("Half", "wheel", {}, -3.5, on_it), "turn angle rounds")
		for how: String in ["itself", "through_a_function"]:
			scenario("turns_one_under_%s_%s" % [plain, how], 3.0, "A node turns another, under a %s parent, by its angle, %s." % [plain, how.replace("_", " ")], ANGLES)
			var turns := _node("Turns", "turns_others", {"by": 4.0, "through": how != "itself"}, 0.4)
			var on := _node("On", "turned", {}, 0.7, _plain(plain))
			turns.set("on", on)
			watch(turns, "angle")
			watch(on, "turn")
		if plain != "uneven":   # (cases/parents.gd has `look_at` and `global_rotation` under one)
			scenario("aims_one_under_%s" % plain, 3.0, "A node has another, under a %s parent, look at a place that goes round it." % plain, ANGLES)
			var aimed_at := _node("On", "turned", {}, 0.2, _plain(plain))
			var aiming := _node("Aims", "aims_another")
			aiming.set("on", aimed_at)
			watch(aiming, "angle")
			watch(aimed_at, "turn")
			for i in 3:
				scenario("turned_every_way_under_%s_%d" % [plain, i + 1], 1.0, "A node under a %s parent sets its angle and turns and moves itself, 60 random ways, and reads its angle after each." % plain, ANGLES)
				watch(_node("Turner", "turner", _ways(i + 1), 0.8, _plain(plain)), "turn angle")

	for slides in [false, true]:
		scenario("character_turned%s" % ("_that_slides" if slides else ""), 0.4, "A CharacterBody2D turns by its angle%s." % (", and calls move_and_slide()" if slides else ""), ANGLES)
		watch(script(body(CharacterBody2D.new(), "Body", ball(10), Vector2.ZERO), "character_turner", {"slides": slides}), "angle")
	scenario("area_turned", 0.4, "An Area2D turns by its angle.", ANGLES)
	watch(script(body(Area2D.new(), "Body", ball(10), Vector2.ZERO), "area_turner"), "angle")
	for synced in [false, true]:
		scenario("platform_turned%s" % ("_synced" if synced else ""), 0.4, "An AnimatableBody2D turns by its angle%s." % (", with Sync To Physics" if synced else ""),
			ANGLES.merged({"number": {"within": 0.005, "ticks": 1}}, true))   # (Godot puts a synced one there a tick later)
		after(0.1)
		var platform := body(AnimatableBody2D.new(), "Body", ball(10), Vector2.ZERO) as AnimatableBody2D
		platform.sync_to_physics = synced
		watch(script(platform, "animatable_turner"), "angle")
	for frozen: String in ["", "_frozen", "_frozen_kinematic"]:
		scenario("body_turned" + frozen, 0.4, "A RigidBody2D with no gravity%s turns by its angle." % {"_frozen": ", frozen,", "_frozen_kinematic": ", frozen as Kinematic,"}.get(frozen, ""), ANGLES)
		var rigid := body(RigidBody2D.new(), "Body", ball(10), Vector2.ZERO) as RigidBody2D
		rigid.gravity_scale = 0.0
		rigid.can_sleep = false
		rigid.freeze = frozen != ""
		rigid.freeze_mode = RigidBody2D.FREEZE_MODE_KINEMATIC if frozen.ends_with("kinematic") else RigidBody2D.FREEZE_MODE_STATIC
		watch(script(rigid, "rigid_turner"), "angle")
