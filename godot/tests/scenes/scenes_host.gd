## purr_godot_scenes: scene changes of simulated GDScript on two machines with no window.
## This process opens the rig's match on Godot's UDP (127.0.0.1) and starts a second Godot (scenes_client.gd) that joins
## it. Each player gets a body from the level's spawner. The host then sends the arena's commands: the level again
## (get_tree().reload_current_scene()), then the next level (change_scene_to_file). After each, both machines must show
## a fresh copy of the level the match has, with one arena born after the change and two bodies, one a player, each
## made again as its player joined the new scene; the client's confirmed ticks must have the host's hashes all along.
## The first level's keeper (reparent(get_tree().root)) stays through both changes, the one node of its class, under the
## tree's root, and reads the scene the match has (get_tree().current_scene's path and name) and the match's time since
## it came (Match.time_since_level_load). So does the pack it made there, as a player's node is made, with the item it
## took from that level (pack_seen), for the client that joins again in the next level too, and the body it added to that root,
## while the one it adds to each scene the match has goes with it (marks_seen), and the body under it in the level's file
## (weight_seen). The keeper's: the tick that time goes back to is 0 in the first level and the change's after
## each, the same on both machines, and this machine's own code reads the same of it.
extends SceneTree

const PORT := 45882  # The C# live suite uses 45881 in parallel.
const RIG := "res://tests/scenes/rig.tscn"
const LEVEL_2 := "res://tests/scenes/level_2.tscn"
const RESULT := "user://scenes_client.json"
const SHOWN := "user://scenes_client_shown.txt"   # how many of the levels the client has shown
const PART := "user://scenes_client_part.txt"     # what the client shows of the scene beside the level (part_seen)
const LIMIT_MS := 90000

var opened := false
var part_step := 0
var part_asked := false
var inspecting := false
var client := -1
var phase := 0
var born := -1
var shown: Node = null
var at_tick := 0
var said := PackedStringArray()
var level_ticks: Array[int] = []   # the tick each level shown came at, by Match.time_since_level_load


func _initialize() -> void:
	DirAccess.remove_absolute(ProjectSettings.globalize_path(RESULT))
	DirAccess.remove_absolute(ProjectSettings.globalize_path(SHOWN))
	DirAccess.remove_absolute(ProjectSettings.globalize_path(PART))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _finish(["the host's runner failed: " + runner.error])
	if Time.get_ticks_msec() > LIMIT_MS:
		if phase == 0 and inspecting:
			if part_asked:
				return _finish(["the scene beside the level isn't %s: here it is \"%s\", and on the client \"%s\"" % [
					["open", "gone"][part_step], part_seen(self), FileAccess.get_file_as_string(PART)]])
			return _finish(["the spawner command didn't distinguish the assigned PackedScene from null"])
		return _finish(["at step %d after %d ms: %s" % [phase, LIMIT_MS, seen(self, RIG if phase < 3 else LEVEL_2, born)]])
	if not opened and runner.simulation and runner.packet and runner.packet.tick > 5:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.OPEN, "", PORT):
			return _finish(["the host couldn't open its match: the error above says why"])
		opened = true
	if opened and client < 0 and runner.status.get("open", false):
		client = OS.create_process(OS.get_executable_path(), ["--headless", "--path",
			ProjectSettings.globalize_path("res://"), "--script", "res://tests/scenes/scenes_client.gd", "--", str(PORT)])
		if client < 0:
			return _finish(["couldn't start the second Godot"])
	var tick: int = runner.packet.tick if runner.packet else 0
	match phase:
		0:   # both players in the first copy, then the level again
			if client > 0 and seen(self, RIG, -1).begins_with("ok") and tick > 30 and _client_shown() >= 1:
				var spawner: SceneSpawner = Simulated.find_all(SceneSpawner)[0]
				if not inspecting:
					if not Simulated.send_command(spawner.inspect_scene, []):
						return _finish(["couldn't send inspect_scene"])
					inspecting = true
				if not spawner.command_saw_body:
					return false
				if part_step < 2:
					_part_beside()
					return false
				level_ticks.append(level_tick())
				_next(runner, "restart", tick)
		1:
			var now := seen(self, RIG, born)
			if now.begins_with("ok") and current_scene != shown:
				said.append("the level again at tick %d: %s" % [at_tick, now.substr(3)])
				level_ticks.append(level_tick())
				phase = 2
				at_tick = tick
		2:   # a while in the fresh copy, until the client has shown it too, then the next level
			if tick > at_tick + 60 and _client_shown() >= 2:
				_next(runner, "next", tick)
		3:
			var now := seen(self, LEVEL_2, born)
			if now.begins_with("ok"):
				said.append("the next level at tick %d: %s" % [at_tick, now.substr(3)])
				level_ticks.append(level_tick())
				phase = 4
	if phase == 4 and FileAccess.file_exists(RESULT) and FileAccess.get_file_as_string(RESULT).ends_with("}"):   # (else it is being written)
		var r = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
		if typeof(r) == TYPE_DICTIONARY and r.get("done", false):
			var failures := []
			for f in r.get("failures", []):
				failures.append("client: " + str(f))
			var theirs: Array = r.get("level_ticks", [])
			if failures.is_empty() and theirs.map(func(t) -> int: return int(t)) != Array(level_ticks):
				failures.append("Match.time_since_level_load: the levels came at ticks %s on the host and %s on the client" % [level_ticks, theirs])
			return _finish(failures, "ok: two machines with no window, each showing the match's scene changes (host: %s; client: %s)" % ["; ".join(said), r.get("seen", "")])
	return false


# A second scene beside the level (part.tscn), opened, seen whole on both machines, and let go of on both
func _part_beside() -> void:
	var arena: SceneArena = Simulated.find_all(SceneArena)[0]
	var wanted: String = ["open", "gone"][part_step]
	if not part_asked:
		part_asked = true
		if not Simulated.send_command(arena.open_part if part_step == 0 else arena.close_part, []):
			_finish(["the host couldn't have the second scene %s: the error above says why" % wanted])
	elif part_seen(self) == wanted and FileAccess.file_exists(PART) and FileAccess.get_file_as_string(PART) == wanted:
		said.append("a scene beside the level %s at tick %d" % [wanted, Match.tick])
		part_asked = false
		part_step += 1


## "open" where this machine shows the second scene whole beside the level, its nodes with no script and its simulated
## node, which stands on that scene's ground; "gone" where nothing of it is left; else what there is of it
static func part_seen(tree: SceneTree) -> String:
	var parts := Simulated.find_all(ScenePart)
	var guards := Simulated.find_all(SceneGuard)
	var left := tree.root.find_children("Ground", "StaticBody3D", true, false).size()
	if parts.is_empty() and guards.is_empty() and left == 0:
		return "gone"
	if parts.size() != 1 or guards.size() != 1:
		return "%d parts, %d guards and %d grounds" % [parts.size(), guards.size(), left]
	var part: ScenePart = parts[0]
	var guard: SceneGuard = guards[0]
	if part.get_parent() != tree.current_scene or not part.has_node("Sign") or not part.has_node("Ground/Shape") or part.get_node_or_null("Room/Guard") != guard:
		return "the second scene's nodes aren't as it has them"
	if part.opened_at < 0 or guard.steps < 5 or not guard.on_ground or not guard.global_position.is_equal_approx(Vector3(20, 1, 0)):
		return "opened at tick %d, its guard at step %d, on its ground: %s, at %s" % [part.opened_at, guard.steps, guard.on_ground, guard.global_position]
	return "open"


# How many levels the client has shown: it can be seconds behind on a machine that builds
func _client_shown() -> int:
	return int(FileAccess.get_file_as_string(SHOWN)) if FileAccess.file_exists(SHOWN) else 0


# Sends the arena's command `name` from this machine, past the arena's birth
func _next(runner: PurrRunner, name: String, tick: int) -> void:
	var arena: SceneArena = Simulated.find_all(SceneArena)[0]
	born = arena.born
	shown = current_scene
	at_tick = tick
	if not Simulated.send_command(Callable(arena, name), []):
		_finish(["the host couldn't send %s: the error above says why" % name])
		return
	phase += 1


## "ok ..." where this machine shows `path`, a copy born after tick `after`, with one arena of its level and two bodies,
## each of another player; else what differs
static func seen(tree: SceneTree, path: String, after: int) -> String:
	var scene := tree.current_scene
	if scene == null or scene.scene_file_path != path:
		return "the scene shown is %s, not %s" % [scene.scene_file_path if scene else "none", path]
	var arenas := Simulated.find_all(SceneArena)
	if arenas.size() != 1:
		return "%d arenas in %s, and its copy has one" % [arenas.size(), path]
	var arena: SceneArena = arenas[0]
	if arena.born <= after:
		return "the arena was born at tick %d, not after %d: the copy isn't a new one" % [arena.born, after]
	if arena.level != (2 if path.ends_with("level_2.tscn") else 1):
		return "the arena's level is %d in %s" % [arena.level, path]
	var bodies := Simulated.find_all(SceneBody)
	var owners := {}
	for b: SceneBody in bodies:
		owners[b.owner_id] = true
	if bodies.size() != 2 or owners.size() != 2 or owners.has(0):
		return "%d bodies, of the players %s, and two players joined %s again" % [bodies.size(), owners.keys(), path]
	var keepers := Simulated.find_all(SceneKeeper)
	if keepers.size() != 1:
		return "%d keepers in %s, and the first level's is kept and later copies free themselves" % [keepers.size(), path]
	var keeper: SceneKeeper = keepers[0]
	if after >= 0 and scene.has_node("Keeper"):
		return "the destination still has a spare Keeper"
	# Wait past the change frame. Compare the view with an independent read inside the match.
	if arena.keeper_count != 1 or arena.keeper_tick < arena.born + 5 or abs(keeper.since_at - arena.keeper_tick) > 1:
		return "%d simulated keepers, simulation tick %d, view tick %d, arena born %d" % [arena.keeper_count, arena.keeper_tick, keeper.since_at, arena.born]
	if after >= 0 and keeper.born > after:
		return "the keeper was born at tick %d, after the change at %d: the first level's wasn't kept" % [keeper.born, after]
	if after >= 0 and keeper.get_parent() != tree.root:   # moved there as the first change frees its scene
		return "the keeper is under %s, not the tree's root" % keeper.get_parent()
	var pack := pack_seen(tree)
	if pack != "":
		return pack
	var marks := marks_seen(tree, after)
	if marks != "":
		return marks
	var weight := weight_seen(keeper)
	if weight != "":
		return weight
	if scene.has_node("Cone") and scene.get_node("Cone").visible:
		return "the level's Cone is shown, and it freed itself"
	var name := "Level2" if path.ends_with("level_2.tscn") else "Level1"
	if keeper.seen_path != path or keeper.seen_name != name:
		return "the keeper read the scene as %s (%s), and the match has %s (%s)" % [keeper.seen_path, keeper.seen_name, path, name]
	# Match.time_since_level_load: 0 in the first level is the match's start; after a change, the change's tick, which is
	# after the old copy's arena was born and no later than the new one's
	var came := level_tick()
	if after < 0 and came != 0:
		return "Match.time_since_level_load goes back to tick %d in the first level, and the match began at 0" % came
	if after >= 0 and (came <= after or came > arena.born):
		return "Match.time_since_level_load goes back to tick %d, and the change was after tick %d, by the arena born at %d" % [came, after, arena.born]
	# ...and this machine's own code reads the same of the match (Match in plain GDScript, the runner's clock)
	var plain := Match.tick - roundi(Match.time_since_level_load / Match.fixed_delta_time)
	if plain != came:
		return "this machine's code reads Match.time_since_level_load as going back to tick %d, and simulated code to %d" % [plain, came]
	return "ok arena born at tick %d, bodies of the players %s, the keeper born at tick %d reading %s, which came at tick %d" % [arena.born, owners.keys(), keeper.born, keeper.seen_name, came]


## "" where the pack the first level's keeper made is there whole, kept under the tree's root with its strap and the item
## it took from that level, without its lid and with nothing else of the level; else what differs
static func pack_seen(tree: SceneTree) -> String:
	var packs := Simulated.find_all(ScenePack)
	if packs.size() != 1:
		return "%d packs, and the one made in the first level is kept" % packs.size()
	var pack: ScenePack = packs[0]
	if pack.steps < 10:
		return "the pack is at step %d" % pack.steps
	if pack.get_parent() != tree.root and pack.get_parent() != tree.current_scene:   # (moved as its first scene goes)
		return "the pack is under %s" % pack.get_parent()
	if not pack.has_node("Strap") or (pack.has_node("Lid") and not pack.get_node("Lid").is_queued_for_deletion()):
		return "the pack's nodes are %s, and it has its strap and lost its lid" % [pack.get_children()]
	var taken := Simulated.find_all(SceneItem).filter(func(item: SceneItem) -> bool: return item.get_parent() == pack)
	if taken.size() != 1:
		return "the pack has %d items, and it took one" % taken.size()
	var item: SceneItem = taken[0]
	if item.steps < 10 or not item.global_position.is_equal_approx(Vector3(0, 3, 0)):
		return "the item it took is at step %d, at %s" % [item.steps, item.global_position]
	if tree.root.has_node("Shelf"):
		return "the shelf the item lay on is under the tree's root"
	# A fresh copy of the level has its own item, on its shelf
	var scene := tree.current_scene
	if scene.scene_file_path == RIG and level_tick() > 0:
		var lying := Simulated.find_all(SceneItem).filter(func(one: SceneItem) -> bool: return one != item)
		if lying.size() != 1 or lying[0] != scene.get_node_or_null("Shelf/Item") or not lying[0].is_visible_in_tree():
			return "the fresh copy's own item isn't on its shelf: %s" % [lying]
	return ""


## "" where the bodies the keeper added to the tree's root and beside the first level's are there still, and one it added to the
## scene the match has, made after tick `after`: the last scene's went with it; else what differs
static func marks_seen(tree: SceneTree, after: int) -> String:
	var marks := Simulated.find_all(SceneMark)
	var kept := marks.filter(func(one: SceneMark) -> bool: return one.stays)
	var here := marks.filter(func(one: SceneMark) -> bool: return not one.stays)
	if kept.size() != 2 or here.size() != 1:
		return "%d marks at the root and %d in the scene, and there are 2 there and 1 here" % [kept.size(), here.size()]
	for one: SceneMark in kept:
		if one.born != 0 or one.steps < 10:
			return "a mark at the root was born at tick %d and is at step %d: the first level's wasn't kept" % [one.born, one.steps]
		if one.get_parent() != tree.root and one.get_parent() != tree.current_scene:   # (moved as its first scene goes)
			return "a mark at the root is under %s" % one.get_parent()
	if here[0].born <= after:
		return "the scene's mark was born at tick %d, before the change at %d: it didn't go with its scene" % [here[0].born, after]
	if here[0].get_parent() != tree.current_scene or not here[0].global_position.is_equal_approx(Vector3(0, 40, 9)):
		return "the scene's mark is under %s, at %s" % [here[0].get_parent(), here[0].global_position]
	return ""


## "" where the body under the first level's keeper is there still, whole, and a later copy's went with its keeper; else what
## differs
static func weight_seen(keeper: SceneKeeper) -> String:
	var weights := Simulated.find_all(SceneWeight)
	if weights.size() != 1:
		return "%d bodies of keepers, and the first level's is kept and a later copy's is freed with its keeper" % weights.size()
	var weight: SceneWeight = weights[0]
	if weight.born != 0 or weight.steps < 10 or not weight.whole:
		return "the keeper's body was born at tick %d, is at step %d and has both its shapes: %s" % [weight.born, weight.steps, weight.whole]
	if weight.get_parent() != keeper or not weight.is_visible_in_tree() or not weight.global_position.is_equal_approx(Vector3(30, 60, 0)):
		return "the keeper's body is under %s, at %s" % [weight.get_parent(), weight.global_position]
	return ""


## The tick the scene the match has came at, by the keeper's Match.time_since_level_load and the tick it read it at
static func level_tick() -> int:
	var keeper: SceneKeeper = Simulated.find_all(SceneKeeper)[0]
	return keeper.since_at - roundi(keeper.since / Match.fixed_delta_time)


func _finish(failures: Array, ok := "") -> bool:
	if client > 0:
		OS.kill(client)
	if failures.is_empty():
		print(ok)
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return true
