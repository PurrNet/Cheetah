## The lowering's fixtures (godot/tests/lower): each <case>.gd is lowered alone, as a simulated script at
## res://<case>.gd, with the project's InputMap (a folder's scripts together, at res://<case>/<file>.gd, one that
## `extends Node` as a plain script). A <case>.purr beside it is the Purr it must become, whole; a
## <case>.errors is the problems it must have, one `line:col CODE` a line, and a <case>.said beside it what their
## sentences hold; a <case>.refused, that it lowers and purrc refuses what it becomes, at the lines whose comments say so
## (`# purr: ...`) and no others; a <case>.sampler, the runner's sampler of what it asks of the camera and the screen; a
## <case>.warned, what it's warned of, as `<case>.errors` has the problems (a case without one has none); a script's
## <name>.updated, what Update Scripts makes of it, which lowers to the same; a
## <case>.answers, what the script itself says when Godot runs it; a <case>.plain, the classes that have nodes under plain ones
## that are moved, as the build finds them; a <case>.untested, each use of a node purrc sees no
## test of (run.cmake asks it, of the Purr and the map left in untested/<case>/); a <case>.rows, the rows of the project's
## Resources that purrc needs beside it. What came out is written to the second
## folder given, <case>.actual, to compare or copy over.
extends SceneTree


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() != 4:
		printerr("lower_cases.gd -- <fixtures folder> <folder for what came out> <purrc executable> <packages folder>")
		quit(2)
		return
	var dir: String = args[0]
	var out: String = args[1]
	DirAccess.make_dir_recursive_absolute(out)
	var actions := {}
	for p in ProjectSettings.get_property_list():
		var name: String = p.name
		if name.begins_with("input/"):
			actions[name.substr(6)] = ProjectSettings.get_setting(name)   # {deadzone, events}, as the build hands them
	var failed := 0
	var cases := 0
	# A case is a script, or a folder of scripts lowered together (a script and the one it extends), whose problems
	# are written `file:line:col CODE`
	var all := []
	for file in DirAccess.get_files_at(dir):
		if file.get_extension() == "gd":
			all.append({"file": file, "base": file.get_basename(), "scripts": [{"path": "res://" + file, "text": FileAccess.get_file_as_string(dir.path_join(file))}]})
	for folder in DirAccess.get_directories_at(dir):
		var scripts := []
		for file in DirAccess.get_files_at(dir.path_join(folder)):
			if file.get_extension() == "gd":
				scripts.append({"path": "res://%s/%s" % [folder, file], "text": FileAccess.get_file_as_string(dir.path_join(folder).path_join(file))})
		all.append({"file": folder + "/", "base": folder, "scripts": scripts, "folder": true})
	for case in all:
		cases += 1
		var file: String = case.file
		var base: String = case.base
		var lower := PurrLower.new()
		# A scene a fixture instantiates, res://<class in snake_case>.tscn, has a root of that class and nothing more
		lower.scene_reader = func(path: String) -> Dictionary: return {"class": path.get_file().get_basename().to_pascal_case(), "scale": Vector3.ONE}
		# A scene a fixture changes to is there with no node of the match in it, but res://missing*.tscn, which isn't
		lower.level_reader = func(path: String): return null if path.get_file().begins_with("missing") else []
		# A script that extends SimulatedEvents is the events autoload named for its file (events.gd: Events), and one
		# that extends Node is a plain script of the project, which the build hands the lowering apart (workers/hud.gd)
		var simulated := []
		var plain := []   # those that extend RefCounted or nothing: classes of the project's own, none of them the match's
		# ...and one that extends Resource is a class of the project's files. A file is of the class its folder is named for,
		# res://long_bow/any.tres a LongBow, but res://missing*.tres and the like, which isn't there
		lower.resource_scripts = PurrBuild.resource_scripts(case.scripts.map(func(s: Dictionary) -> Dictionary:
			return {"path": s.path, "text": s.text, "header": PurrGDParser.read_header(s.text)}))
		lower.resource_reader = func(path: String) -> String:
			return "" if path.get_file().begins_with("missing") else path.get_base_dir().get_file().to_pascal_case()
		for s in case.scripts:
			if lower.resource_scripts.any(func(r: Dictionary) -> bool: return r.path == s.path):
				continue
			if s.text.contains("\nextends SimulatedEvents") or s.text.begins_with("extends SimulatedEvents"):
				lower.events_scripts.append({"path": s.path, "text": s.text, "autoload": s.path.get_file().get_basename().to_pascal_case()})
			elif s.text.begins_with("extends Node\n") or s.text.begins_with("extends Node\r\n"):
				lower.plain_scripts.append(s)
			elif not PurrLower.outside_classes([s]).is_empty():
				plain.append(s)
			else:
				simulated.append(s)
		lower.outside = PurrLower.outside_classes(plain)
		for cls in FileAccess.get_file_as_string(dir.path_join(base + ".plain")).strip_edges().split(",", false) if FileAccess.file_exists(dir.path_join(base + ".plain")) else PackedStringArray():
			lower.plain[cls] = true
		lower.lower(simulated, [], actions, "Test")
		var got_errors := PackedStringArray()
		for e in lower.errors:
			got_errors.append(("%s:" % e.file.get_file() if case.has("folder") else "") + "%d:%d %s" % [e.line, e.col, e.code])
		var got := lower.text if lower.errors.is_empty() else "\n".join(got_errors) + "\n"
		_write(out.path_join(base + ".actual"), got)
		# What the runner works out of the camera and the screen (PurrLower.screen_sampler), beside: <case>.sampler
		var sampler := dir.path_join(base + ".sampler")
		var sampled: String = lower.screen_sampler().get("source", "")
		_write(out.path_join(base + ".sampler.actual"), sampled)
		if FileAccess.file_exists(sampler) and FileAccess.get_file_as_string(sampler).replace("\r\n", "\n") != sampled:
			failed += 1
			printerr("FAIL %s: the camera's sampler differs from %s.sampler; what came out is %s" % [file, base, out.path_join(base + ".sampler.actual")])
			continue
		var purr := dir.path_join(base + ".purr")
		var errors := dir.path_join(base + ".errors")
		if FileAccess.file_exists(purr):
			var want := FileAccess.get_file_as_string(purr).replace("\r\n", "\n")
			if not lower.errors.is_empty():
				failed += 1
				printerr("FAIL %s: it should lower, and has problems:" % file)
				for e in lower.errors:
					printerr("    %s:%d:%d %s %s" % [file, e.line, e.col, e.code, e.message])
			elif not _lost(lower).is_empty():
				failed += 1
				printerr("FAIL %s: the match would be without its lines %s, and nothing says why (PurrLowerCtx.because)" % [file, ", ".join(_lost(lower))])
			elif lower.text != want:
				failed += 1
				printerr("FAIL %s: the Purr differs from %s.purr at line %d; what came out is %s" % [file, base,
					_first_difference(want, lower.text), out.path_join(base + ".actual")])
			else:
				print("ok   %s" % file)
				if FileAccess.file_exists(dir.path_join(base + ".untested")):
					var asked := out.path_join("untested").path_join(base)
					DirAccess.make_dir_recursive_absolute(asked)
					_write(asked.path_join("game.purr"), lower.text)
					_write(asked.path_join("game.purr.map"), PurrLineMap.text(lower.lines, lower.host_names(), lower.nothing))
				failed += _warned(dir.path_join(base + ".warned"), out.path_join(base + ".warned.actual"), file, lower.warnings, case.has("folder"))
				failed += _updated(dir.path_join(base) if case.has("folder") else dir, out, file, case.scripts, lower.text, actions)
				failed += _answers(dir.path_join(base + ".answers"), file, case.scripts[0].text)
				failed += _unnamed(file, lower)
		elif FileAccess.file_exists(dir.path_join(base + ".refused")):
			failed += _refused(file, lower, case.scripts, out.path_join(base + ".purr"), args[2], args[3])
		elif FileAccess.file_exists(errors):
			var want := FileAccess.get_file_as_string(errors).replace("\r\n", "\n").strip_edges().split("\n")
			if Array(want) != Array(got_errors):
				failed += 1
				printerr("FAIL %s: problems\n    wanted %s\n    got    %s" % [file, ", ".join(want), ", ".join(got_errors)])
				for e in lower.errors:
					printerr("    %s:%d:%d %s %s" % [file, e.line, e.col, e.code, e.message])
			else:
				print("ok   %s (%d problems, each with its sentence)" % [file, got_errors.size()])
				failed += _said(dir.path_join(base + ".said"), file, lower.errors, case.has("folder"))
				for e in lower.errors:
					if base == "systems_problems" and e.code in ["PGD0099", "PGD0053", "PGD0097"] and e.message.length() > 150:
						failed += 1
						printerr("FAIL %s: shorten the handler error: %s" % [file, e.message])
					if e.message.length() < 20:
						failed += 1
						printerr("FAIL %s: %s's sentence says too little: %s" % [file, e.code, e.message])
		else:
			failed += 1
			printerr("FAIL %s: there's no %s.purr or %s.errors beside it" % [file, base, base])
	if cases == 0:
		printerr("FAIL: no fixtures in %s" % dir)
		failed += 1
	# A packed root contributes its own local pose even when an override only runs in one branch.
	for flat in [false, true]:
		cases += 1
		var spawn := PurrLower.new()
		spawn.scene_reader = func(_path: String) -> Dictionary:
			if flat:
				return {"class": "Room", "flat": true, "position": Vector2(4, 5), "angle": 0.5, "scale": Vector2.ONE}
			return {"class": "Room", "position": Vector3(4, 5, 6), "rotation": Quaternion(0, 1, 0, 0), "scale": Vector3.ONE}
		spawn.lower([{"path": "res://room.gd", "text": """class_name Room
extends SimulatedIdentity%s
#@on(Simulated.player_joined)
func _join(player: int) -> void:
	var room := preload("res://room.tscn").instantiate() as Room
	if player == 1:
		room.position = Vector%s.ZERO
	add_child(room)
""" % ["2D" if flat else "", "2" if flat else "3"]}], [], actions, "Test")
		var pos := "float2(4.0, 5.0)" if flat else "float3(4.0, 5.0, 6.0)"
		var rot := "0.5" if flat else "quaternion(0.0, 1.0, 0.0, 0.0)"
		if not spawn.text.contains("position = %s;" % pos) or not spawn.text.contains("rotation = %s;" % rot) \
				or not spawn.text.contains("out mut var room__position, out var room__rotation") \
				or not spawn.text.contains("SpawnRoom(0, room__position, room__rotation,"):
			failed += 1
			printerr("FAIL packed root pose (%s): %s %s" % [pos, spawn.errors, spawn.text.left(1200)])
	cases += 1
	failed += _inputs()
	# Host migration (Project Settings > Cheetah > Host Migration, cheetah/host_migration) is the game's setting
	var stick := [{"path": "res://stick.gd", "text": FileAccess.get_file_as_string(dir.path_join("stick.gd"))}]
	var off := PurrLower.new()
	off.lower(stick, [], actions, "Test")
	var on := PurrLower.new()
	on.set("host_migration", true)
	on.lower(stick, [], actions, "Test")
	cases += 1
	if "hostMigration" in off.text or not "hostMigration = true;" in on.text.get_slice("\n", 1):
		failed += 1
		printerr("FAIL host migration: the game's settings should say hostMigration = true only when it's on: on, '%s'"
			% on.text.get_slice("\n", 1))
	else:
		print("ok   host migration, on and off")
	# So is whether an owner is its children's too (Propagate Ownership, cheetah/propagate_ownership), on by default
	var alone := PurrLower.new()
	alone.set("propagate_ownership", false)
	alone.lower(stick, [], actions, "Test")
	cases += 1
	if "propagateOwnership" in off.text or not "propagateOwnership = false;" in alone.text.get_slice("\n", 1):
		failed += 1
		printerr("FAIL propagate ownership: the game's settings should say propagateOwnership = false only when it's off: off, '%s'"
			% alone.text.get_slice("\n", 1))
	else:
		print("ok   propagate ownership, on and off")
	# ...and whether players hear each other's inputs before their tick (Early Inputs, cheetah/early_inputs), on by default
	var closed := PurrLower.new()
	closed.set("early_inputs", false)
	closed.lower(stick, [], actions, "Test")
	cases += 1
	if "earlyInputs" in off.text or not "earlyInputs = false;" in closed.text.get_slice("\n", 1):
		failed += 1
		printerr("FAIL early inputs: the game's settings should say earlyInputs = false only when it's off: off, '%s'"
			% closed.text.get_slice("\n", 1))
	else:
		print("ok   early inputs, on and off")
	# What says whether a node is predicted is never asked where nothing is (Prediction, Delay), and is with the others
	var asked := []
	for which in 3:
		var one := PurrLower.new()
		one.set("prediction", which)
		one.lower([{"path": "res://scout.gd", "text": "class_name Scout\nextends SimulatedIdentity\nvar target := 0\n#@should_predict\nfunc _near(player: int) -> bool:\n\treturn target == player\n"}], [], actions, "Test")
		asked.append("; ".join(one.errors.map(func(e: Dictionary) -> String: return "%d:%d %s %s" % [e.line, e.col, e.code, e.message])))
	cases += 1
	if asked[0] != "" or asked[2] != "" or not asked[1].begins_with("4:2 PGD0140 Nothing asks `_near`: Project Settings > Cheetah > Prediction is Delay") or asked[1].contains(";"):
		failed += 1
		printerr("FAIL should_predict with Delay: it should be refused there alone: '%s'" % "', '".join(asked))
	else:
		print("ok   should_predict, refused with Delay alone")
	# The inherited tick still runs on the base system when no override or copy is needed.
	var ordered := PurrLower.new()
	ordered.lower([{"path": "res://skater.gd", "text": """class_name Skater
extends SimulatedIdentity
var laps := 0
#@simulate
func _track(_delta: float) -> void:
	laps += 1
"""}, {"path": "res://jammer.gd", "text": """class_name Jammer
extends Skater
var points := 0
#@simulate @after(_track)
func _lap(_delta: float) -> void:
	points += laps
"""}], [], actions, "Test")
	cases += 1
	if not ordered.errors.is_empty() or not "[After(Skater__track)]\nsystem Jammer__lap(" in ordered.text:
		failed += 1
		printerr("FAIL ordering against an inherited tick: ", ordered.errors, ordered.text)
	# A join filtered by scene edits the car it seats the player in. Only the spawner needs
	# an Edit of its own to give the new car the right scene, even through a chain of helpers.
	var joins := PurrLower.new()
	joins.scene_reader = func(_path: String) -> Dictionary: return {"class": "Car", "scale": Vector3.ONE}
	joins.lower([{"path": "res://car.gd", "text": """class_name Car
extends SimulatedIdentity
var claimed := false
func claim(player: int) -> void:
	claimed = true
	give_ownership(player)
"""}, {"path": "res://ropeway.gd", "text": """class_name Ropeway
extends SimulatedIdentity
#@command @sender
func restart(_sender: int) -> void:
	get_tree().reload_current_scene()
#@on(Simulated.player_joined)
func _seat(player: int) -> void:
	var free: Car = null
	for car: Car in Simulated.find_all(Car):
		if not car.claimed:
			free = car
	if free != null:
		free.claim(player)
"""}, {"path": "res://depot.gd", "text": """class_name Depot
extends SimulatedIdentity
#@on(Simulated.player_joined)
func _supply(_player: int) -> void:
	supply()
func supply() -> void:
	dispatch()
func dispatch() -> void:
	prepare()
func prepare() -> void:
	build_car()
func build_car() -> void:
	make_car()
func make_car() -> void:
	var car := preload("res://car.tscn").instantiate() as Car
	add_child(car)
"""}], [], actions, "Test")
	cases += 1
	if not joins.errors.is_empty() or not "[Each]\nevent(PlayerJoined e) Ropeway__seat(with Ropeway" in joins.text \
			or not "[Each]\nevent(PlayerJoined e) Depot__supply(with Depot" in joins.text or "Scene.Of(" in joins.text \
			or "world.Edit<Ropeway>" in joins.text or not "Car_claim(e.player) at free;" in joins.text:
		failed += 1
		printerr("FAIL player_joined scene filtering and ownership: ", joins.errors, joins.text)
	# A node whose code keeps it when the scene changes (`reparent(get_tree().root)`), where the scene file shows it under
	# another node, at its scene's root, or nested in a scene code instantiates: the build says which, the line that keeps
	# it and the fix (PurrLower._keeps_nested); one at the top is kept
	var keep := PurrLower.new()
	keep.keeps["Score"] = {"file": "res://score.gd", "line": 12}
	keep._keeps_nested({"path": "Hud/Score", "class": "Score"}, "res://main.tscn")
	keep._keeps_nested({"path": "Score", "class": "Score"}, "res://main.tscn")
	keep._keeps_nested({"path": ".", "class": "Score"}, "res://main.tscn")
	keep._keeps_nested({"path": "Gun", "class": "Score"}, "res://enemy.tscn", true)
	keep._keeps_nested({"path": "Hud/Label", "class": ""}, "res://main.tscn")
	cases += 1
	var keep_said := keep.errors.map(func(e: Dictionary) -> String: return "%s %s %s" % [e.file, e.code, e.message])
	if keep_said.size() != 3 or not keep_said[0].begins_with("res://main.tscn PGD0114 Hud/Score has Score") or not "(res://score.gd:12)" in keep_said[0] \
			or not "it is under Hud" in keep_said[0] or not "Keep Hud instead" in keep_said[0] or not "its scene's root" in keep_said[1] \
			or not keep_said[2].begins_with("res://enemy.tscn PGD0114 Gun has Score") or not "under this scene's root" in keep_said[2]:
		failed += 1
		printerr("FAIL keeping a nested node: the build said\n    %s" % "\n    ".join(keep_said))
	else:
		print("ok   keeping a node under another, at its scene's root, or in a scene code instantiates")
	# Max rewind (Project Settings > Cheetah > Max Rewind, cheetah/max_rewind) is the game's setting
	var rw := PurrLower.new()
	rw.set("max_rewind", 0.25)
	rw.lower(stick, [], actions, "Test")
	cases += 1
	if "maxRewind" in off.text or not "maxRewind = 0.25;" in rw.text.get_slice("\n", 1):
		failed += 1
		printerr("FAIL max rewind: the game's settings should say maxRewind only when > 0: on, '%s'"
			% rw.text.get_slice("\n", 1))
	else:
		print("ok   max rewind, on and off")
	# Prediction (Project Settings > Cheetah > Prediction, cheetah/prediction) is the game's setting
	var modes := PackedStringArray()
	for which in 3:
		var keeps := PurrLower.new()
		keeps.set("prediction", which)
		keeps.lower(stick, [], actions, "Test")
		modes.append(keeps.text.get_slice("\n", 1))
	cases += 1
	if "prediction" in modes[0] or not " prediction = Prediction.Delay;" in modes[1] or not " prediction = Prediction.Owned;" in modes[2]:
		failed += 1
		printerr("FAIL prediction: the game's settings should say it only when it isn't Rollback: '%s'" % "', '".join(modes))
	else:
		print("ok   prediction, the default and the others")
	# Prediction Range (Project Settings > Cheetah > Prediction Range, cheetah/prediction_range) is the game's setting, with
	# Rollback alone
	var ranged := PackedStringArray()
	for which in 3:
		var nears := PurrLower.new()
		nears.set("prediction", which)
		nears.set("prediction_range", 40.5)
		nears.lower(stick, [], actions, "Test")
		ranged.append(nears.text.get_slice("\n", 1))
	cases += 1
	if "predictionRange" in modes[0] or not " predictionRange = 40.5;" in ranged[0] or ranged[1] != modes[1] or ranged[2] != modes[2]:
		failed += 1
		printerr("FAIL prediction range: the game's settings should say it with Rollback alone, and only above 0: '%s'" % "', '".join(ranged))
	else:
		print("ok   prediction range, with Rollback alone")
	# Timeout (Project Settings > Cheetah > Timeout, cheetah/timeout) is the game's setting
	var waits := PurrLower.new()
	waits.set("timeout", 12)
	waits.lower(stick, [], actions, "Test")
	cases += 1
	if "timeout" in off.text.get_slice("\n", 1) or not " timeout = 12;" in waits.text.get_slice("\n", 1):
		failed += 1
		printerr("FAIL timeout: the game's settings should say it only when it isn't 5: '%s'" % waits.text.get_slice("\n", 1))
	else:
		print("ok   timeout, the default and another")
	# Late joiners (Project Settings > Cheetah > Late Joiners, cheetah/late_joiners) too, and the limit of Checked alone
	var written := PackedStringArray()
	for one: Array in [[0, 20], [0, 60], [1, 60], [2, 20], [0, 9999]]:
		var late := PurrLower.new()
		late.set("late_joiners", one[0])
		late.set("late_join_limit", one[1])
		late.lower(stick, [], actions, "Test")
		written.append(RegEx.create_from_string("late[^;]*;").search_all(late.text.get_slice("\n", 1)).reduce(func(all: String, found: RegExMatch) -> String: return all + found.get_string(), ""))
	cases += 1
	if written != PackedStringArray(["", "lateJoinLimit = 60;", "lateJoiners = LateJoiners.AlwaysChecked;", "lateJoiners = LateJoiners.NeverChecked;", "lateJoinLimit = 3600;"]):
		failed += 1
		printerr("FAIL late joiners: the game's settings should say what isn't the default, and the limit with Checked alone: '%s'" % "', '".join(written))
	else:
		print("ok   late joiners, the default, a limit and the others")
	# A big game has hundreds of functions that each call another class's, of one name or each of its own: gone into one within the
	# other, they'd be past the calls GDScript can have open (1024), and the game wouldn't build
	for named: Array in [["hit", "one name"], ["hit%d", "a name each"]]:
		var foes := []
		for i in 300:
			var own: String = named[0] % i if "%" in named[0] else named[0]
			var next: String = named[0] % ((i + 1) % 300) if "%" in named[0] else named[0]
			foes.append({"path": "res://foe%d.gd" % i, "text": "class_name Foe%d\nextends SimulatedIdentity\n\nvar hp := 9\nvar other: Foe%d\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\t%s(3)\n\nfunc %s(by: int) -> int:\n\thp -= by\n\tif other != null and by > 0:\n\t\treturn other.%s(by - 1) + 1\n\treturn hp\n" % [i, (i + 1) % 300, own, own, next]})
		var many := PurrLower.new()
		many.lower(foes, [], actions, "Test")
		cases += 1
		if not many.errors.is_empty() or many.text.count("(int by) given (mut Foe") != 300:
			failed += 1
			printerr("FAIL 300 functions, %s: %d of them written, %s" % [named[1], many.text.count("(int by) given (mut Foe"), many.errors.slice(0, 1)])
		else:
			print("ok   300 functions, %s, that call each other's" % named[1])
	# Max players (Project Settings > Cheetah > Max Players, cheetah/max_players) is the game's setting
	var mp := PurrLower.new()
	mp.set("max_players", 8)
	mp.lower(stick, [], actions, "Test")
	cases += 1
	if not "maxPlayers = 16;" in off.text.get_slice("\n", 1) or not "maxPlayers = 8;" in mp.text.get_slice("\n", 1):
		failed += 1
		printerr("FAIL max players: expected default maxPlayers = 16 and override maxPlayers = 8: got '%s'"
			% mp.text.get_slice("\n", 1))
	else:
		print("ok   max players, default 16 and 8")
	# The suggested lookup must work in simulated code, where get_node is refused.
	var dp := PurrLower.new()
	dp.lower([{"path": "res://dollar_problem.gd", "text": FileAccess.get_file_as_string(dir.path_join("dollar_problem.gd"))}], [], actions, "Test")
	cases += 1
	var hint: String = "" if dp.errors.is_empty() else dp.errors[0].message
	if "@export" not in hint or "Simulated.find_all" not in hint or "get_node" in hint:
		failed += 1
		printerr("FAIL PGD0035 message: expected simulated node lookup guidance, got %s" % str(dp.errors))
	else:
		print("ok   PGD0035 names @export and Simulated.find_all")
	# A script with Windows' line ends (CRLF) continues a line with `\` too
	var crlf := PurrLower.new()
	crlf.lower([{"path": "res://continuation.gd", "text": FileAccess.get_file_as_string(dir.path_join("continuation.gd")).replace("\r\n", "\n").replace("\n", "\r\n")}], [], actions, "Test")
	cases += 1
	if not crlf.errors.is_empty() or not "continued.total = 1 + 2 + 3;" in crlf.text:
		failed += 1
		printerr("FAIL continued lines with CRLF: %s" % (str(crlf.errors) if not crlf.errors.is_empty() else "the sum isn't one line"))
	# game.purr.map names each simulated function as GDScript has it, for purr's messages: `name<TAB>Purr's<TAB>GDScript's`
	cases += 1
	var map := PurrLineMap.text(crlf.lines, crlf.host_names(), crlf.nothing)
	if not "\nname\tContinued__step\tContinued._step\n" in map:
		failed += 1
		printerr("FAIL game.purr.map doesn't name Continued._step for purr:\n%s" % map.right(300))
	# ...says it's a Godot build's, and where the lowering's own lines begin (no script's line: a mistake there isn't
	# said at the script's line before it)
	cases += 1
	if not map.begins_with("host\tgodot\n") or RegEx.create_from_string("\n\\d+\t\t0\t0\n").search(map) == null:
		failed += 1
		printerr("FAIL game.purr.map doesn't say its host and where the lowering's own lines are:\n%s" % map.left(300))
	# Problems said in GDScript's words: the lowering's own types (PurrLower.gd_words). The compiler says its own in
	# them (purrc_host_diagnostics)
	for said in [
			["`Simulated.snap` can't snap `Entity:Snake`.", "`Simulated.snap` can't snap `Snake`."],
			["Cannot call `Query:Coin.sort` in simulation.", "Cannot call `Simulated.find_all(Coin).sort` in simulation."]]:
		cases += 1
		var got_words := PurrLower.gd_words(said[0])
		if got_words != said[1]:
			failed += 1
			printerr("FAIL GDScript's words: '%s' became '%s', not '%s'" % [said[0], got_words, said[1]])
	print("%d of %d fixtures as they should be" % [cases - failed, cases])
	print("PURR_CONFORMANCE " + JSON.stringify({"scenario": "C06_refusals_sourcemap", "frontend": "godot", "pass": failed == 0, "metrics": {"fixtures": cases, "failed": failed}}))
	quit(1 if failed > 0 else 0)


## Each function a script's line became is called what the script calls it (game.purr.map's `name` lines), as the schedule
## and the profiler show it: 1 with one that isn't
func _unnamed(file: String, lower: PurrLower) -> int:
	var function := RegEx.create_from_string("^\\w.*\\W(\\w+)\\([^()]*\\)$")   # the name before the last parentheses: `event(Hit hit) Ball__on_hit(...)`
	var names := lower.host_names()
	var lines := lower.text.split("\n")
	for i in lower.lines.size():
		var its := function.search(lines[i])
		if its != null and lower.lines[i].file != "" and not names.has(its.get_string(1)):
			printerr("FAIL %s: game.purr.map has no name for %s, of line %d: host_names gives each what the script calls it" % [file, its.get_string(1), lower.lines[i].line])
			return 1
	return 0


# The lines the lowering marks as lost, which purrc makes an error of in a game (PUR0001)
func _lost(lower: PurrLower) -> PackedStringArray:
	var out := PackedStringArray()
	var lines := lower.text.split("\n")
	for i in lines.size():
		if lines[i].strip_edges() == PurrLowerCtx.LOST:
			out.append(str(lower.lines[i].line))
	return out


# A <case>.refused: it lowers, and purrc refuses the Purr at the lines whose comments say what (`# purr: 'Hero.left' ...`),
# in GDScript's words by the map beside it, and at no other. The failures counted
func _refused(file: String, lower: PurrLower, scripts: Array, path: String, purrc: String, packages: String) -> int:
	if not lower.errors.is_empty():
		printerr("FAIL %s: it should lower, and has problems: %s" % [file, lower.errors])
		return 1
	_write(path, lower.text)
	_write(path + ".map", PurrLineMap.text(lower.lines, lower.host_names(), lower.nothing))
	var output := []
	OS.execute(purrc, ["--schedule", path, "--packages", packages], output, true)
	var said := {}   # `case/hero.gd:29`: what it says there
	for found in RegEx.create_from_string("(?m)^(.+)\\((\\d+),\\d+\\): (?:error|warning): (.*)$").search_all(str(output[0]).replace("\r", "")):
		var place := "%s:%s" % [found.get_string(1).trim_prefix(ProjectSettings.globalize_path("res://")), found.get_string(2)]
		said[place] = said.get(place, "") + found.get_string(3) + "\n"
	var failed := 0
	for s in scripts:
		var lines: PackedStringArray = s.text.replace("\r", "").split("\n")
		for i in lines.size():
			var at := "%s:%d" % [s.path.trim_prefix("res://"), i + 1]
			var want := lines[i].get_slice("# purr: ", 1) if "# purr: " in lines[i] else ""
			if said.has(at) != (want != "") or (want != "" and not want in said[at]):
				failed = 1
				printerr("FAIL %s: at %s purrc should say '%s', and says '%s'" % [file, at, want, said.get(at, "").strip_edges()])
			said.erase(at)
	if not said.is_empty():
		failed = 1
		printerr("FAIL %s: purrc also says %s" % [file, said])
	if failed == 0:
		print("ok   %s (refused by purrc where its comments say)" % file)
	return failed


# A <case>.answers beside a <case>.purr: what `said` holds after the script's `_step` runs once in Godot, comma
# separated, which the lowered Purr's test in compiler/tests/e2e is held to too. The failures counted
func _answers(path: String, file: String, text: String) -> int:
	if not FileAccess.file_exists(path):
		return 0
	# The project has no class of the script's name: what it calls by that name is its own
	var name := text.get_slice("class_name ", 1).get_slice("\n", 0).strip_edges()
	var script := GDScript.new()
	script.source_code = text.replace("class_name " + name, "").replace(name + ".", "").replace("\r", "")   # (a checkout's line ends, which """text""" keeps in Godot and the match drops)
	if script.reload() != OK:
		printerr("FAIL %s: Godot can't run it" % file)
		return 1
	var node: Node = script.new()
	node.call("_step", 0.0)
	var got := ", ".join(node.get("said").map(func(v): return str(v)))
	node.free()
	var want := " ".join(FileAccess.get_file_as_string(path).replace("\r", "").strip_edges().split("\n"))
	if got == want:
		return 0
	printerr("FAIL %s: Godot answers\n    %s\n    and the .answers beside it has\n    %s" % [file, got, want])
	return 1


# A <case>.said beside a <case>.errors: `line:col text` a line (`file:line:col text` for a folder), each problem's
# sentence holding the text. The failures counted
func _said(path: String, file: String, errors: Array, folder: bool) -> int:
	if not FileAccess.file_exists(path):
		return 0
	var failed := 0
	for raw in FileAccess.get_file_as_string(path).replace("\r\n", "\n").split("\n", false):
		var at := raw.get_slice(" ", 0)
		var want := raw.substr(at.length() + 1)
		var found := false
		for e in errors:
			var key: String = ("%s:" % e.file.get_file() if folder else "") + "%d:%d" % [e.line, e.col]
			if key == at and want in e.message:
				found = true
		if not found:
			failed += 1
			printerr("FAIL %s: the problem at %s should say '%s'" % [file, at, want])
	return failed


# Input's calls: a key is the devices', and an action what the runner asks Godot's Input for on the player's machine,
# whatever it's bound to there (PurrLower.action_field, as Lowerer.Godot.InputMap.cs in C#). `asks`, what godot.json has it ask
func _inputs() -> int:
	var map := {"sprint": {"deadzone": 0.5, "events": []}, "pull": {"deadzone": 0.3, "events": []}, "zap \"wide\"": {"deadzone": 0.5, "events": []}}
	var lowered := func(line: String, added: bool) -> PurrLower:
		var lower := PurrLower.new()
		lower.actions_added = added
		lower.lower([{"path": "res://hero.gd", "text": "class_name Hero\nextends SimulatedIdentity\nvar held := false\n#@simulate\n"
			+ "func _step(_delta: float) -> void:\n\theld = %s\n" % line}], [], map, "Test")
		return lower
	var failed := 0
	for case: Array in [
			["Input.is_key_pressed(KEY_ALT)", "(devices.keyboard.leftAlt.pressed || devices.keyboard.rightAlt.pressed)", []],
			["Input.is_physical_key_pressed(KEY_PAGEUP)", "devices.keyboard.pageUp.pressed", []],
			["Input.is_mouse_button_pressed(MOUSE_BUTTON_XBUTTON1)", "devices.mouse.back.pressed", []],
			["Input.is_mouse_button_pressed(MOUSE_BUTTON_WHEEL_UP)", "PGD0024 `Input.is_mouse_button_pressed` needs a button's constant", []],
			["Input.is_action_pressed(\"sprint\")", "hero.held = playerInput.action0;", [["held", "sprint"]]],
			["Input.is_action_pressed(&\"zap \\\"wide\\\"\", true)", "[Reads(\"Input.is_action_pressed(", [["held", "zap \"wide\"", true]]],
			["Input.is_action_just_pressed(\"sprint\", false) or Input.is_action_just_released(\"sprint\")", "playerInput.action0.down || playerInput.action0.up", [["held", "sprint"]]],
			["Input.get_action_strength(\"pull\") > Input.get_action_raw_strength(\"pull\")", "playerInput.action0 > playerInput.action1", [["strength", "pull"], ["raw", "pull"]]],
			["Input.get_axis(\"pull\", \"sprint\") > 0.5", "[Clamp(-1.0, 1.0)] float action0;", [["axis", "pull", "sprint"]]],
			["Input.get_vector(\"pull\", \"sprint\", \"pull\", \"sprint\").x > 0.5", "Godot.Vector(playerInput.action0, 0.0).x > 0.5", [["vector", "pull", "sprint", "pull", "sprint"]]],
			["Input.get_vector(\"pull\", \"sprint\", \"pull\", \"sprint\", 0.2).x > 0.5", "[Clamp(-1.0, 1.0)] float2 action0;", [["vector", "pull", "sprint", "pull", "sprint", 0.2]]],
			["Input.is_action_pressed(\"sprint\", held)", "PGD0025 `exact_match` of `Input.is_action_pressed` must be `true` or `false`", []],
			["Input.is_action_pressed(\"dsh\")", "PGD0027 The Input Map has no action \"dsh\"", []],
			["Input.is_action_pressed(\"dsh\")", "hero.held = playerInput.action0;", [["held", "dsh"]], true]]:
		var lower: PurrLower = lowered.call(case[0], case.size() > 3)
		var said := "; ".join(lower.errors.map(func(e: Dictionary) -> String: return "%s %s" % [e.code, e.message]))
		var refused: bool = case[1].begins_with("PGD")
		if refused != not lower.errors.is_empty() or not (said if refused else lower.text).contains(case[1]):
			failed = 1
			printerr("FAIL %s should be %s: %s" % [case[0], case[1], said if said != "" else lower.text])
		elif not refused and lower.actions_read().get("reads", []) != case[2]:
			failed = 1
			printerr("FAIL %s should have the runner ask %s: %s" % [case[0], case[2], lower.actions_read()])
	if failed == 0:
		print("ok   Input's calls")
	return failed


# What a case that lowers is warned of, each with its line and its sentence
func _warned(path: String, actual: String, file: String, warnings: Array, folder: bool) -> int:
	var got := "".join(warnings.map(func(w: Dictionary) -> String:
		return ("%s:" % w.file.get_file() if folder else "") + "%d:%d %s %s\n" % [w.line, w.col, w.code, w.message]))
	_write(actual, got)
	if got == (FileAccess.get_file_as_string(path).replace("\r\n", "\n") if FileAccess.file_exists(path) else ""):
		return 0
	printerr("FAIL %s: its warnings differ from %s; what came out is %s:\n%s" % [file, path.get_file(), actual, got])
	return 1


# What Update Scripts makes of a case's old calls: the text beside each script, which has none left and lowers to the same,
# but for the lines it names
func _updated(dir: String, out: String, file: String, scripts: Array, was: String, actions: Dictionary) -> int:
	var failed := 0
	var now := []
	var texts := PurrLower.updated(scripts.map(func(s: Dictionary) -> Dictionary: return {"path": s.path, "text": s.text.replace("\r\n", "\n")}))
	for s: Dictionary in scripts:
		var text: String = texts.get(s.path, s.text.replace("\r\n", "\n"))
		now.append({"path": s.path, "text": text})
		var want: String = dir.path_join(s.path.get_file().get_basename() + ".updated")
		if text == s.text.replace("\r\n", "\n") and not FileAccess.file_exists(want):
			continue
		_write(out.path_join(want.get_file() + ".actual"), text)
		if not FileAccess.file_exists(want) or FileAccess.get_file_as_string(want).replace("\r\n", "\n") != text:
			failed += 1
			printerr("FAIL %s: updated, %s differs from %s; what came out is %s" % [file, s.path.get_file(), want.get_file(), out.path_join(want.get_file() + ".actual")])
	if now.all(func(s: Dictionary) -> bool: return scripts.any(func(old: Dictionary) -> bool: return old.path == s.path and old.text.replace("\r\n", "\n") == s.text)):
		return failed
	var lower := PurrLower.new()
	lower.lower(now, [], actions, "Test")
	var lines := RegEx.create_from_string("(?<=_|_at|line |line = )[0-9]+|\\[(After|Before)\\(.*\\)\\]\n")
	var same := func(text: String) -> Array:
		var its := Array(lines.sub(text, "", true).split("\n"))
		its.sort()
		return its
	if not lower.errors.is_empty() or not lower.warnings.is_empty() or same.call(lower.text) != same.call(was):
		_write(out.path_join(file.trim_suffix("/") + ".updated.purr"), lower.text)
		printerr("FAIL %s: updated, it doesn't lower to the same: %s %s; what came out is %s" % [file, lower.errors, lower.warnings, out.path_join(file.trim_suffix("/") + ".updated.purr")])
		failed += 1
	return failed


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _first_difference(a: String, b: String) -> int:
	var la := a.split("\n")
	var lb := b.split("\n")
	for i in mini(la.size(), lb.size()):
		if la[i] != lb[i]:
			return i + 1
	return mini(la.size(), lb.size()) + 1
