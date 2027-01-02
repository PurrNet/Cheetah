## Plays the strikers (rig.tscn or rig2d.tscn, the main scene of purr_godot_strikes's copy of the demo, its scripts GDScript's or
## C#'s): what their animations set of a shape, an area, and the fields of a node, a component of it and a node under it is, in
## each tick, what the animation has at that time. What the one that plays doesn't set stays as it was, and with a tree that's
## Deterministic it's RESET's, or nothing. The two that the maker made are as the one that the scene has.
extends SceneTree

const TICKS := 200
const TIMES := [1, 60, 130]   # When each of them begins what, by its own ticks
const PLAYS := ["jab", "guard", "jab"]
## What each thing of a striker is as the scene has it: [the track, whose field it is, its name, what it is]
const THINGS := [[".:power", ".", "power", 1.0], [".:combo", ".", "combo", 1], [".:blocking", ".", "blocking", false], [".:stance", ".", "stance", 0],
	[".:aim:x", ".", "aim", 1.0], [".:spot", ".", "spot", Vector2(1, 2)], [".:tint", ".", "tint", Color(0.2, 0.4, 0.6)], ["Mood:anger", "Mood", "anger", 1], ["Arm:reach", "Arm", "reach", 1.0],
	["Fist/Shape:disabled", "Fist/Shape", "disabled", false]]

var flat := false
var failures: PackedStringArray = []
var seen := {}      # A striker: the ticks of its own that were looked at
var ons := {}       # ...: how often its zone went on, with how it began


func _initialize() -> void:
	var main: String = ProjectSettings.get_setting("application/run/main_scene")
	flat = "2d" in main
	change_scene_to_file(main)
	Session.start()


func of(node: Node, name: String) -> Variant:
	return node.get(name) if name in node else node.get(name.to_pascal_case())


# A track's path, as the scene has it: C#'s fields are spelled another way
func path_of(player: AnimationPlayer, track: String) -> NodePath:
	for name in player.get_animation_list():
		if player.get_animation(name).find_track(NodePath(track), Animation.TYPE_VALUE) >= 0:
			return NodePath(track)
	var names := track.split(":")
	names[1] = names[1].to_pascal_case()
	return NodePath(":".join(names))


# What a track is at so many ticks of a striker, by its animation where that has it, or as it was left
func at(striker: Node, track: String, tick: int, rest: Variant) -> Variant:
	var player: AnimationPlayer = striker.get_node("AnimationPlayer")
	var path := path_of(player, track)
	var forced: bool = striker.get_node("AnimationTree").deterministic
	if tick < 1:
		return rest
	for i in range(TIMES.size() - 1, -1, -1):
		if tick < TIMES[i]:
			continue
		var anim := player.get_animation(PLAYS[i])
		var t := anim.find_track(path, Animation.TYPE_VALUE)
		if t >= 0:
			# (what code plays shows its start for a tick, and the one they begin in goes on at once)
			return anim.value_track_interpolate(t, fposmod((tick - TIMES[i] + (1 if i == 0 else 0)) / 60.0, anim.length))
		if forced:
			var reset := player.get_animation("RESET") if player.has_animation("RESET") else null
			t = reset.find_track(path, Animation.TYPE_VALUE) if reset != null else -1
			if t >= 0:
				return reset.track_get_key_value(t, 0)
			return Color(0, 0, 0, 0) if rest is Color else rest * 0 if rest is Vector2 or rest is Vector3 else type_convert(0, typeof(rest))
		tick = TIMES[i] - 1
	return rest


# Whether a value is what it is at a tick, or at the one before or after
func near(value: Variant, striker: Node, track: String, tick: int, rest: Variant) -> bool:
	var were := [at(striker, track, tick - 1, rest), at(striker, track, tick, rest), at(striker, track, tick + 1, rest)]
	if value is bool or value is int:
		return were.has(value) or were.has(float(value))
	var parts := func(of_: Variant) -> Array: return [of_] if of_ is float else range(4 if of_ is Color else 2 if of_ is Vector2 else 3).map(func(i: int) -> float: return of_[i])
	var its: Array = parts.call(value)
	for i in its.size():
		var all := were.map(func(was: Variant) -> float: return parts.call(was)[i])
		if its[i] < all.min() - 0.001 or its[i] > all.max() + 0.001:
			return false
	return true


func top_of(striker: Node, tick: int) -> float:
	if at(striker, "Fist/Shape:disabled", tick, false):
		return 100.0 if flat else -1.0
	var size: float = at(striker, "Fist/Shape:shape:size", tick, Vector2(50, 50) if flat else Vector3.ONE).y
	var up: float = at(striker, "Fist/Shape:position", tick, Vector2.ZERO if flat else Vector3.ZERO).y
	return up - size / 2 if flat else up + size / 2


func look(striker: Node, tick: int) -> void:
	var ours := "%s, tick %d: " % [striker.name, tick]
	for thing: Array in THINGS:
		var value: Variant = of(striker.get_node(thing[1]), thing[2])
		value = value.x if thing[0] == ".:aim:x" else int(value) if thing[3] is int else value
		if not near(value, striker, thing[0], tick, thing[3]):
			failures.append("%s%s is %s, and %s by its animations" % [ours, thing[0], value, at(striker, thing[0], tick, thing[3])])
	if of(striker, "aim").y != 2.0:
		failures.append(ours + "aim.y is %s, which nothing sets" % of(striker, "aim").y)
	var top: float = of(striker, "top")
	var slack := 0.05 if not flat else 2.5
	# (one that's Deterministic has a size of nothing while none sets it)
	if tick > 2 and at(striker, "Fist/Shape:shape:size", tick, Vector2.ONE).y > 0 and not range(-2, 2).any(func(i: int) -> bool: return absf(top - top_of(striker, tick + i)) < slack):
		failures.append(ours + "its fist's shape goes up to %s, and to %s by its animations" % [top, top_of(striker, tick)])
	# The ball that stands in its zone comes in each time that goes on
	var on: bool = at(striker, "Zone:monitoring", tick, true)
	if on and not at(striker, "Zone:monitoring", tick - 1, true):
		ons[striker] = ons.get(striker, 1) + 1
	var came: int = of(striker.get_node("Zone"), "came")
	var times: int = ons.get(striker, 1)
	if tick > 4 and on and at(striker, "Zone:monitoring", tick - 4, true) and came != times:
		failures.append(ours + "its ball came into its zone %d times, and that went on %d times" % [came, times])


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if current_scene == null or runner == null or runner.packet == null:
		return false
	var all := current_scene.get_children().filter(func(node: Node) -> bool: return node.has_node("AnimationPlayer"))
	var least := TICKS
	for striker: Node in all:
		var tick: int = of(striker, "ticks")
		var were: Array = seen.get_or_add(striker, [])
		least = mini(least, tick)
		if tick > 0 and tick <= TICKS and (were.is_empty() or were.back() != tick):
			were.append(tick)
			look(striker, tick)
	if failures.size() > 40 or (all.size() == 5 and least >= TICKS):
		for striker: Node in seen:
			if seen[striker].size() < TICKS - 2:
				failures.append("%s was seen in %d ticks of %d" % [striker.name, seen[striker].size(), TICKS])
		if not failures.is_empty():
			printerr("FAIL: " + "\n".join(failures.slice(0, 40)))
		else:
			print("ok: in %d ticks of each of %d strikers what their animations set is as those have it" % [TICKS, seen.size()])
		quit(0 if failures.is_empty() else 1)
		return true
	return false
