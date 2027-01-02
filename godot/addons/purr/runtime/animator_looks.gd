## What a PurrAnimator's animations change that the match doesn't have (a sprite, a colour, a light), on screen: each frame,
## the clips the match says it plays, at their weights and times, by copies of the animations with nothing else in
## (godot.json's `looks`, PurrBuildAnimator.look). An AnimationTree of Godot's own plays those, so they blend and swap as the
## game's would have them, and a rollback is shown as soon as it's played. Characters whose animations have nothing of the
## kind get none, and those that no camera sees cost nothing of it (on_screen.gd).
extends RefCounted

const OnScreen := preload("res://addons/purr/runtime/on_screen.gd")
const TYPE := "Animator.Animated"
const ROW := 20   # A clip's bytes (emit_anim_clips): its hash, layer, weight, time and group

static var shows_unseen := false   # Every one is played as if it were on a screen, which a test without one turns on

var played := 0   # How many the last frame played, which a test reads


# The tree's only node: what's to be shown
class _Plays extends AnimationRootNode:
	var names: Array[StringName] = []
	var times := PackedFloat64Array()
	var weights := PackedFloat64Array()

	func put(name: StringName, time: float, weight: float) -> void:
		names.append(name)
		times.append(time)
		weights.append(weight)

	func _process(_time: float, _seek: bool, _is_external_seeking: bool, _test_only: bool) -> float:
		for i in names.size():
			blend_animation(names[i], times[i], 0.0, true, true, weights[i])
		return 0.0


# A controller's
class _Looks:
	var its: Dictionary
	var clips := {}       # a clip's hash: its own among `its`
	var names: Array[StringName] = []   # Of each copy
	var libraries := []   # [the animations it's made of, the copies, each one's parts] for each AnimationPlayer with others

	func _init(of: Dictionary) -> void:
		its = of
		for clip: Dictionary in of.clips:
			clips[PurrAnimator.string_to_hash(clip.called)] = clip
		# Godot shows two tracks of one thing (Modulate, and the green of it) in the order of their animations' names, and knows
		# the animation that has how things are at rest by its own
		var called := {}
		for one: Dictionary in of.animations:
			called[one.called] = true
		var order := called.keys()
		order.sort()
		for i: int in of.animations.size():
			var one: String = of.animations[i].called
			names.append(&"RESET" if one == "RESET" else StringName("%s%04d %d" % ["A" if one < "RESET" else "a", order.find(one), i]))


# A character
class _Figure:
	var node: Node
	var screen: OnScreen
	var unseen := false
	var looks: _Looks
	var tree: AnimationTree
	var plays: _Plays
	var parts := []                  # Of each copy, where it has keys that are shown as they're met (_parts)
	var base: Node
	var rows: PackedByteArray        # What was told last, with everyone's, and where its own are
	var at := -1
	var clip := {}                   # The one clip it plays, with the rows up to its weight, while it does and nothing else changes
	var clip_from := PackedByteArray()
	var kept := PackedByteArray()    # What was left of the looks, as it was last shown
	var over := {}                   # The sets of them that what played last had
	var first := {}                  # a set of them: what each of it was before any was shown, [node, what, value]


var _runner: Node   # Without its type: the runner names this script
var _of := {}       # a controller's hash: _Looks
var _figures := {}  # a slot: _Figure
var _local := -1    # The type of an animator's own fields


func _init(runner: Node) -> void:
	_runner = runner


## A build is shown, `looks` what it says of its animators
func next_build(looks: Dictionary) -> void:
	_of.clear()
	_local = -1
	for controller: String in looks:
		_of[PurrAnimator.string_to_hash(controller)] = _Looks.new(looks[controller])
	for s: int in _figures.keys():
		left(s)


## The match animates a slot's node
func came(s: int, node: Node) -> void:
	if not _figures.has(s):
		var it := _Figure.new()
		it.node = node
		it.screen = OnScreen.new(node)
		_figures[s] = it


## ...and no more
func left(s: int) -> void:
	var it: _Figure = _figures.get(s)
	if it == null:
		return
	it.screen.end()
	if is_instance_valid(it.tree):
		it.tree.queue_free()
	_figures.erase(s)


## A frame was shown, `rows` the clips of the animators that show others than before (purr_godot.c's emit_anim_clips)
func frame(rows: Variant) -> void:
	played = 0
	if rows != null:
		var bytes: PackedByteArray = rows
		var i := 0
		while i < bytes.size():
			var s := bytes.decode_s32(i)
			var of: _Looks = _of.get(bytes.decode_s32(i + 4))
			var end := i + 12 + bytes.decode_s32(i + 8) * ROW
			var node: Variant = _runner._slot_node[s] if of != null and s >= 0 and s < _runner._slot_node.size() else null
			if node is Node and is_instance_valid(node):
				came(s, node)
				var it: _Figure = _figures[s]
				if it.looks != of:
					_plays_of(it, of)
				it.rows = bytes
				it.at = i + 8
				if it.tree != null and not it.unseen:
					_play(it)
			i = end
	for s: int in _figures:
		var it: _Figure = _figures[s]
		if it.screen.look():
			var unseen: bool = not it.screen.on and not shows_unseen and not (it.looks != null and it.looks.its.always)
			if unseen != it.unseen:
				it.unseen = unseen
				_tell(s, unseen)
				if not unseen and it.tree != null:
					_play(it)


# The match is told whose bones needn't move between its ticks
func _tell(s: int, unseen: bool) -> void:
	if _local < 0:
		_local = int(_runner.schema.type_at(_runner.schema.type_named(TYPE)).get("local", -1))
	var ids: PackedStringArray = _runner._slot_key[s].split(":")
	if _runner.simulation is PurrWebSimulation:
		for field: Dictionary in _runner.schema.type_at(_local).get("fields", []):
			if field.name == "unseen":
				_runner.simulation._unseen(int(ids[0]), int(ids[1]), _local, int(field.offset), unseen)
	else:
		_runner.simulation._change_field(int(ids[0]), int(ids[1]), _local, "unseen", [unseen])


# Has a character play a controller's
func _plays_of(it: _Figure, looks: _Looks) -> void:
	it.looks = looks
	it.clip_from = PackedByteArray()
	it.kept = PackedByteArray()
	it.over.clear()
	it.first.clear()
	if is_instance_valid(it.tree):
		it.tree.queue_free()
	it.tree = null
	var its := looks.its
	var player := it.node.get_node_or_null(NodePath(its.player)) as AnimationPlayer
	it.base = player.get_node_or_null(player.root_node) if player != null else null
	if it.base == null:
		return
	it.plays = _Plays.new()
	it.tree = AnimationTree.new()
	it.tree.name = "PurrLooks"
	it.tree.callback_mode_process = AnimationMixer.ANIMATION_CALLBACK_MODE_PROCESS_MANUAL
	it.tree.callback_mode_discrete = int(its.discrete) as AnimationMixer.AnimationCallbackModeDiscrete
	it.tree.deterministic = its.deterministic
	var made := _library(looks, player)
	it.tree.add_animation_library(&"", made[1])
	it.parts = made[2]
	it.tree.tree_root = it.plays
	it.node.add_child(it.tree, false, Node.INTERNAL_MODE_BACK)
	it.tree.root_node = it.tree.get_path_to(it.base)
	it.tree.active = true
	if its.deterministic and its.has("sets"):
		it.tree.advance(0.0)   # (all at rest, which is where what no state had yet goes back to)


# The copies of a player's animations, one for all characters that have the same
static func _library(looks: _Looks, player: AnimationPlayer) -> Array:
	var from: Array = looks.its.animations.map(func(one: Dictionary) -> Animation: return _animation(player, one.called))
	for made: Array in looks.libraries:
		if made[0] == from:
			return made
	var library := AnimationLibrary.new()
	var parts := []
	for i in from.size():
		var copy := Animation.new()
		if from[i] != null:
			copy.length = from[i].length
			copy.loop_mode = from[i].loop_mode
			for t in looks.its.animations[i].tracks:
				if int(t) < from[i].get_track_count():
					from[i].copy_track(int(t), copy)
		library.add_animation(looks.names[i], copy)
		parts.append([] if int(looks.its.discrete) == AnimationMixer.ANIMATION_CALLBACK_MODE_DISCRETE_FORCE_CONTINUOUS else _parts(library, copy, looks.names[i]))
	looks.libraries.append([from, library, parts])
	return looks.libraries.back()


# Godot shows a Discrete track's key as it comes to it, whatever the weight, so of two animations that blend it's the one
# whose key was last. Of a copy with such tracks that's the copy's others, "" where it has none, then each of them:
# [its name, where its keys are]
static func _parts(library: AnimationLibrary, copy: Animation, named: StringName) -> Array:
	var steps := range(copy.get_track_count()).filter(func(t: int) -> bool:
		return copy.track_get_type(t) == Animation.TYPE_VALUE and copy.value_track_get_update_mode(t) == Animation.UPDATE_DISCRETE)
	if steps.is_empty():
		return []
	var out := [&""]
	if steps.size() < copy.get_track_count():
		var others := copy.duplicate() as Animation
		for k in range(steps.size() - 1, -1, -1):
			others.remove_track(steps[k])
		out[0] = StringName("%s others" % named)
		library.add_animation(out[0], others)
	for t: int in steps:
		var alone := Animation.new()
		alone.length = copy.length
		alone.loop_mode = copy.loop_mode
		copy.copy_track(t, alone)
		out.append([StringName("%s %d" % [named, t]), range(copy.track_get_key_count(t)).map(func(k: int) -> float: return copy.track_get_key_time(t, k))])
		library.add_animation(out.back()[0], alone)
	return out


static func _animation(player: AnimationPlayer, called: String) -> Animation:
	if player.has_animation(called):
		return player.get_animation(called)
	for name in player.get_animation_library_list():
		if player.get_animation_library(name).has_animation(called):
			return player.get_animation_library(name).get_animation(called)
	return null


# Plays what a character was told last
func _play(it: _Figure) -> void:
	played += 1
	var rows := it.rows
	var from := it.at + 4
	var end := from + rows.decode_s32(it.at) * ROW
	var clip_from := rows.slice(from, maxi(from, end - 12))
	if clip_from == it.clip_from and not clip_from.is_empty():
		if it.clip.plays >= 0:
			it.plays.weights[0] = rows.decode_float(end - 12)
			it.plays.times[0] = _time(it.clip, rows.decode_float(end - 8))
			it.tree.advance(0.0)
		return
	if it.looks.its.has("sets"):
		from = _leave(it, rows, from, end)
	it.clip = it.looks.clips.get(rows.decode_s32(from), {}) if end - from == ROW else {}
	it.clip_from = PackedByteArray() if it.clip.is_empty() else clip_from
	# What Godot shows of a thing that doesn't blend (a texture) is what it meets last: the state's that's left
	var groups := 0
	for i in range(from, end, ROW):
		groups = maxi(groups, rows.decode_s32(i + 16))
	_empty(it.plays)
	var steps := []   # Those met last, each after the ones met before it
	for group in range(groups, -1, -1):
		for i in range(from, end, ROW):
			if rows.decode_s32(i + 16) == group:
				_add(it, rows, i, -1, steps if end - from > ROW else null)
	# (of two that were met together, the state's that's left: Godot plays it after the one that it goes to)
	steps.sort_custom(func(a: Array, b: Array) -> bool: return a[0] > b[0] if a[0] != b[0] else a[1] > b[1] if a[1] != b[1] else a[2] < b[2])
	for step: Array in steps:
		it.plays.put(step[3], step[4], step[5])
	it.tree.advance(0.0)


static func _empty(plays: _Plays) -> void:
	plays.names.clear()
	plays.times.clear()
	plays.weights.clear()


# A clip told, of a set of what was left or all of it. `steps`: where its Discrete tracks go instead, each with how long ago
# its key was
static func _add(it: _Figure, rows: PackedByteArray, i: int, set_: int, steps: Variant = null) -> void:
	var clip: Dictionary = it.looks.clips.get(rows.decode_s32(i), {})
	var animation := -1 if clip.is_empty() else int(clip.plays if set_ < 0 else clip.sets[str(set_)])
	if animation < 0:
		return
	var weight := rows.decode_float(i + 8)
	var on := rows.decode_float(i + 12)
	var time := _time(clip, on)
	var parts: Array = it.parts[animation]
	if steps == null or parts.is_empty():
		it.plays.put(it.looks.names[animation], time, weight)
		return
	if parts[0] != &"":
		it.plays.put(parts[0], time, weight)
	for part: Array in parts.slice(1):
		var since := INF
		for key: float in part[1]:
			if key <= time:
				since = time - key
			elif since == INF and on >= clip.length:   # (the last of the time round before)
				since = time + clip.length - part[1][-1]
		if since < INF:
			steps.append([snappedf(since, 0.001), rows.decode_s32(i + 16), i, part[0], time, weight])


# Where in its animation a clip is
static func _time(clip: Dictionary, time: float) -> float:
	var length: float = clip.length
	if clip.loop:
		time = fposmod(time, length)
		if length - time < 0.0001:   # (at a loop's very end it's at its start)
			time = 0.0
	else:
		time = clampf(time, 0.0, length)
	for piece: Array in clip.pieces:
		if time < piece[1] or is_same(piece, clip.pieces[-1]):
			return remap(clampf(time, piece[0], piece[1]), piece[0], piece[1], piece[2], piece[3])
	return time


# Where a tree isn't Deterministic, what a state doesn't set stays as the one before had it, and so does in any tree what a
# Discrete track set. The match says what of that is left (a layer of -1, first among the rows), and it's put there as it
# changes, or as what played over it is taken back: what no state had yet is as it was at first, also once a state that had
# it was taken back. Gives where the clips that play begin
func _leave(it: _Figure, rows: PackedByteArray, from: int, end: int) -> int:
	var playing := from
	while playing < end and rows.decode_s32(playing + 4) < 0:
		playing += ROW
	var over := {}
	for i in range(playing, end, ROW):
		for one: String in it.looks.clips.get(rows.decode_s32(i), {}).get("sets", {}):
			over[int(one)] = true
	var has := over.duplicate()
	for i in range(from, playing, ROW):
		has[rows.decode_s32(i + 16)] = true
	for one: int in it.first.keys():
		if not has.has(one):
			for was: Array in it.first[one]:
				if is_instance_valid(was[0]):
					was[0].set_indexed(was[1], was[2])
			it.first.erase(one)
	for one: int in has:
		if not it.first.has(one):
			it.first[one] = _as_now(it, one)
	var kept := rows.slice(from, playing)
	var bared := not over.has_all(it.over.keys())
	it.over = over
	if kept != it.kept or bared:
		it.kept = kept
		_empty(it.plays)
		for i in range(from, playing, ROW):   # (one after another, as they were left: two may be of one thing)
			_add(it, rows, i, rows.decode_s32(i + 16))
			if i + ROW == playing or rows.decode_s32(i + ROW + 16) != rows.decode_s32(i + 16):
				it.tree.advance(0.0)
				_empty(it.plays)
	return playing


# Each thing of a set, as it is
static func _as_now(it: _Figure, set_: int) -> Array:
	var out := []
	for clip: Dictionary in it.looks.its.clips:
		if int(clip.sets.get(str(set_), -1)) < 0:
			continue
		var copy := it.tree.get_animation(it.looks.names[int(clip.sets[str(set_)])])
		for t in copy.get_track_count():
			var path := copy.track_get_path(t)
			var node := it.base.get_node_or_null(NodePath(path.get_concatenated_names()))
			var what := str(path.get_concatenated_subnames())
			match copy.track_get_type(t):
				Animation.TYPE_BLEND_SHAPE: what = "blend_shapes/" + what
				Animation.TYPE_POSITION_3D: what = "position"
				Animation.TYPE_ROTATION_3D: what = "quaternion"
				Animation.TYPE_SCALE_3D: what = "scale"
			if node != null:
				out.append([node, NodePath(what), node.get_indexed(NodePath(what))])
		break   # (a set's clips have the same)
	return out
