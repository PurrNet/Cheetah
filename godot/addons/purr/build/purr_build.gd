## Builds the project's game: its simulated scripts and main scene lowered to Purr (PurrLower), then purr, which checks
## it (`purr schedule`, a fraction of a second: as a script or a scene is saved) or builds it for the runner (`purr
## unity`: before Play). Every problem comes back as a diagnostic at a script's own line, what's wrong and what to write instead.
@tool
class_name PurrBuild
extends RefCounted

const OUT := "res://.godot/purr"
## An export's build: kept from export to export, so one with nothing changed compiles nothing
const RELEASE_OUT := "res://.godot/purr-export"
const SOURCE := "res://.godot/purr/src"
const GAME := "game.purr"
const Shared = preload("res://addons/purr/build/purr_shared.gd")
const Said = preload("res://addons/purr/build/purr_said.gd")
const Wired = preload("res://addons/purr/build/purr_wired.gd")
const ScriptCheck = preload("res://addons/purr/build/purr_script_check.gd")
const EditorThread = preload("res://addons/purr/build/purr_editor_thread.gd")
var shared := Shared.new()
var cs_build: PurrBuildCSharp
## Project Settings > Cheetah > Host Migration: a player takes the match over when its host leaves
const HOST_MIGRATION := "cheetah/host_migration"
## Project Settings > Cheetah > Propagate Ownership: giving a node an owner gives it to the simulated nodes under it too
const PROPAGATE_OWNERSHIP := "cheetah/propagate_ownership"
## Project Settings > Cheetah > Max Players: how many players a match holds (PurrLower.DEFAULT_MAX_PLAYERS by default)
const MAX_PLAYERS := "cheetah/max_players"
## Project Settings > Cheetah > Timeout: seconds a silent player stays in the match (PurrLower.DEFAULT_TIMEOUT by default)
const TIMEOUT := "cheetah/timeout"
## Project Settings > Cheetah > Late Joiners: how a player joins a Consensus match under way, one of PurrLower.LATE_JOINERS
const LATE_JOINERS := "cheetah/late_joiners"
## Project Settings > Cheetah > Late Join Limit: the seconds that may take with Checked (PurrLower.DEFAULT_LATE_JOIN_LIMIT
## by default)
const LATE_JOIN_LIMIT := "cheetah/late_join_limit"
## Project Settings > Cheetah > Max Rewind: historical collider query window in seconds (0 disables history)
const MAX_REWIND := "cheetah/max_rewind"
## Project Settings > Cheetah > Prediction: how clients keep up with the match, one of PurrLower.PREDICTIONS
const PREDICTION := "cheetah/prediction"
## Project Settings > Cheetah > Prediction Range: how far from its player a client predicts with Rollback (0: everything)
const PREDICTION_RANGE := "cheetah/prediction_range"
## Project Settings > Cheetah > Early Inputs: players hear each other's inputs a little before their ticks
const EARLY_INPUTS := "cheetah/early_inputs"
## The autoload that runs the game (PurrRunner), and its script
const AUTOLOAD := "Purr"
const RUNNER := "res://addons/purr/runtime/purr_runner.gd"
## Godot's warning of a signal its own script never names (allow_signals)
const UNUSED_SIGNAL := "debug/gdscript/warnings/unused_signal"

## {file, line, col, severity ("error", "warning"), code, message, notes: [String]}; file a res:// path where it's
## the project's, a path on disk where it's purr's own
var diagnostics: Array[Dictionary] = []
## What a line of a game that's right costs its function (PurrSchedule.hints), as `diagnostics` has a warning, its
## severity "hint". Apart from them, so a script's build that stops at any diagnostic isn't stopped by advice
var hints: Array[Dictionary] = []
## Each script's text by its path, as the check read it: what a diagnostic's line is of
var texts := {}
## What purr printed, whole
var output := ""
var ok := false
var purr_path := ""
## The addon's own purr is on its way (PurrToolchain): the build wasn't made, and nothing is wrong
var waiting := false
## Whether `prepare` (and so `run`) waits for the addon's own purr where it's on its way. An export does, and a build a
## script makes outside the editor. The editor's Play doesn't: it plays by itself once the purr is here.
var waits := not Engine.is_editor_hint()


## The purr the developer named, and the environment variable that names it: [path, variable], the variable "" for
## Editor Settings > Cheetah > Purr Path and the path "" for none. What the environment names is for this run, as a build
## server's or a test's is, so it comes before the setting.
static func named_purr() -> PackedStringArray:
	for variable: String in ["PURR_COMMAND", "PURR"]:
		if OS.get_environment(variable) != "":
			return [OS.get_environment(variable), variable]
	if Engine.is_editor_hint() and EditorInterface.get_editor_settings().has_setting("cheetah/purr_path"):
		return [EditorInterface.get_editor_settings().get_setting("cheetah/purr_path"), ""]
	return ["", ""]


## Where the purr command is: the one the developer named, the addon's own (a released addon's, PurrToolchain: "" until
## it's fetched), or (only where the addon names none) a purr on the PATH. "" for none, and for a named one of another
## version than the addon's, which `why` is then given.
static func find_purr(why := []) -> String:
	var own: PurrToolchain = PurrToolchain.the()
	var named := named_purr()
	if named[0] != "":
		var other := own.other(named[0], named[1])
		if other != "":
			why.append(other)
			return ""
		return named[0]
	# A purr that happens to be on the PATH is another version's: a released addon's own comes first
	var phase := own.phase
	if phase != PurrToolchain.Phase.NONE:
		return own.command() if phase == PurrToolchain.Phase.READY else ""
	var exe := "purr.exe" if OS.get_name() == "Windows" else "purr"
	for dir in OS.get_environment("PATH").split(";" if OS.get_name() == "Windows" else ":", false):
		var p := dir.path_join(exe)
		if FileAccess.file_exists(p):
			return p
	return ""


## The project's simulated scripts by language: {"gd": [res:// paths], "cs": [res:// paths]}. A game's simulation is
## in one of them; scripts that aren't simulated (a HUD, a menu, a view) are in either, and mix freely. Its GDScript is
## only looked through where it has C# (the GDScript build reads it anyway). The nodes purr wrote for .purr components
## aren't the project's to say (_bindings)
func simulated_languages() -> Dictionary:
	var cs := PackedStringArray()
	for path in PurrBuildCSharp.find_scripts("res://"):
		if PurrSchema.node_component(path) == "":
			cs.append(path)
	var paths := PackedStringArray()
	if not cs.is_empty() or _has_csproj():
		var gd := []
		_find_scripts("res://", gd)
		for s in gd:
			paths.append(s.path)
	return {"gd": paths, "cs": cs}


## What's wrong with a project whose simulation is in both languages, "" for one that isn't
static func mixed_languages(found: Dictionary) -> String:
	if found.gd.is_empty() or found.cs.is_empty():
		return ""
	return ("Purr: this project has simulated GDScript (%s) and simulated C# (%s), and a game's simulation is written in one "
		+ "language. Keep the simulated scripts of one language and make the others plain, as a HUD, a menu or a view is (those "
		+ "mix freely with either, and call the simulation's commands and read its state), or move them to the other "
		+ "language. A .purr library is reachable from both.") % [_listed(found.gd), _listed(found.cs)]


static func _listed(paths: PackedStringArray) -> String:
	var shown := paths.slice(0, 5)
	return ", ".join(shown) + ((" and %d more" % (paths.size() - shown.size())) if paths.size() > shown.size() else "")


## Which bindings the project's .purr libraries get: C# where it's a .NET project (a .csproj), GDScript where it has a
## script of its own in GDScript, or isn't a .NET project. Both where both: the libraries are reachable from either.
## `nodes`: whether their components' nodes are C#, as a .NET project's are unless its simulation is GDScript.
func _bindings(found := simulated_languages()) -> Dictionary:
	var csharp := _has_csproj()
	return {"cs": csharp, "gd": not csharp or _has_gd("res://"), "nodes": csharp and found.gd.is_empty()}


static func _has_csproj() -> bool:
	return Array(DirAccess.get_files_at("res://")).any(func(file: String) -> bool: return file.get_extension() == "csproj")


## The runner's autoload, `Purr`, which plays the game. The plugin adds it when the editor opens the project; a project set
## up without the editor (project.godot written by hand, `--import`, then a build from a script) gets it from its first
## build, so what that build makes runs.
static func add_autoload() -> void:
	if ProjectSettings.has_setting("autoload/" + AUTOLOAD):
		return
	ProjectSettings.set_setting("autoload/" + AUTOLOAD, "*" + RUNNER)
	allow_signals()
	if ProjectSettings.save() != OK:
		push_error("Purr: can't save project.godot, so the game has no Purr autoload to run it. Add `%s=\"*%s\"` under [autoload] in project.godot." % [AUTOLOAD, RUNNER])


## Turns off Godot's warning of a signal its own script never names, whether it was on: a node's signals are emitted by the
## nodes that hit it, and `#@on(damaged)` is a comment to Godot, so it warns of good ones. Once, as the addon sets a project
## up or updates its scripts: a project that turns it on again keeps it. The caller saves the settings.
static func allow_signals() -> bool:
	if int(ProjectSettings.get_setting(UNUSED_SIGNAL, 0)) == 0:
		return false
	ProjectSettings.set_setting(UNUSED_SIGNAL, 0)
	return true


func _has_gd(dir: String) -> bool:
	var d := DirAccess.open(dir)
	if d == null:
		return false
	for file in d.get_files():
		if file.get_extension() == "gd" and not file.ends_with(".purr.gd") and dir != PurrSchema.NODES:
			return true
	for sub in d.get_directories():
		if not sub.begins_with(".") and not (dir == "res://" and sub == "addons") and not d.is_link(sub) and _has_gd(dir.path_join(sub)):
			return true
	return false


# On first import Godot must see the generated class_name scripts before it loads the main scene.
func import_libraries() -> bool:
	var exe := find_purr()
	if exe == "" or not FileAccess.file_exists(exe):
		return true # The normal build waits for the toolchain.
	diagnostics.clear()
	_alike.clear()
	# A C# project's lowering, said as the addon starts rather than after its first `dotnet build`
	if not PurrBuildCSharp.find_scripts("res://").is_empty() and PurrBuildCSharp.find_purr_cs(exe) == "":
		_general(PurrBuildCSharp.missing_purr_cs(exe))
		return false
	var inputs := shared.discover()
	var bindings := _bindings()
	return publish_libraries(shared.check(exe, bindings.cs, inputs, bindings.gd, bindings.nodes))


# No scene access or editor settings on this path. Safe to run on the save worker.
func check_libraries() -> bool:
	var found := simulated_languages()
	var mixed := mixed_languages(found)
	cs_build = null
	if mixed != "":
		shared.error = mixed
		return false
	var bindings := _bindings(found)
	var checked := shared.check(purr_path, bindings.cs, shared.discover(), bindings.gd, bindings.nodes)
	if not found.cs.is_empty() or shared.has_csharp_nodes():
		cs_build = PurrBuildCSharp.new()
	return checked


func publish_libraries(checked: bool) -> bool:
	if checked and shared.publish():
		return true
	diagnostics.append_array(shared.problems)
	if _errors() == 0:
		_general(shared.error)
	return false


## `full`: build the game for the runner (before Play); otherwise only check it (as a script or a scene is saved). `release`: an
## export's build, optimized and without DEBUG, into its own folder (RELEASE_OUT), so the editor's Play keeps its own.
## `server`: a dedicated server of the match instead, built by purr alone (no Godot), as the program at that path (its
## folder holds its .simulation), for `system` ("linux" from any) or this one; Godot games join it with Purr.request(CONNECT, "<address>/0", port)
func prepare(full: bool, release := false, server := "", system := "") -> Dictionary:
	var begun := begin(full)
	if waiting and waits:
		var own: PurrToolchain = PurrToolchain.the()
		while own.phase == PurrToolchain.Phase.FETCHING:
			OS.delay_msec(50)
		waiting = false
		if own.phase == PurrToolchain.Phase.FAILED:
			_general("Purr: " + own.words())
			return {"ok": false, "waiting": false}
		begun = begin(full)
	if not begun or not publish_libraries(check_libraries()):
		return {"ok": false, "waiting": waiting}
	if cs_build != null and not compile_csharp(PurrBuildCSharp.find_purr_cs(purr_path), release):
		return {"ok": false}
	return bake(full, release, server, system)


## A build in this process failed and said why: the runner started after it (a script's `godot --script` run that builds,
## then quits) has nothing to add about the game that isn't there (runtime/purr_runner.gd)
const FAILED_MARK := &"purr_build_failed"


func begin(full: bool) -> bool:
	_full = full
	_debug_inputs.clear()
	diagnostics.clear()
	_alike.clear()
	hints.clear()
	texts.clear()
	output = ""
	ok = false
	waiting = false
	var why := []
	purr_path = find_purr(why)
	if not why.is_empty():
		_general("Purr: " + why[0])
		return false
	var own: PurrToolchain = PurrToolchain.the()
	if purr_path == "" and own.phase != PurrToolchain.Phase.NONE:
		# On its way: nothing is wrong, and the game is built when it's here (a Play pressed meanwhile plays then)
		if full or own.phase != PurrToolchain.Phase.FAILED:
			own.begin()
		var phase := own.phase
		waiting = phase == PurrToolchain.Phase.FETCHING
		if waiting:
			return false
		if phase != PurrToolchain.Phase.READY:
			_general("Purr: " + own.words())
			return false
		purr_path = own.command()
	if purr_path == "" or not FileAccess.file_exists(purr_path):
		_general("Purr: can't find the purr command%s, which builds the game. Set Editor Settings > Cheetah > Purr Path to purr%s." % [
			(" at " + purr_path) if purr_path != "" else "", ".exe" if OS.get_name() == "Windows" else ""])
		return false
	_read_again()
	return true


static var _as_read := {}   # The scenes and resources Godot has in memory: what each file had as this last looked


# Godot goes on with the scene it has in memory where git or a text editor changed the file, and the game would be built of
# that one while Play loads the new: each that changed is read again first, in place, so what names it has the new one too
static func _read_again() -> void:
	var paths := []
	_scene_files("res://", paths, ["tscn", "scn", "tres", "res"])
	for path: String in paths:
		if not ResourceLoader.has_cached(path):
			_as_read.erase(path)
			continue
		var has := FileAccess.get_md5(path)
		if _as_read.get(path, "") != has:
			_as_read[path] = has
			ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_REPLACE)


func compile_csharp(exe: String, release := false) -> bool:
	if _full and not release:
		_debug_inputs = _sources(true)
	var before := _csharp_texts()
	var compiled := cs_build.compile_scripts(exe, purr_path, RELEASE_OUT if release else OUT, SOURCE)
	var after := _csharp_texts()
	for path in before:   # purr-cs read the files itself in between: one that changed meanwhile may be either
		if after.get(path) == before[path]:
			texts[path] = before[path]
	if compiled:
		return true
	diagnostics.append_array(cs_build.diagnostics)
	output = cs_build.output
	return false


static func _csharp_texts() -> Dictionary:
	var paths := PackedStringArray()
	PurrBuildCSharp._walk_cs("res://", null, paths)
	var out := {}
	for path in paths:
		out[path] = FileAccess.get_file_as_string(path)
	return out


const INPUTS := OUT + "/simulation-inputs.json"
var _full := false
var _debug_inputs := {}


# C# partial classes and helpers can contribute without any simulation attribute.
# GDScript tests and views, in contrast, are outside the simulated script set.
func _sources(compiling_csharp := false) -> Dictionary:
	var inputs := {}
	var csharp := compiling_csharp or not PurrBuildCSharp.find_scripts().is_empty()
	if not compiling_csharp:
		var scripts := []
		var all := []
		_find_scripts("res://", scripts, null, all)
		if not csharp:
			scripts.append_array(_events_scripts(all))
		for script in scripts:
			inputs[script.path] = script.text.sha256_text()
	if csharp:
		var cs := PackedStringArray()
		PurrBuildCSharp._walk_cs("res://", null, cs)
		for path in cs:
			inputs[path] = FileAccess.get_sha256(path)
	_library_inputs(inputs)
	return inputs


static func _library_inputs(inputs: Dictionary) -> void:
	var libraries := Shared.new()
	for path in libraries.discover().values():
		inputs[path] = FileAccess.get_sha256(path)
	if libraries.has_packages:
		inputs[Shared.MANIFEST] = FileAccess.get_sha256(Shared.MANIFEST)
		for path in libraries._dependencies():
			inputs[path] = FileAccess.get_sha256(path) if FileAccess.file_exists(path) else ""


# The path of what a resource needs, as ResourceLoader.get_dependencies names it
static func _path_of(reference: String) -> String:
	var path := reference.get_slice("::", 0)
	if path.begins_with("uid://"):
		var uid := ResourceUID.text_to_id(path)
		path = ResourceUID.get_id_path(uid) if ResourceUID.has_id(uid) else reference.get_slice("::", 2)
	return path


static func _resource(inputs: Dictionary, reference: String) -> void:
	var path := _path_of(reference)
	if path == "" or inputs.has(path) or path.get_extension() not in ["tscn", "scn", "tres", "res"]:
		return
	inputs[path] = FileAccess.get_sha256(path) if FileAccess.file_exists(path) else ""
	if FileAccess.file_exists(path):
		for dependency in ResourceLoader.get_dependencies(path):
			_resource(inputs, dependency)


static func _main_input(inputs: Dictionary) -> void:
	var main := PurrLower.main_scene_path()
	inputs["application/run/main_scene"] = main
	_resource(inputs, main)


static func _baked_inputs(inputs: Dictionary) -> void:
	var data: Variant = JSON.parse_string(FileAccess.get_file_as_string(OUT + "/godot.json"))
	if data is Dictionary:
		for key in ["scenes", "levels"]:
			for entry in data.get(key, []):
				_resource(inputs, str(entry.get("path", "")))
		if data.has("rows"):   # The game's own Resources, and which there are
			for type: String in data.rows:
				for path: String in data.rows[type].values():
					_resource(inputs, path)
			inputs["the project's Resources"] = "\n".join(PurrBuildResources.files()).sha256_text()
		if data.get("finds", false):   # A scene that came or went may be one that code loads by its path
			var paths := []
			_scene_files("res://", paths, SCENE_KINDS)
			paths.sort()
			inputs["the project's scenes"] = "\n".join(paths).sha256_text()


func stale_input() -> String:
	if not FileAccess.file_exists(INPUTS):
		return "missing simulation input record" if FileAccess.file_exists(OUT + "/schema.json") else ""
	var saved: Variant = JSON.parse_string(FileAccess.get_file_as_string(INPUTS))
	if not saved is Dictionary or not saved.has("application/run/main_scene"):
		return "invalid simulation input record"
	var current := _sources()
	_main_input(current)
	_baked_inputs(current)
	for path in saved:
		if current.get(path) != saved[path]:
			return str(path)
	for path in current:
		if not saved.has(path):
			return str(path)
	return ""


var dev_export := false
## An export's: the folder purr puts what a player ships in, every library the game links too (PurrExport)
var ships := ""


func bake(full: bool, release := false, server := "", system := "") -> Dictionary:
	var debug_client := full and not release and server == ""
	if debug_client:
		if cs_build == null:
			_library_inputs(_debug_inputs)
		_main_input(_debug_inputs)
	else:
		_debug_inputs.clear()
	var lower: PurrLower = null
	if cs_build != null:
		if not cs_build.bake(RELEASE_OUT if release else OUT, SOURCE, shared.shown_with({})):
			diagnostics.append_array(cs_build.diagnostics)
			return {"ok": false}
		diagnostics.append_array(cs_build.diagnostics.filter(func(d: Dictionary) -> bool: return d.severity == "warning"))
	else:
		lower = lower_project()
		if lower == null:
			return {"ok": false}
	if debug_client:
		_baked_inputs(_debug_inputs)
	var src := ProjectSettings.globalize_path(SOURCE)
	var out := ProjectSettings.globalize_path(RELEASE_OUT if release else OUT)
	# A check leaves the schedule too, as a build does: what a line costs its function is said as the script is saved
	var args: PackedStringArray = ["unity", src, "-o", out] if full \
		else ["schedule", src, "--json", "--write", ProjectSettings.globalize_path(PurrSchedule.FILE)]
	if server != "":
		args = server_args(server, release, system)
	else:
		args.append_array(shared.project_args())
		if full and (not release or dev_export):
			args.append("--dev")
		if full and release:
			args.append("--release")
	if full and ships != "":
		args.append_array(["--staged", ships])
	return {"ok": true, "purr_path": purr_path, "args": args, "lower": lower}


## What purr builds the dedicated server of the game just baked with, as the program at `server`
func server_args(server: String, release := false, system := "") -> PackedStringArray:
	var args: PackedStringArray = ["build", ProjectSettings.globalize_path(SOURCE), "--server", "--embedded-clients", "-o", server]
	if PurrTargets.flag(system) != "":
		args.append(PurrTargets.flag(system))
	args.append_array(shared.project_args())
	args.append("--release" if release else "--dev")
	return args


## Runs purr and waits: {code, messages, output} (purr_said.gd), and where it worked the `schedule` it wrote
## (PurrSchedule.read), read here as a big game's takes a moment. No scene or editor call: safe on a worker thread.
static func invoke_purr(exe: String, args: PackedStringArray) -> Dictionary:
	var res := Said.run(exe, args)
	if res.code == 0:   # none beside a release or a server
		var out := args.find("-o")
		var schedule := PurrSchedule.read(args[out + 1].path_join("schedule.json") if out != -1 else PurrSchedule.FILE)
		schedule.erase("lines")   # nearly all of it, and the Schedule window's alone
		res.schedule = schedule
	return res


## What the game just built was made of, as `purr register` takes it for the file its Consensus matches are watched with:
## {purr, args}. The same for every system.
func replay_source(dev: bool) -> Dictionary:
	var args: PackedStringArray = ["--replay", ProjectSettings.globalize_path(SOURCE)]
	args.append_array(shared.project_args())
	if dev:
		args.append("--dev")
	return {"purr": purr_path, "args": args}


## Finishes a build on the main thread after `invoke_purr` completes: what purr said, as diagnostics.
func finish(res: Dictionary, lower: PurrLower, args: PackedStringArray) -> bool:
	var code: int = int(res.get("code", -1))
	output = str(res.get("output", ""))
	for said in res.get("messages", []):
		diagnostics.append(Said.problem(said, lower != null))
	if code == -1:
		_general("Purr: couldn't start %s%s. Check that it's a purr for this system and that you may run it." % [purr_path, Said.because(res.get("why", ""))])
		return false
	if code != 0 and _errors() == 0:
		# `purr unity` is the command that builds a host's game, Godot's too: the developer is told of the build
		_general("Purr: building the game failed (purr %s, code %d):\n%s" % [args[0], code, output.strip_edges()])
	var authenticator := PurrServerAuth.script_asked()
	var why := PurrAuthentication.problem(authenticator) if authenticator != "" else ""
	if why != "":
		_general(why)
	ok = code == 0 and why == ""
	if code == 0:
		hints.append_array(PurrSchedule.hints(res.schedule))
		if cs_build != null:
			PurrSchedule.write_ide(res.schedule)
	if ok and not _debug_inputs.is_empty():
		ok = _write(INPUTS, JSON.stringify(_debug_inputs))
	return ok


func run(full: bool, release := false, server := "", system := "") -> bool:
	add_autoload()
	# SceneTree._initialize runs before the autoload enters the tree, even when the script quits there.
	if full and server == "" and not Engine.is_editor_hint():
		var tree := Engine.get_main_loop() as SceneTree
		if tree != null and not tree.root.is_inside_tree():
			tree.set_meta(&"purr_initial_build", true)
	var built := _run(full, release, server, system)
	if not built and not waiting and not Engine.is_editor_hint():
		Engine.set_meta(FAILED_MARK, true)
	elif built and full and server == "" and Engine.has_meta(FAILED_MARK):
		Engine.remove_meta(FAILED_MARK)
	return built


func _run(full: bool, release: bool, server: String, system: String) -> bool:
	var plan := prepare(full, release, server, system)
	if not plan.get("ok", false):
		return false
	var res := invoke_purr(plan.purr_path, plan.args)
	if not finish(res, plan.lower, plan.args):
		return false
	if server != "" and not publish_server(server, release, system):
		ok = false
	return ok


## What a built server checks its players with, beside it
func publish_server(server: String, release := false, system := "") -> bool:
	var auth := PurrServerAuth.new()
	var published := auth.publish(server, release, system, purr_path)
	diagnostics.append_array(auth.problems)
	return published


## Lowers every simulated script and the main scene into res://.godot/purr/src: the lowering, or null after saying
## what's wrong
## `plain`: the classes whose code asks for a place under a plain node, as the first time found them (PurrLowerPlain)
func lower_project(plain := {}) -> PurrLower:
	var errors_before := _errors()
	var said := diagnostics.size()
	_alike.clear()
	_navigation = PurrBuildNavigation.new()
	var scripts := []
	var lower := PurrLower.new()
	lower.plain = plain
	var all := []
	_find_scripts("res://", scripts, lower.plain_scripts, all)
	var read := {}
	for s in scripts + lower.plain_scripts:
		read[s.path] = true
	lower.other_scripts = all.filter(func(s: Dictionary) -> bool: return not read.has(s.path))
	var ours := {}
	for script in scripts:
		ours[script.path] = true
	lower.outside = PurrLower.outside_classes(all.filter(func(s: Dictionary) -> bool: return not ours.has(s.path)))
	for script in all:
		texts[script.path] = script.text
	_from_scene.clear()
	_met_from_scene.clear()
	_met_nodes.clear()
	for script: Dictionary in scripts:
		_from_scene.merge(PurrLowerNode.asked_in(script.text).scene)
	var scene := _main_scene(scripts)
	lower.navigation = _navigation
	lower.shared_types = shared.types
	lower.shared_helpers = shared.helpers
	lower.shared_components = shared.components
	lower.shared_events = shared.events
	lower.shared_without = shared.without
	var actions := _input_actions()
	var title: String = ProjectSettings.get_setting("application/config/name", "Game")
	var simulated := _simulated_paths(scripts, shared.components)
	lower.scene_reader = func(path: String) -> Dictionary: return _scene_root(path, simulated)
	# A scene simulated code changes to: its nodes as the main scene's
	lower.main_scene = PurrLower.main_scene_path()
	lower.level_reader = func(path: String): return _scene_nodes(path, simulated)
	lower.scenes_finder = func(roots: Dictionary) -> Dictionary: return _found_scenes(roots, simulated)
	var simulated_in := func(_root: Node) -> Dictionary: return simulated
	lower.levels_finder = func() -> Array: return _level_scenes(simulated_in)
	lower.pedals_finder = _scenes_have_pedals
	lower.kind_finder = _kind_in_scenes
	lower.node_finder = func(script: String, path: String, from_scene: bool) -> Array: return _nodes_at(script, path, from_scene, simulated)
	lower.tile_sets_finder = tile_sets
	lower.resource_scripts = resource_scripts(all)
	lower.resource_reader = _resource_class
	lower.resource_finder = func(types: Array, literal: Callable) -> PurrBuildResources: return PurrBuildResources.new(types, literal)
	_project_settings(lower)
	lower.events_scripts = _events_scripts(all)
	lower.actions_added = _adds_actions(all)
	if not _debug_inputs.is_empty():
		for script in scripts + lower.events_scripts:
			_debug_inputs[script.path] = script.text.sha256_text()
	var refused := ScriptCheck.problems(scripts + lower.events_scripts, all)
	lower.lower(scripts, scene, actions, title)
	if plain.is_empty() and not lower.found.is_empty() and lower.errors.is_empty():
		diagnostics.resize(said)
		return lower_project(lower.found)
	if not refused.is_empty():   # What Godot refuses is said in its words, and the project's other problems beside it
		var others := lower.errors.filter(func(e: Dictionary) -> bool:
			return e.code != "PGD0138" and not refused.any(func(r: Dictionary) -> bool: return r.file == e.file and r.line == e.line))
		lower.errors.clear()
		lower.errors.append_array(refused + others)
	var has_other_errors := false
	for e in lower.errors:
		if e.code != "PGD0063":
			has_other_errors = true
			break
	for e in lower.errors:
		if has_other_errors and e.code == "PGD0063":
			continue
		var message: String = e.message
		if e.code == "PGD0063":
			var outside := outside_match(_level_scenes(simulated_in), lower.main_scene, lower.levels.map(func(l: Dictionary) -> String: return l.path))
			if outside != "":
				message = "The match has no scene with this class at its root. " + outside
		diagnostics.append({"file": e.file, "line": e.line, "col": e.col, "severity": "error", "code": e.code,
			"message": message, "notes": []})
	_say_warnings(lower)
	if lower.errors.is_empty():
		var its_scenes := []
		_scene_files("res://", its_scenes)
		diagnostics.append_array(Wired.problems(its_scenes, lower.sides.wireable(lower), "PGD0099",
			func(file: String, name: String, sig: String, own: bool) -> String: return lower.sides.wired(lower, file, name, sig, own)))
	diagnostics.append_array(_navigation.problems(false, lower.met.get("scenes")))
	diagnostics.append_array(lower.tiles.problems)
	if lower.resources.rows != null:
		diagnostics.append_array(lower.resources.rows.problems)
	if not lower.errors.is_empty() or _errors() > errors_before:   # or a scene's node in the wrong place
		return null
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(SOURCE))
	var cs_scene := SOURCE.path_join("scene.purr")
	if FileAccess.file_exists(cs_scene):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(cs_scene))
	var unwritten := write_meshes(lower.mesh_files, SOURCE)
	if unwritten != "":
		_general(unwritten)
		return null
	if not _write(SOURCE.path_join(GAME), lower.text):
		return null
	unwritten = PurrBuildAnimator.write(lower.baked_animators.values(), SOURCE, "godot", lower.animator_players, lower.animator_uses, lower.clip_events())
	if unwritten == "":
		unwritten = _navigation.write(SOURCE, "godot", lower.navigation_asks, lower.met.classes, lower.met.scenes)
	if unwritten != "":
		_general(unwritten)
		return null
	# Where each of its lines came from, which purr puts in the C's #line: a native debugger (Visual Studio, Rider,
	# VS Code) attached to Godot stops on the GDScript's lines
	if not _write(SOURCE.path_join(GAME + ".map"), PurrLineMap.text(lower.lines, lower.host_names(), lower.nothing)):
		return null
	# purr adds the built-in packages the match names; an older version of the addon listed them here
	var packages := SOURCE.path_join("purr.packages")
	if FileAccess.file_exists(packages):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(packages))
	var shown := {"scene": PurrLower.main_scene_path(),
		"nodes": lower.nodes, "scenes": lower.scenes, "levels": _levels_shown(lower.levels), "components": lower.components, "views": lower.views, "system_views": lower.system_views, "here": lower.here,
		"data": shared.shown_with(lower.data.shown(lower.nobody)), "screen": lower.screen_sampler(), "actions": lower.actions_read(), "pixels": PurrLower.pixels(lower.flat_places)}
	var looks := PurrBuildAnimator.looks_of(lower.baked_animators.values())
	if not looks.is_empty():
		shown.looks = looks
	if lower.tiles.used:
		shown.merge({"tiles": lower.tiles.tiles, "tilemaps": lower.tiles.maps})
	if lower.menu:
		shown.menu = true
	for its: Dictionary in lower.scenes:
		if its.get("found", false):
			its.scripts = _scripts_in(load(its.path))
	if lower.finds_scenes():
		shown.finds = true
	var resources := lower.resources.rows
	if resources == null:
		if FileAccess.file_exists(SOURCE.path_join(PurrBuildResources.FILE)):
			DirAccess.remove_absolute(ProjectSettings.globalize_path(SOURCE.path_join(PurrBuildResources.FILE)))
	else:
		shown.rows = resources.paths
		shown.rows_loaded = resources.loaded(lower.resources.loads, lower.resources.found.keys())
		if not _write(SOURCE.path_join(PurrBuildResources.FILE), resources.text(lower.resources.found.keys())):
			return null
	shown.removed = removed_in(lower.text, shown)
	_write(OUT.path_join("godot.json"), JSON.stringify(shown, "  "))
	return lower


## The SimulatedComponents of the scenes `shown` has that the match's code takes off their nodes (`e.Remove(Burning)`):
## the runner takes their nodes out of the tree with them. Both languages' builds write it.
static func removed_in(text: String, shown: Dictionary) -> Array:
	var said := {}
	for found in RegEx.create_from_string("\\.Remove\\(([\\w ,]+)\\)").search_all(text):
		for name in found.get_string(1).split(","):
			said[name.strip_edges()] = true
	var out := {}
	for holder: Dictionary in [shown] + shown.get("scenes", []) + shown.get("levels", []):
		for component: Dictionary in holder.get("components", []):
			if said.has(component["class"]):
				out[component["class"]] = true
	return out.keys()


## Writes every simulated script's old calls (`Simulated.on(tick, _move)` in `_ready`) as the attributes they are now
## (`#@simulate` above `func _move`): the text of each it changed, by its path. `open`: the text of those that another
## program holds, by their paths, which are read from it and left for it to write
func update_scripts(open := {}) -> Dictionary:
	var scripts := []
	_find_scripts("res://", scripts)
	for script: Dictionary in scripts:
		script.text = open.get(script.path, script.text)
	var changed := PurrLower.updated(scripts)
	for path: String in changed.keys():
		if not open.has(path) and not _write(path, changed[path]):
			changed.erase(path)
	if not changed.is_empty() and allow_signals() and ProjectSettings.save() != OK:
		_general("Purr: can't save project.godot, so Godot warns of each signal that only other scripts emit. Set %s to Ignore in Project Settings." % UNUSED_SIGNAL)
	return changed


static func _adds_actions(scripts: Array) -> bool:
	return scripts.any(func(s: Dictionary) -> bool: return s.text.contains("InputMap.add_action"))


static func _input_actions() -> Dictionary:
	var actions := {}
	for p in ProjectSettings.get_property_list():
		var name: String = p.name
		if name.begins_with("input/"):
			var v = ProjectSettings.get_setting(name)
			if typeof(v) == TYPE_DICTIONARY and v.has("events"):
				actions[name.substr(6)] = v   # {deadzone, events}
	return actions


static func _project_settings(lower: PurrLower) -> void:
	lower.gravity = gravity_3d()
	lower.top_spin = top_spin_3d()
	lower.gravity_2d = (ProjectSettings.get_setting("physics/2d/default_gravity_vector", Vector2.DOWN) as Vector2) * \
		float(ProjectSettings.get_setting("physics/2d/default_gravity", 980.0))
	lower.host_migration = ProjectSettings.get_setting(PurrBuild.HOST_MIGRATION, false)
	lower.propagate_ownership = ProjectSettings.get_setting(PurrBuild.PROPAGATE_OWNERSHIP, true)
	lower.max_players = maxi(int(ProjectSettings.get_setting(PurrBuild.MAX_PLAYERS, PurrLower.DEFAULT_MAX_PLAYERS)), 1)
	lower.timeout = int(ProjectSettings.get_setting(PurrBuild.TIMEOUT, PurrLower.DEFAULT_TIMEOUT))
	lower.late_joiners = int(ProjectSettings.get_setting(PurrBuild.LATE_JOINERS, 0))
	lower.late_join_limit = int(ProjectSettings.get_setting(PurrBuild.LATE_JOIN_LIMIT, PurrLower.DEFAULT_LATE_JOIN_LIMIT))
	lower.max_rewind = float(ProjectSettings.get_setting(PurrBuild.MAX_REWIND, 0.0))
	lower.prediction = int(ProjectSettings.get_setting(PurrBuild.PREDICTION, 0))
	lower.prediction_range = float(ProjectSettings.get_setting(PurrBuild.PREDICTION_RANGE, 0.0))
	lower.early_inputs = ProjectSettings.get_setting(PurrBuild.EARLY_INPUTS, true)


## The project's scripts lowered as `texts` (path: text) has them, for Make Simulated (purr_port.gd): what is wrong with
## them is in its `errors`. Nothing is written, and no scene is made: a scene code spawns has the class of its root's script.
func lower_texts(given: Dictionary) -> PurrLower:
	var lower := PurrLower.new()
	var all := []
	for path: String in given:
		all.append({"path": path, "text": given[path], "header": PurrGDParser.read_header(given[path])})
	var scripts := []
	_sort_scripts(all, scripts, lower.plain_scripts)
	var classes := {}
	for s in scripts:
		classes[s.path] = s.header.name if s.header.name != "" else PurrSchema.class_of_file(s.path)
	lower.outside = PurrLower.outside_classes(all.filter(func(s: Dictionary) -> bool: return not classes.has(s.path)))
	lower.scene_reader = func(path: String) -> Dictionary:
		var packed := load(path) as PackedScene if ResourceLoader.exists(path) else null
		var root: String = Wired.script_of(packed.get_state(), ^".") if packed != null else ""
		return {"class": classes[root], "scale": Vector3.ONE} if classes.has(root) else {}
	lower.level_reader = func(path: String): return [] if ResourceLoader.exists(path) else null
	lower.kind_finder = _kind_in_scenes
	lower.tile_sets_finder = tile_sets
	_project_settings(lower)
	lower.events_scripts = _events_scripts(all)
	lower.resource_scripts = resource_scripts(all)
	lower.resource_reader = _resource_class
	lower.actions_added = _adds_actions(all)
	lower.lower(scripts, [], _input_actions(), "Game")
	return lower


## A file whose bytes are `text`'s is left alone: purr knows an unchanged game by its files' times.
func _write(path: String, text: String) -> bool:
	if FileAccess.file_exists(path) and FileAccess.get_file_as_bytes(path) == text.to_utf8_buffer():
		return true
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		_general("Purr: can't write %s: %s." % [path, error_string(FileAccess.get_open_error())])
		return false
	f.store_string(text)
	f.close()
	return true


## The big meshes and height maps a lowering names (PurrLower.mesh_files), each a file of `source`/meshes, and no others left there. A
## name is its bytes' hash, so one that's there whole is left as it is. What went wrong, or ""
static func write_meshes(files: Dictionary, source: String) -> String:
	var folder := source.path_join("meshes")
	if not files.is_empty():
		DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(folder))
	var there := {}
	if DirAccess.dir_exists_absolute(ProjectSettings.globalize_path(folder)):
		for file in DirAccess.get_files_at(folder):
			there[file] = true
	for file: String in files:
		var path := folder.path_join(file)
		var bytes: PackedByteArray = files[file]
		# (its size asked for, not the file opened, which for a level's hundreds of meshes took a second or more on Windows)
		if there.has(file) and FileAccess.get_size(path) == bytes.size():
			continue
		var f := FileAccess.open(path, FileAccess.WRITE)
		if f == null:
			return "Purr: can't write %s: %s. Close what has it open, and build again." % [path, error_string(FileAccess.get_open_error())]
		f.store_buffer(bytes)
		var err := f.get_error()
		f.close()
		if err != OK:
			DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
			return "Purr: can't write all of %s: %s. Check the disk has room, and build again." % [path, error_string(err)]
	for file: String in there:
		if file.get_extension() in ["mesh", "terrain"] and not files.has(file):
			DirAccess.remove_absolute(ProjectSettings.globalize_path(folder.path_join(file)))
	return ""


func _general(message: String) -> void:
	diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "", "message": message, "notes": []})


func _errors() -> int:
	var n := 0
	for d in diagnostics:
		if d.severity == "error":
			n += 1
	return n


## Whether a class is one of the bases a simulated script extends (SimulatedEvents isn't: see _events_scripts)
static func is_simulated_base(name: String) -> bool:
	return name in PurrLower.BASES or name in ["SimulatedSystem", "SimulatedInput"]


# The file of the script that one extends, "" where it's none of `names` (class name: path). `header`: PurrGDParser.read_header
static func _parent_path(header: Dictionary, names: Dictionary) -> String:
	return header.extends_path if header.extends_path != "" else names.get(header.extends, "")


# The project's simulated scripts: every .gd outside addons/ and .godot/ that extends a Simulated base, or a script
# that does (`extends Enemy`, `extends "res://enemy.gd"`), however far down. `plain` takes, of the remaining
# scripts, those that may start a worker, read the physics or call a simulated node's functions (PurrLower.plain_scripts).
# `all` is given every script, as read, with its PurrGDParser.read_header.
func _find_scripts(dir: String, out: Array, plain = null, all := []) -> void:
	_gd_files(dir, all)
	_sort_scripts(all, out, plain)


static func _sort_scripts(all: Array, out: Array, plain: Variant) -> void:
	var simulated := {}   # path: true
	var names := {}       # class name: path
	for s in all:
		if is_simulated_base(s.header.extends):
			simulated[s.path] = true
		if s.header.name != "":
			names[s.header.name] = s.path
	var found := true
	while found:
		found = false
		for s in all:
			if not simulated.has(s.path) and simulated.has(_parent_path(s.header, names)):
				simulated[s.path] = true
				found = true
	var simulated_names := PurrLowerNames.new(names.keys().filter(func(name: String) -> bool: return simulated.has(names[name])))
	for s in all:
		if PurrSchema.node_component(s.path) != "":
			continue   # a .purr component's, whose class the lowering has of purr (_declare_components)
		if simulated.has(s.path):
			out.append(s)
		elif plain != null and (s.text.contains("worker") or s.text.contains("native") or PurrGDAttributes.may_have(s.text) or PurrLower.has_physics_read(s.text)
				or simulated_names.any_in(s.text)):
			plain.append(s)


## The project's own Resource classes, of its scripts (as `_find_scripts` read them): those with a `class_name` that extend
## Resource, or another that does (one whose script has no name too, which the lowering says)
static func resource_scripts(all: Array) -> Array:
	var names := {}   # class name: path
	for s: Dictionary in all:
		if s.header.name != "":
			names[s.header.name] = s.path
	var out := {}     # path: the script
	var found := true
	while found:
		found = false
		for s: Dictionary in all:
			if not out.has(s.path) and (s.header.extends == "Resource" or out.has(_parent_path(s.header, names))):
				out[s.path] = s
				found = true
	return all.filter(func(s: Dictionary) -> bool: return s.header.name != "" and out.has(s.path))


# The class of the Resource at a path: the project's own by its name, or Godot's, "" where there's none
static func _resource_class(path: String) -> String:
	var its := load(path) as Resource if ResourceLoader.exists(path) else null
	if its == null:
		return ""
	var script := its.get_script() as Script
	return str(script.get_global_name()) if script != null and script.get_global_name() != &"" else its.get_class()


# The project's events autoloads: each script that extends SimulatedEvents, with the name Project Settings' Autoload
# gives it ("" where it isn't one, which the lowering says). `all` is every script, as _find_scripts read them.
func _events_scripts(all: Array) -> Array:
	var autoloads := {}   # path: name
	for p in ProjectSettings.get_property_list():
		var name: String = p.name
		if name.begins_with("autoload/"):
			autoloads[str(ProjectSettings.get_setting(name)).trim_prefix("*")] = name.substr(9)
	var out := []
	for s in all:
		if s.header.extends == "SimulatedEvents":
			out.append({"path": s.path, "text": s.text, "autoload": autoloads.get(s.path, "")})
	return out


func _gd_files(dir: String, out: Array) -> void:
	var d := DirAccess.open(dir)
	if d == null:
		return
	for sub in d.get_directories():
		if sub.begins_with(".") or (dir == "res://" and sub == "addons") or d.is_link(sub):
			continue
		_gd_files(dir.path_join(sub), out)
	for file in d.get_files():
		if file.get_extension() == "gd":
			var path := dir.path_join(file)
			var text := FileAccess.get_file_as_string(path)
			out.append({"path": path, "text": text, "header": PurrGDParser.read_header(text)})


## Whether a script is simulated: it extends a Simulated base, itself or through the scripts it extends
static func is_simulated(script: Script) -> bool:
	var s := script
	while s:
		var g := s.get_global_name()
		if g in PurrLower.BASES or g == "SimulatedSystem":
			return s != script
		s = s.get_base_script()
	return false


## Whether a script extends `SimulatedComponent` (directly or transitively)
static func is_component_script(script: Script) -> bool:
	var s := script
	while s:
		if s.get_global_name() == "SimulatedComponent":
			return s != script
		s = s.get_base_script()
	return false


## Whether a script extends `SimulatedSystem` (directly or transitively)
static func is_system_script(script: Script) -> bool:
	var s := script
	while s:
		if s.get_global_name() == "SimulatedSystem":
			return s != script
		s = s.get_base_script()
	return false


# `components`: the .purr files', whose scripts purr writes
static func _simulated_paths(scripts: Array, components := {}) -> Dictionary:
	var simulated := {}
	for name: String in components:
		simulated[PurrSchema.NODES.path_join(name + ".gd")] = "component"
	var names := {}
	var headers := {}   # path: PurrGDParser.read_header
	for s in scripts:
		var header := PurrGDParser.read_header(s.get("text", ""))
		headers[s.path] = header
		match header.extends:
			"SimulatedComponent": simulated[s.path] = "component"
			"SimulatedSystem": simulated[s.path] = "system"
			_: simulated[s.path] = true
		if header.name != "":
			names[header.name] = s.path
	# Propagate `component` kind through subclass chains (`extends Health` where `Health extends SimulatedComponent`)
	var changed := true
	while changed:
		changed = false
		for s in scripts:
			if typeof(simulated.get(s.path)) != TYPE_BOOL:
				continue
			var ppath := _parent_path(headers[s.path], names)
			if typeof(simulated.get(ppath)) == TYPE_STRING and simulated.get(ppath) == "component":
				simulated[s.path] = "component"
				changed = true
	return simulated


# The main scene's nodes the match has, as the scene places them: those that carry a simulated script, and the static
# bodies (scenery, whatever their script)
func _main_scene(scripts: Array) -> Array:
	var found = _scene_nodes(PurrLower.main_scene_path(), _simulated_paths(scripts, shared.components))
	return found if found != null else []


## A scene's nodes the match has, as the scene places them (the main scene's, or a level's simulated code changes to);
## null where there's no scene at `path`
func _scene_nodes(path: String, simulated: Dictionary):
	if path == "" or not ResourceLoader.exists(path):
		return null
	var packed := load(path) as PackedScene
	if packed == null:
		return null
	return EditorThread.run(func() -> Array:
		var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
		var out := []
		_walk(root, root, simulated, out)
		bake_curves(root, out)
		_from_root(root, out)
		_record_unresolved_links(packed, out)
		_navigation.read(root, path, _world_of)
		free_instance(root)
		return out)


# Which nodes of a scene the match opens its simulated code may find from its root: in their `from_scene`, the paths
func _from_root(root: Node, nodes: Array) -> void:
	for path: String in _from_scene:
		var its := PurrLowerNode.reach(root, root, path)
		_met_from_scene.get_or_add(path, []).append(its)
		for n: Dictionary in nodes:
			if not its.is_empty() and n.path == its.to:
				n.get_or_add("from_scene", []).append(path)


## Frees a scene the build instantiated to read, with the nodes its scripts made as their fields' first values
## (`var hud := Label.new()`) and never put under it: nothing else frees those, and they'd be leaked at exit
static func free_instance(root: Node) -> void:
	var made: Array[Node] = []
	_made_by_fields(root, root, made, {})
	root.free()
	for n in made:
		if is_instance_valid(n):
			n.free()


static func _made_by_fields(root: Node, node: Node, made: Array[Node], inspection: Dictionary) -> void:
	var script := node.get_script() as Script
	if script != null:
		if script.is_class("CSharpScript") and script.can_instantiate():
			if not inspection.has("bridge"):
				inspection.bridge = null
				var bridge := load("res://addons/purr/csharp/PurrCSharpGlobals.cs") as Script
				if bridge != null and bridge.can_instantiate():
					var globals: Object = bridge.new()
					if globals.has_method(&"_PurrBuildControls"):
						inspection.bridge = globals
			if inspection.bridge != null:
				for control: Node in inspection.bridge.call(&"_PurrBuildControls", node):
					_collect_unparented(root, control, made, inspection)
		for p in node.get_property_list():
			if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE and (p.type == TYPE_OBJECT or p.type == TYPE_ARRAY):
				var value: Variant = node.get(p.name)
				for v: Variant in (value if value is Array else [value]):
					if v is Node and is_instance_valid(v):
						_collect_unparented(root, v, made, inspection)
	for child in node.get_children():
		_made_by_fields(root, child, made, inspection)


static func _collect_unparented(root: Node, node: Node, made: Array[Node], inspection: Dictionary) -> void:
	if node != root and node.get_parent() == null and not made.has(node):
		made.append(node)
		_made_by_fields(root, node, made, inspection)


## What to do about the scenes with simulated nodes (`found`) that the match doesn't have, neither the main scene nor one
## of its `levels`: a menu is the main scene, and only plain code opens the level. "" where it has them all
static func outside_match(found: Array, main: String, levels: Array, change := "get_tree().change_scene_to_file") -> String:
	var outside := found.filter(func(path: String) -> bool: return path != main and path not in levels)
	if outside.is_empty():
		return ""
	return "The match starts with the main scene (%s) and has the scenes simulated code changes to: %s has simulated nodes and isn't one of them. Make it the main scene, with any menu over it, or change to it in simulated code (%s)." % [
		main, " or ".join(outside), change]


# The project's scenes a change to a path worked out as the game runs may load: each one with a node of the match whose
# root isn't a simulated node (that's a scene code instantiates). Godot has no list of a game's levels, as
# Unity's Build Settings is one. `simulated_in`: the simulated scripts of a scene's nodes, of its root
func _level_scenes(simulated_in: Callable) -> Array:
	var paths := []
	_scene_files("res://", paths)
	var out := []
	for path in paths:
		var packed := load(path) as PackedScene
		if packed == null:
			continue
		var some: Array = EditorThread.run(func() -> Array:
			var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
			var simulated: Dictionary = simulated_in.call(root)
			var script := root.get_script() as Script
			var its := []
			if script == null or not simulated.has(script.resource_path):
				var said := diagnostics.size()
				_walk(root, root, simulated, its)
				diagnostics.resize(said)   # a stray component is said when the level is read for the build, not here too
			free_instance(root)
			return its)
		if some.any(func(n: Dictionary) -> bool: return n.get("class", "") != "" or n.has("spawner") or not n.get("components", []).is_empty()):
			out.append(path)
	return out


# Whether one of the project's scenes has a PurrCar, by the script its file names: nothing is loaded for it
static func _scenes_have_pedals() -> bool:
	var paths := []
	_scene_files("res://", paths)
	var its := "path=\"%s\"" % PurrLowerVehicle.PEDALS_SCRIPT
	return paths.any(func(path: String) -> bool: return FileAccess.get_file_as_string(path).contains(its))


var _scene_texts := {}   # the project's scenes: their files' text


# What the node at `path`, which the script at `script` names, is in the project's scenes, by its class: in one that has the script, or
# else in any (one that extends it may be on the node), and there one under the nodes that the path names, or else any of its name.
# "" for none, "Node" for one whose scene doesn't say. By their text, as nothing is loaded for it
func _kind_in_scenes(script: String, path: String) -> String:
	if _scene_texts.is_empty():
		var paths := []
		_scene_files("res://", paths)
		for scene: String in paths:
			_scene_texts[scene] = FileAccess.get_file_as_string(scene)
	var asked := path.trim_prefix("%")
	var above := asked.get_base_dir().replace("../", "").trim_prefix("..")
	var met := ""
	for has_it: bool in [true, false]:
		var named := ""
		for scene: String in _scene_texts:
			if _scene_texts[scene].contains("path=\"%s\"" % script) != has_it:
				continue
			var at: int = _scene_texts[scene].find("\n[node name=\"%s\"" % asked.get_file())
			while at != -1:
				var line: String = _scene_texts[scene].substr(at + 1, _scene_texts[scene].find("\n", at + 1) - at - 1)
				var kind := _kind_of_line(scene, at + 1)
				if kind != "" and (above == "" or ("/" + line.get_slice(" parent=\"", 1).get_slice("\"", 0)).ends_with("/" + above)):
					return kind
				named = kind if named == "" else named
				met = "Node"
				at = _scene_texts[scene].find("\n[node name=\"%s\"" % asked.get_file(), at + 1)
		if named != "":
			return named
	return met


# The class of the node whose line starts at `at` in a scene's text: another scene's root, where it's that
func _kind_of_line(path: String, at: int, depth := 0) -> String:
	var text: String = _scene_texts[path]
	var line := text.substr(at, text.find("\n", at) - at)
	var type := line.get_slice(" type=\"", 1).get_slice("\"", 0) if line.contains(" type=\"") else ""
	if type != "" or not line.contains("instance=ExtResource(") or depth > 8:
		return type
	var id := line.get_slice("instance=ExtResource(", 1).get_slice(")", 0)
	for its in text.split("\n[ext_resource ").slice(1):
		var head := its.get_slice("]", 0)
		var of := head.get_slice("path=\"", 1).get_slice("\"", 0)
		if head.contains(" id=" + id) and _scene_texts.has(of):
			return _kind_of_line(of, _scene_texts[of].find("[node name="), depth + 1)
	return ""


## The project's TileSets: those in files of their own, and those of its scenes' TileMapLayers
static func tile_sets() -> Array:
	var paths := []
	_scene_files("res://", paths, ["tscn", "scn", "tres", "res"])
	var out := []
	for path: String in paths:
		if path.get_extension() in ["tscn", "tres"] and not FileAccess.get_file_as_string(path).contains("type=\"TileSet\""):
			continue
		var its := load(path) if ResourceLoader.exists(path) else null
		if its is TileSet:
			out.append(its)
		elif its is PackedScene:
			var state: SceneState = its.get_state()
			for i in state.get_node_count():
				for j in state.get_node_property_count(i):
					var held: Variant = state.get_node_property_value(i, j)
					if held is TileSet and not out.has(held):
						out.append(held)
	return out


static func _scene_files(dir: String, out: Array, kinds := ["tscn"]) -> void:
	var d := DirAccess.open(dir)
	if d == null:
		return
	for sub in d.get_directories():
		if sub.begins_with(".") or (dir == "res://" and sub == "addons") or d.is_link(sub):
			continue
		_scene_files(dir.path_join(sub), out, kinds)
	for file in d.get_files():
		if file.get_extension() in kinds:
			out.append(dir.path_join(file))


# What the runner needs of each level (godot.json's `levels`, PurrRunner._show_level): its path, and its nodes and
# components as the main scene's are listed
static func _levels_shown(levels: Array) -> Array:
	return levels.map(func(l: Dictionary) -> Dictionary: return {"path": l.path, "nodes": l.nodes, "components": l.components})


## `pointed`: the nodes simulated fields are set to (_pointed_at), found here for a walk that starts with none
func _walk(root: Node, node: Node, simulated: Dictionary, out: Array, above := {}, pointed: Variant = null) -> void:
	if pointed == null:
		pointed = _pointed_at(root, simulated)
	if _is_component_node(node, simulated) and (above.is_empty() or above.has("joint")):
		_stray_component(root, node)
	var d := describe(root, node, simulated, pointed)
	var before := diagnostics.size()
	_unplayed(root, node, d, simulated)
	if not d.is_empty():
		var kind := PurrLowerRay.kind_of(d)
		var maybe: bool = kind != "" and d[kind].has("asked")   # What's wrong with it is said if it stays (PurrLowerRay.settle)
		if d.get("pointed", false):
			var moved := _animated(root, node, d, pointed[node] if pointed[node] != "" else "A field of simulated code")
			if not moved.is_empty() and maybe:
				d[kind]["moved"] = moved
			elif not moved.is_empty():
				_say(moved)
		if maybe:
			d[kind]["said"] = diagnostics.slice(before)
			diagnostics.resize(before)
		out.append(d)
	for child in node.get_children():
		_walk(root, child, simulated, out, d, pointed)


var _navigation := PurrBuildNavigation.new()   # the NavigationRegion3Ds of the scenes read here


var ticks := PurrLower.tick_rate()   # how many the match has a second: a C# game's build sets it
## The names of a node's fields that hold nodes of the match, where they aren't a GDScript's: a C# game's build sets it
var fields_held := Callable()
## ...and the nodes under a scene's root that its simulated code finds by their paths, [node, what finds it] each
var nodes_found := Callable()


# The nodes that simulated fields of a scene are set to (`@export var muzzle: Marker3D`), with the field that is: the match
# has each, one with no script too, as its place is what the field is for. {node: "`muzzle` of Gun"}. Not a joint, a wheel
# or a collision shape, which the match has as parts of a body, nor a node that has no place, which the lowering says
# (PGD0106). A RayCast that no such field is set to, but whose name a simulated script has, is there with "": the lowering,
# which reads the script, leaves out those it doesn't name (PurrLowerRay.settle). So is every region, obstacle and link
func _pointed_at(root: Node, simulated: Dictionary) -> Dictionary:
	var pointed := {}
	var scripts := []
	var left: Array[Node] = [root]
	while not left.is_empty():
		var node: Node = left.pop_back()
		left.append_array(node.get_children())
		var script := node.get_script() as Script
		if script == null or not simulated.has(script.resource_path):
			continue
		if not scripts.has(script):
			scripts.append(script)
		for name: String in (fields_held.call(node) if fields_held.is_valid() else _gd_fields_held(script)):
			var held: Variant = node.get(name)
			for one: Variant in (held if held is Array else [held]):
				if not (one is Node and is_instance_valid(one)) or (one != root and not root.is_ancestor_of(one)):
					continue
				var to: Node = one.get_parent() if one != root and _is_component_node(one, simulated) else one
				if (to is Node3D or to is Node2D) and not no_script(to) and not pointed.has(to) \
						and not (to is CollisionShape3D or to is CollisionShape2D or to is CollisionPolygon2D or to is CollisionPolygon3D):
					pointed[to] = "`%s` of %s" % [name, root.get_path_to(node)]
	if nodes_found.is_valid():
		for its: Array in nodes_found.call(root):
			var to: Node = its[0].get_parent() if its[0] != root and _is_component_node(its[0], simulated) else its[0]
			if (to is Node3D or to is Node2D) and not no_script(to) and not pointed.has(to) and not (to is CollisionShape3D or to is CollisionShape2D or to is CollisionPolygon2D):
				pointed[to] = its[1]
	else:
		_found_by_path(root, simulated, pointed)
	for kind: String in PurrGDParser.RAY_NODES:
		for ray: Node in root.find_children("*", kind, true, false):
			if not pointed.has(ray) and scripts.any(func(s: Script) -> bool: return PurrLowerRay.may_name(s, ray)):
				pointed[ray] = ""
	for kind: String in PurrLowerObstacle.TYPES:
		for ground: Node in root.find_children("*", kind, true, false):
			if not pointed.has(ground):
				pointed[ground] = ""
	for layer: Node in root.find_children("*", PurrLowerTiles.LAYER, true, false):
		if not pointed.has(layer) and scripts.any(func(s: Script) -> bool: return PurrLowerRay.may_name(s, layer)):
			pointed[layer] = ""
	return pointed


var _from_scene := {}       # the paths from the scene's root that the project's simulated scripts have
var _met_from_scene := {}   # ...each with what the scenes the match opens have there, [PurrLowerNode.reach, ...]
var _met_nodes := {}        # a script, by its file: {a path: what the scenes with the script have there}


# The nodes that simulated scripts name by their paths, which the match has where simulated code is what names them: as "" in
# `pointed`, for the lowering to leave out the others (PurrLowerRay.settle)
func _found_by_path(root: Node, simulated: Dictionary, pointed: Dictionary) -> void:
	var left: Array[Node] = [root]
	var found := []
	while not left.is_empty():
		var node: Node = left.pop_back()
		left.append_array(node.get_children())
		var script := node.get_script() as Script
		if script != null and simulated.has(script.resource_path):
			found.append_array(PurrLowerNode.reached(root, node).values())
	for path: String in _from_scene:
		found.append(PurrLowerNode.reach(root, root, path))
	for its: Dictionary in found:
		if its.is_empty() or not its.place:
			continue
		var to := root.get_node(NodePath(its.to))
		if not pointed.has(to) and not no_script(to) and not (to is CollisionShape3D or to is CollisionShape2D or to is CollisionPolygon2D):
			pointed[to] = ""


# What the project's scenes have at a path: from each node with the script, or from the root of each scene the match opens, of
# those read so far (PurrLower.node_finder)
func _nodes_at(script: String, path: String, from_scene: bool, simulated: Dictionary) -> Array:
	if from_scene:
		return _met_from_scene.get(path, [])
	if not _met_nodes.has(script):
		_met_nodes[script] = {}
		_kind_in_scenes("", "")   # (which reads their texts)
		for scene: String in _scene_texts:
			if not _scene_texts[scene].contains("path=\"%s\"" % script):
				continue
			var packed := load(scene) as PackedScene
			if packed != null:
				EditorThread.run(_meet.bind(packed, script))
	var met: Array = _met_nodes[script].get(path, [])
	# A scene placed in another may reach out of its own, which that one's node has
	return met if met.is_empty() or met.any(func(one: Dictionary) -> bool: return not one.is_empty()) else _in_placed(script, path)


func _meet(packed: PackedScene, script: String) -> void:
	var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
	for node: Node in [root] + root.find_children("*", "", true, false):
		var its := node.get_script() as Script
		if its == null or its.resource_path != script:
			continue
		var reached := PurrLowerNode.reached(root, node)
		for path: String in reached:
			_met_nodes[script].get_or_add(path, []).append(reached[path])
	free_instance(root)


# ...in the scenes that have one of those with the script in them
func _in_placed(script: String, path: String) -> Array:
	var holders := {}
	for scene: String in _scene_texts:
		if _scene_texts[scene].contains("path=\"%s\"" % script):
			holders[scene] = true
	for scene: String in _scene_texts:
		if not holders.has(scene) and holders.keys().any(func(held: String) -> bool: return _scene_texts[scene].contains("path=\"%s\"" % held)):
			var packed := load(scene) as PackedScene
			if packed != null:
				EditorThread.run(_meet.bind(packed, script))
	return _met_nodes[script].get(path, [])


static func _gd_fields_held(script: Script) -> Array:
	return script.get_script_property_list().filter(func(p: Dictionary) -> bool:
		return p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE and not str(p.name).begins_with("_")).map(func(p: Dictionary) -> String: return p.name)


const MOVED_BY_TRACK := ["position", "rotation", "rotation_degrees", "quaternion", "basis", "transform", "scale", "skew",
	"global_position", "global_rotation", "global_rotation_degrees", "global_transform", "global_basis"]


const MADE_BY_CODE := &"purr_made_by_code"   # on the root of a scene that is read as one code makes


# What's said of a node with no script, which a field is set to, that is where only this machine has it: on a bone of a
# skeleton the match doesn't play, or moved by an AnimationPlayer, itself or by a node between it and what its place is from
# in the match, `d` its description: the bone it's on (PurrBuildAnimator.posed) or what it's under. It would stay where the
# scene file has it. {} for any other
func _animated(root: Node, node: Node, d: Dictionary, field: String) -> Dictionary:
	var on_bone := d.has("posed")
	if on_bone and node is Node2D:   # (what the animations move there is a bone too)
		return {}
	var said := ""
	var above: Node = root.get_node(NodePath(d.parent)) if d.parent != "" else null
	var at := node
	while at != null and at != above and said == "":
		var path := str(root.get_path_to(node))
		if at is BoneAttachment3D:
			if not on_bone and not at.get_override_pose():
				said = "%s is set to %s, which is on the bone \"%s\", and the match doesn't play that skeleton's animations. Give the simulated node over the skeleton a PurrAnimator, with its AnimationTree, or set the field to a node that's on no bone." % [
					field, path, at.bone_name]
			break
		else:
			var player := _moved_by_animation(root, at)
			if player != "":
				said = "%s is set to %s, which the animations of %s move%s. The match doesn't play them, so it would have the node where the scene file does. Set the field to a node they don't move." % [
					field, path, player, "" if at == node else " with %s" % root.get_path_to(at)]
		at = at.get_parent() if at != root else null
	if said == "":
		return {}
	return {"file": root.scene_file_path if root.scene_file_path != "" else PurrLower.main_scene_path(), "line": 0, "col": 0, "severity": "error",
		"code": "PGD0106", "message": said + " To have it on this machine alone, take it out of the match's fields%s." % (
			"" if fields_held.is_valid() else ": start the field's name with `_`"), "notes": []}


# What Godot does of a body or an area that the match doesn't, and that a game would only find by playing it: said, as a
# warning, since the rest of the node is as it should be
func _unplayed(root: Node, node: Node, d: Dictionary, simulated: Dictionary) -> void:
	if d.has("animator"):
		look(d.animator, simulated)
	if node is PurrRunner:
		_warn(root, "%s does nothing: the `%s` autoload already runs the match. Delete the node from the scene." % [_named(root, node), AUTOLOAD])
	for said in PurrBuildAnimator.never_taken(node):
		_warn(root, said)
	_unplayed_top_level(root, node, d)
	_unplayed_settings(root, node, d, simulated)
	_animated_values(root, node, d, simulated)
	if not (node is CollisionObject3D or node is CollisionObject2D):
		return
	var path := _named(root, node)
	var dim := "2D" if node is Node2D else "3D"
	if (node is RigidBody3D or node is RigidBody2D) and node.custom_integrator and d.get("body", {}).get("type", "") == "Dynamic":
		_warn(root, "%s has Custom Integrator on, which does nothing in the match: gravity and damping move it all the same. Turn it off, and if its script does those, set its Gravity Scale to 0 and its Damp Modes to Replace." % path)
	if (node is Area3D or node is Area2D) and (node.gravity_space_override != Area3D.SPACE_OVERRIDE_DISABLED
			or node.linear_damp_space_override != Area3D.SPACE_OVERRIDE_DISABLED or node.angular_damp_space_override != Area3D.SPACE_OVERRIDE_DISABLED):
		_warn(root, "%s has a Gravity or Damp Space Override, which the match doesn't apply: what's inside falls as it does everywhere. Set it to Disabled and make it a SimulatedArea%s: keep what enters and leaves it in a list, and push each from its tick." % [path, dim])
	if node is CharacterBody3D or node is CharacterBody2D:
		var left_out := _unplayed_of_character(node)
		if not left_out.is_empty():
			var one := left_out.size() == 1
			_warn(root, "%s's %s nothing in the match. Set %s back to Godot's default, and change its velocity in its script instead.%s" % [path,
				left_out[0] + " does" if one else ", ".join(left_out.slice(0, -1)) + " and " + left_out[-1] + " do", "it" if one else "each",
				" To keep it in line, set that axis of its velocity to 0 and of its position back to the line, each tick before move_and_slide()." if "Axis Lock" in left_out else ""])
	_unplayed_script(root, node, d, simulated)
	if d.is_empty() or d.has("bone") or not d.get("body", {}).get("type", "") in ["Static", "Kinematic", "Area"]:
		return
	var moved := _animations_move(root)
	if moved.is_empty():
		return
	var at := node
	while at != null:
		if moved.has(at):
			if at is Node2D and PurrBuildAnimator.is_bone_2d(root, at):   # the match plays that one
				return
			if at == node or not (at is CollisionObject3D or at is CollisionObject2D):   # (what goes with a body that's said needs no word of its own)
				_warn(root, "%s is moved by the animations of %s%s, which the match doesn't play: in the match it stays where the scene has it. Move it from the tick of a script that extends Simulated%s%s." % [
					path, moved[at], "" if at == node else " with %s" % _named(root, at), "Area" if node is Area3D or node is Area2D else "AnimatableBody", dim])
			return
		if at == root or at.get("top_level"):
			return
		at = at.get_parent()


var _alike := {}   # [a scene, what's said]: {of: [the names of what it's of], warning}; a TileSet: its settings; a kind of PurrBuildSettings.PROJECT: what's said


# The settings of a node, its shapes and its animations that aren't Godot's defaults and do nothing in the match (PurrBuildSettings): what
# one has in one warning, and all of a scene that have the same in one, with how many there are
func _unplayed_settings(root: Node, node: Node, d: Dictionary, simulated: Dictionary) -> void:
	if d.is_empty():
		return
	var who := _named(root, node)
	var of := {who: [node]}
	for shape in node.get_children() if node is CollisionObject3D or node is CollisionObject2D else []:
		if shape is CollisionShape3D or shape is CollisionShape2D or shape is CollisionPolygon3D or shape is CollisionPolygon2D:
			of[_named(root, shape)] = [shape, shape.get("shape")]
	if node is GridMap and node.mesh_library != null:
		for item: int in node.mesh_library.get_item_list():
			of["%s's mesh %s" % [who, node.mesh_library.get_item_name(item)]] = node.mesh_library.get_item_shapes(item).filter(func(one: Variant) -> bool: return one is Shape3D)
	of.merge(PurrBuildAnimator.parts_of(node, who))
	var script := node.get_script() as Script
	var ticks := script != null and simulated.has(script.resource_path)
	for name: String in of:
		var found := []
		for one: Object in of[name].filter(func(one: Object) -> bool: return one != null):
			found.append_array(PurrBuildSettings.changed(one, is_jolt()).filter(func(its: Array) -> bool:
				return ticks and one == node or its[0].name != "process_physics_priority"))
		_say_settings(root, name, found)
	for apart: Array in PurrBuildAnimator.out_of_step(node, who):
		_say_alike(root, apart[0], apart[1])
	if node is TileMapLayer and node.tile_set != null and not d.get("body", {}).is_empty():
		if not _alike.has(node.tile_set):
			_alike[node.tile_set] = PurrBuildTiles.settings_changed(node.tile_set)
		_say_settings(root, "Tiles of " + PurrBuildTiles.called(node.tile_set), _alike[node.tile_set], true)
	var kind := "" if d.get("body", {}).is_empty() else "2d" if node is Node2D else "jolt" if is_jolt() else "3d"
	if kind != "" and not _alike.has(kind):
		_alike[kind] = PurrBuildSettings.said_of_project(kind)
		if _alike[kind] != "":
			_say({"file": "res://project.godot", "line": 0, "col": 0, "severity": "warning", "code": "PGD0092", "message": _alike[kind], "notes": []})


func _say_settings(root: Node, who: String, changed: Array, many := false) -> void:
	var own := changed.filter(func(one: Array) -> bool: return one[2] != "")
	for some: Array in own.map(func(one: Array) -> Array: return [one]) + [changed.filter(func(one: Array) -> bool: return one[2] == "")]:
		if some.is_empty():
			continue
		var what := PurrBuildSettings.said(some)
		if "%s" in what:   # (how a tick is ordered, which each language writes its own way)
			what = what % ("`[Before]` or `[After]`" if fields_held.is_valid() else "`#@before` or `#@after`")
		_say_alike(root, who, what, many)


func _say_alike(root: Node, who: String, what: String, many := false) -> void:
	var key := [root.scene_file_path if root.scene_file_path != "" else str(root.get_instance_id()), what]
	if not _alike.has(key):
		_warn(root, "%s %s %s" % [who, "have" if many else "has", what])
		_alike[key] = {"of": [who], "warning": diagnostics.back()}
	elif not who in _alike[key].of:
		_alike[key].of.append(who)
		_alike[key].warning.message = "%s and %d more have %s" % [_alike[key].of[0], _alike[key].of.size() - 1, what]


# Which of a PurrAnimator's tracks are of what each machine shows by itself, into what was said of it
func look(animator: Dictionary, simulated: Dictionary) -> void:
	PurrBuildAnimator.look(animator, func(at: Node, property: String) -> bool:
		var script := at.get_script() as Script
		var ours := script != null and simulated.has(script.resource_path)
		if property in MOVED_BY_TRACK and (ours or at is CollisionObject3D or at is CollisionObject2D or _is_shape(at)
				or at.get_children().any(func(child: Node) -> bool: return _is_component_node(child, simulated))):
			return true
		return _of_match(at, property) or (ours and property in (fields_held.call(at) if fields_held.is_valid() else _gd_fields_held(script))))


# What a scene's animations set of a node, its shapes and its SimulatedComponents beside where the node is: a hitbox's Disabled, an
# area's Monitoring, a simulated field. What a PurrAnimator's do the match plays, into the `puts` of what has it
# (PurrLowerCurves), and the build says what the match doesn't
func _animated_values(root: Node, node: Node, d: Dictionary, simulated: Dictionary) -> void:
	_unplayed_sounds(root, node)
	var sets := _animations_set(root)
	if d.is_empty() or sets.is_empty():
		return
	for at: Node in [node] + node.get_children().filter(func(child: Node) -> bool:
			return _is_shape(child) and (node is CollisionObject3D or node is CollisionObject2D) or _is_component_node(child, simulated)):
		if not sets.has(at):
			continue
		var script := at.get_script() as Script
		var fields: Array = [] if script == null or not simulated.has(script.resource_path) else fields_held.call(at) if fields_held.is_valid() else _gd_fields_held(script)
		var has: Dictionary = d
		if at != node and _is_shape(at):
			var its: Array = (d.body.get("shapes", []) + d.body.get("shapes_off", [])).filter(func(s: Dictionary) -> bool: return s.get("node", "") == str(at.name))
			has = {} if its.is_empty() else its[0]   # (one with no shape set is none of the match's)
		var played := {}   # [the animator's node, a track's path]: that is a put already
		for one: Dictionary in sets[at]:
			var path: NodePath = one.animation.track_get_path(one.track)
			if played.has([one.by, path]):
				continue
			var held: bool = one.property.get_slice(":", 0) in fields
			var by := "" if one.by == null else str(root.get_path_to(one.by))
			var puts := PurrLowerCurves.found(by, PurrBuildAnimator._tree_of(one.by), one.player, path, at, one.property, fields) if one.by != null and not has.is_empty() else []
			if not puts.is_empty() and (not has.has("puts") or has.puts[0].by == by):
				for put: Dictionary in puts:
					put.merge({"class": PurrSchema.class_of(script) if held and not fields_held.is_valid() else "", "on": str(root.get_path_to(at)), "said": [at, one, held]})
				has.get_or_add("puts", []).append_array(puts)
				played[[one.by, path]] = true
			elif not one.rests and (held or _of_match(at, one.property.get_slice(":", 0)) or _is_shape(at) and one.property.get_slice(":", 0) in MOVED_BY_TRACK) and not _keeps(one.animation, one.track, at.get_indexed(one.property)):
				_say_unplayed(root, at, one, held)


## Gives the animators of a scene's `nodes`, as described, what their clips set of them, and says of what no animator of the match
## sets that it does nothing, and of a shape that RESET doesn't keep off
func bake_curves(root: Node, nodes: Array) -> void:
	var puts := PurrLowerCurves.of(nodes)
	if puts.is_empty():
		return
	for n: Dictionary in nodes:
		for said: Array in PurrLowerCurves.bake(n.animator, n.path, nodes, ticks) if n.has("animator") else []:
			_warn_of_animation(root, said[0], said[1])
	for its: Array in puts:
		var said: Array = its[1].said
		its[1].erase("said")
		if its[1].has("index"):
			its[1]["unset"] = _unplayed_track(root, said[0], said[1], said[2])
		elif not its[1].has("idle") and not said[1].rests:
			_say_unplayed(root, said[0], said[1], said[2])
		if its[1].has("without"):
			# (Godot has it on too, and says nothing)
			if its[1].kind == "disabled" and said[0].disabled:
				_warn_of_animation(root, said[1].animation, ("The RESET animation has no track for Disabled of %s, so the shape is on while %s plays. Add one, with Disabled on."
					if said[1].player.has_animation("RESET") else "There is no RESET animation, so %s is on while %s plays. Add one with a track for Disabled, on.") % [_named(root, said[0]), its[1].without])
			its[1].erase("without")


var _tracks_said := {}   # An animation: {root: the scene it's said in, of: {a node there: [what's set of it]}, one: its first, warning}


# What is said of a track of a scene's animation that the match doesn't play, once an animation
func _say_unplayed(root: Node, at: Node, one: Dictionary, held: bool) -> void:
	if not _tracks_said.has(one.animation):
		_warn_of_animation(root, one.animation, "The animation %s" % one.name)
		_tracks_said[one.animation] = {"root": root.get_instance_id(), "of": {}, "warning": diagnostics.back(), "fix": ""}
	var its: Dictionary = _tracks_said[one.animation]
	if its.root != root.get_instance_id():
		return
	var names: Array = its.of.get_or_add(_named(root, at), [])
	var called := _track_called(one, held)
	if not called in names:
		names.append(called)
	names = its.of.values()[0]
	if its.fix == "":
		its.fix = _instead(one, at)
	its.warning.message = "The animation %s sets %s of %s%s, which does nothing in the match. %s" % [one.name, PurrBuildSettings.all_of(names), its.of.keys()[0],
		" and %d more" % (its.of.size() - 1) if its.of.size() > 1 else "", its.fix % ("it" if names.size() == 1 and its.of.size() == 1 else "them") if "%s" in its.fix else its.fix]


# ...of one alone
func _unplayed_track(root: Node, at: Node, one: Dictionary, held: bool) -> String:
	var fix := _instead(one, at)
	return "The animation %s sets %s of %s, which does nothing in the match. %s" % [one.name, _track_called(one, held), _named(root, at), fix % "it" if "%s" in fix else fix]


static func _track_called(one: Dictionary, held: bool) -> String:
	return "`%s`" % one.property.get_slice(":", 0) if held else PurrBuildSettings.called("/".join(one.property.split(":").slice(0, 2)))


# What to do instead of animating what the match doesn't play: `%s` for what it is
func _instead(one: Dictionary, at: Node) -> String:
	var what: String = one.property.get_slice(":", 0)
	if _is_shape(at) and what in MOVED_BY_TRACK and what != "position":
		if "rotation" in what or what in ["quaternion", "skew"]:
			return "Turn its body instead."
		what = "the size of its Shape" if what == "scale" else "its Position"
		return "Set %s in a tick instead." % what if one.by == null else "Animate %s instead." % what
	return "Set %s in a tick " + ("instead." if one.by == null else "or on a Call Method key's %s." % _key_heard())


# What a script hears a Call Method key by
func _key_heard() -> String:
	return "event" if fields_held.is_valid() else "signal"


func _warn_of_animation(root: Node, animation: Animation, message: String) -> void:
	_warn(root, message)
	var file := animation.resource_path.get_slice("::", 0)
	if file != "":
		diagnostics.back().file = file


# The sounds and the other animations that a PurrAnimator's would start, which it doesn't
func _unplayed_sounds(root: Node, node: Node) -> void:
	var player := PurrBuildAnimator.played_by(node)
	for name in player.get_animation_list() if player != null else PackedStringArray():
		var animation := player.get_animation(name)
		for kind: Array in [[Animation.TYPE_AUDIO, "a sound"], [Animation.TYPE_ANIMATION, "another animation"]]:
			if not _sounds_said.has([animation, kind[0]]) and range(animation.get_track_count()).any(func(t: int) -> bool:
					return animation.track_get_type(t) == kind[0] and animation.track_is_enabled(t) and animation.track_get_key_count(t) > 0):
				_sounds_said[[animation, kind[0]]] = true
				_warn_of_animation(root, animation, "The animation %s plays %s, which a PurrAnimator doesn't. Play it on a Call Method key's %s." % [name, kind[1], _key_heard()])


var _sounds_said := {}   # [an animation, which kind of its tracks]: that was said


static func _is_shape(node: Node) -> bool:
	return node is CollisionShape3D or node is CollisionShape2D or node is CollisionPolygon3D or node is CollisionPolygon2D


const OF_MATCH := ["CollisionObject3D", "CollisionObject2D", "CollisionShape3D", "CollisionShape2D", "CollisionPolygon3D", "CollisionPolygon2D", "Joint3D", "Joint2D"]


# Whether a property of a node is one of its body's, its shape's or its joint's
static func _of_match(node: Node, property: String) -> bool:
	if not OF_MATCH.any(func(cls: String) -> bool: return node.is_class(cls)) or property.begins_with("input_") or property.begins_with("debug_"):
		return false
	var cls := node.get_class()
	while cls != "Node3D" and cls != "Node2D":
		if ClassDB.class_get_property_list(cls, true).any(func(p: Dictionary) -> bool: return p.name == property):
			return true
		cls = ClassDB.get_parent_class(cls)
	return property == "process_mode"


# Whether a track keeps what it sets as the scene has it, `now`
static func _keeps(animation: Animation, track: int, now: Variant) -> bool:
	if animation.track_get_type(track) in [Animation.TYPE_ROTATION_3D, Animation.TYPE_SCALE_3D]:
		now = Quaternion.from_euler(now) if now is Vector3 and animation.track_get_type(track) == Animation.TYPE_ROTATION_3D else now
	return range(animation.track_get_key_count(track)).all(func(k: int) -> bool:
		var key: Variant = animation.bezier_track_get_key_value(track, k) if animation.track_get_type(track) == Animation.TYPE_BEZIER else animation.track_get_key_value(track, k)
		return is_equal_approx(key, now) if (key is float or key is int) and (now is float or now is int) else typeof(key) == typeof(now) and key == now)


# A body that a script moves which isn't simulated, its own or that of a node it goes along with: the match has the body, and
# doesn't run the script
func _unplayed_script(root: Node, node: Node, d: Dictionary, simulated: Dictionary) -> void:
	var kind: String = d.get("body", {}).get("type", "")
	if kind == "":
		return
	if _moves_itself(node, simulated) and _first_with(root, node):
		var to := node.get_class()
		while to != "" and not to.begins_with("StaticBody") and not PurrLower.BASES.has("Simulated" + to):   # (a PhysicalBone2D is a RigidBody2D)
			to = ClassDB.get_parent_class(to)
		var still := to.begins_with("StaticBody")   # (which never moves in the match)
		to = to.replace("StaticBody", "AnimatableBody")
		_warn(root, "%s's script can't move it: the match has the body, and the script isn't simulated. %s from the tick of a script that extends Simulated%s." % [
			_named(root, node), "Change the node to an %s, and move it" % to if still else "Move it", to])
	# What it goes along with, by PurrLowerCarried's rule: a rigid body and a character go their own way, with what's under them
	if not kind in PurrLowerCarried.KINDS or node is RigidBody3D or node is RigidBody2D or d.has("bone"):
		return
	var at := node
	while at != root and not at.get("top_level"):
		at = at.get_parent()
		if not (at is Node2D if node is Node2D else at is Node3D) or at is RigidBody3D or at is RigidBody2D or at is CharacterBody3D or at is CharacterBody2D:
			return
		if not (at is CollisionObject3D or at is CollisionObject2D) and _moves_itself(at, simulated) and _first_with(root, at):   # (one of those is said by itself)
			_warn(root, "%s's script isn't simulated, so in the match the bodies under %s don't go along with it. Move it from the tick of a script that extends SimulatedIdentity%s%s." % [
				_named(root, at), at.name, "2D" if at is Node2D else "",
				", by its position: the match has no path to follow" if at is PathFollow3D or at is PathFollow2D else ""])


var _said_with := {}   # [a script, the class of a node that has it, its scene]: the first such node, the one it's said of


# Whether what's wrong with a node's script is said of this node: a scene can have many with the same one, and it's the script
# that is to change
func _first_with(root: Node, node: Node) -> bool:
	return _said_with.get_or_add([node.get_script(), node.get_class(), root.get_instance_id()], node.get_instance_id()) == node.get_instance_id()


# What moves the node a script is on, beside MOVED_BY_TRACK's: what the script sets of it, and what it calls
const MOVED_BY_SETTING := ["velocity", "linear_velocity", "angular_velocity", "constant_force", "constant_torque", "engine_force", "steering", "brake",
	"progress", "progress_ratio"]
const MOVED_BY_CALLING := ["move_and_slide", "move_and_collide", "apply_force", "apply_central_force", "apply_impulse", "apply_central_impulse",
	"apply_torque", "apply_torque_impulse", "add_constant_force", "add_constant_central_force", "add_constant_torque", "set_axis_velocity",
	"translate", "translate_object_local", "global_translate", "rotate", "rotate_x", "rotate_y", "rotate_z", "rotate_object_local", "global_rotate",
	"look_at", "look_at_from_position", "move_local_x", "move_local_y"]
# What of a script's text does nothing: its comments, and the strings that aren't one word (the first group)
const DOES_NOTHING := r"(\"\w[\w:]*\"|'\w[\w:]*')|\"\"\"[\s\S]*?\"\"\"|'''[\s\S]*?'''|@\$?\"(?:[^\"]|\"\")*+\"|\"(?:\\[\s\S]|[^\"\\])*+\"|'(?:\\[\s\S]|[^'\\])*+'|(?:#|//)[^\n]*|/\*[\s\S]*?\*/"
# ...and what sets nothing of the node's: a dictionary's `{position = position}`, and C#'s `new Label3D { Position = ... }`
const OF_ANOTHER := r"(\{(?:[^{}]++|(?1))*+\})"
const OF_ANOTHER_CS := r"\b(?:new\s*[\w.:]*(?:<[^;(){}]{0,200}>[\w.]*)?\s*(?:\[[^\]]*\]\s*)*(?<args>\((?:[^()]++|(?&args))*+\))?|with|enum\s+\w+(?:\s*:\s*\w+)?)\s*(?<block>\{(?:[^{}]++|(?&block))*+\})"
# Where a script gives one of the names (%s) to something of its own: a variable, a parameter, a method, a field of another class in it
const NAMED_OWN := r"\b(?:var|const|for|func|signal)\s+(%s)\b"
const NAMED_OWN_CS := r"(?<![\w.])(?!(?:return|else|in|is|as|await|new|throw|case|do|out|ref|and|or|not|when|yield|goto)\b)[\w.]+(?:<[^;(){}]{0,200}>)?(?:\[[,\s]*\])*\??\s+(%s)\s*(?=[=;,(){]|in\b)"

var _movers := {}   # [a script, the class of a node that has it]: whether it moves the node


# Whether a node's script moves the node and isn't simulated. What another node's script does to it isn't looked for
func _moves_itself(node: Node, simulated: Dictionary) -> bool:
	var script := node.get_script() as Script
	if script == null or simulated.has(script.resource_path):
		return false
	var key := [script, node.get_class()]
	if not _movers.has(key):
		_movers[key] = _has_moves(script, node.get_class())
	return _movers[key]


# ...read from its text and that of those it extends, GDScript or C#: a statement that sets the node's own place or speed, a call
# that moves it, or a tween of it
static func _has_moves(script: Script, cls: String) -> bool:
	var cs := script.resource_path.get_extension() == "cs"
	var text := ""
	while script != null:
		text += script.source_code + "\n"
		script = script.get_base_script()
	text = RegEx.create_from_string(DOES_NOTHING).sub(text, "$1", true)
	text = RegEx.create_from_string(OF_ANOTHER_CS if cs else OF_ANOTHER).sub(text, "", true)
	# (its scale alone, as a pulse sets it, takes it nowhere)
	var sets: Array = (MOVED_BY_TRACK + MOVED_BY_SETTING).filter(func(n: String) -> bool: return n != "scale" and ClassDB.class_has_method(cls, "set_" + n))
	var calls: Array = MOVED_BY_CALLING.filter(func(n: String) -> bool: return ClassDB.class_has_method(cls, n)) + sets.map(func(n: String) -> String: return "set_" + n)
	var written := func(names: Array) -> Array: return names.map(func(n: String) -> String: return n.to_pascal_case() if cs else n)
	var others := _named_own(text, cs, written.call(sets) + written.call(calls))
	var left := func(names: Array) -> String: return "|".join(written.call(names).filter(func(n: String) -> bool: return not others.has(n)))
	var own := r"(?<![\w.])(?:(?:self|super|this|base)\s*\.\s*)?"
	var by_name := r"\s*[&^]?[\"'](?:%s)\b" % "|".join(sets)
	return RegEx.create_from_string("|".join([
		# (at a statement's beginning, so not in a call or a declaration)
		(r"(?:[;{}):>]|\belse)\s*" if cs else r"(?m)(?:^|[:;])[ \t]*") + own + r"(?:%s)(?:\s*\.\s*\w+|\s*\[[^\]]*\])*\s*(?:\*\*|[-+*/])?=(?![=>])" % left.call(sets),
		own + r"(?:%s)\s*\(" % left.call(calls),
		r"\b_(?:integrate_forces|IntegrateForces)\s*\(",
		own + r"(?:set|set_deferred|Set|SetDeferred)\s*\(" + by_name,
		r"\b(?:tween_property|TweenProperty)\s*\(\s*(?:self|this)\s*," + by_name])).search(text) != null


# Those of `names` that a script's text gives to something of its own, where they aren't its node's: {name: true}
static func _named_own(text: String, cs: bool, names: Array) -> Dictionary:
	var any := "|".join(names)
	var found := RegEx.create_from_string((NAMED_OWN_CS if cs else NAMED_OWN) % any).search_all(text)
	if not cs:   # (a function's parameters)
		var given := RegEx.create_from_string(r"[(,]\s*(%s)\b" % any)
		for f in RegEx.create_from_string(r"\bfunc\b[^()\n]*(\((?:[^()]++|(?1))*+\))").search_all(text):
			found.append_array(given.search_all(f.get_string(1)))
	var out := {}
	for one in found:
		out[one.get_string(1)] = true
	return out


# A node as the player knows it: the root by its name, any other by its path
static func _named(root: Node, node: Node) -> String:
	return str(node.name) if node == root else str(root.get_path_to(node))


# Top Level, on a node or on one that it's under, which in Godot leaves it where its own place says. In the match that's so of
# the main scene's and a level's bodies. Any other node goes along with the one it's under there, as what's on a bone does,
# and in a scene that code makes a body begins from where the root is put
func _unplayed_top_level(root: Node, node: Node, d: Dictionary) -> void:
	if d.is_empty() or d.has("joint") or d.has("wheel"):
		return
	var on: Dictionary = d.get("bone", d.get("posed", {}))
	if not on.is_empty():
		if on.has("loose"):
			_warn(root, "%s has Top Level on, which the match doesn't do for what's on a bone: that still goes along with %s. Turn Top Level off." % [
				_named(root, root.get_node(NodePath(on.loose))), _named(root, root.get_node(NodePath(on.animator)))])
		return
	var made := root.has_meta(MADE_BY_CODE)
	var body: String = d.get("body", {}).get("type", "")
	var top := node
	while top != root and not top.get("top_level"):
		top = top.get_parent()
	if not top.get("top_level") or top == root and (node != root or body != "" or not made):
		return
	var said := "%s has Top Level on, " % _named(root, top)
	if top == root:
		_warn(root, said + "which the match does for bodies only: there it goes along with any simulated node that code adds it to. Turn Top Level off, and add it to a node that isn't simulated.")
		return
	var own := top == node
	var it := "it" if own else "%s, which is under it," % root.get_path_to(node)
	if body != "":
		if made and d.get("carried", "") == "":
			# (the body's own, as what's on a bone under `top` may need that one off)
			_warn(root, said + "but in a scene that code makes, the match places %s from where %s is put, and turned as %s is. %s Top Level%s, and set its `%s` and `%s` in code." % [
				it, root.name, root.name, "Keep" if own else "Turn on %s's own" % node.name, " on" if own else "", _in_code("global_position"), _in_code("global_rotation")])
		return
	var above: Node = root.get_node(NodePath(d.parent)) if d.get("parent", "") != "" else root if made else null
	if above == null or not above.is_ancestor_of(top):   # (or both go with it)
		return
	var short := "it" if own else str(node.name)
	var out := "move %s out from under %s" % [short, root.get_path_to(above)] if above != root else "give the scene a plain root, with both under that"
	if made and d["class"] == "":
		out = "%sset its `%s` and `%s` each tick" % ["" if own else "move %s out from under %s, and " % [short, root.get_path_to(top)],
			_in_code("global_position"), _in_code("global_rotation")]
	elif made:   # (code can only add a scene whose root has a simulated script)
		out = "make %s a scene of its own, which code adds beside %s" % [short, root.name]
	# (off on a node above, the bodies under that would go along too)
	out = "Turn Top Level off, and " + out if own else out[0].to_upper() + out.substr(1)
	_warn(root, said + "which the match does for bodies only: there %s goes along with %s. %s." % [it, _named(root, above), out])


# A property as the game's scripts name it: a C# game's are in PascalCase
func _in_code(property: String) -> String:
	return property.to_pascal_case() if fields_held.is_valid() else property


# A character's settings that aren't Godot's defaults and that the match moves it without. In Floating only Axis Lock counts
static func _unplayed_of_character(node: Node) -> Array[String]:
	var out: Array[String] = []
	if node is CharacterBody3D and (node.axis_lock_linear_x or node.axis_lock_linear_y or node.axis_lock_linear_z):
		out.append("Axis Lock")
	if node.motion_mode == CharacterBody3D.MOTION_MODE_FLOATING:
		return out
	for one: Array in [["Constant Speed", node.floor_constant_speed], ["Block On Wall", not node.floor_block_on_wall],
			["Slide On Ceiling", not node.slide_on_ceiling], ["Wall Min Slide Angle", absf(node.wall_min_slide_angle - deg_to_rad(15.0)) > 0.001],
			["Platform Floor Layers", node.platform_floor_layers != 0xFFFFFFFF], ["Platform Wall Layers", node.platform_wall_layers != 0]]:
		if one[1]:
			out.append(one[0])
	return out


func _warn(root: Node, message: String) -> void:
	_say({"file": root.scene_file_path if root.scene_file_path != "" else PurrLower.main_scene_path(), "line": 0, "col": 0,
		"severity": "warning", "code": "PGD0092", "message": message, "notes": []})


func _say_warnings(lower: PurrLower) -> void:
	for w in lower.warnings:
		_say({"file": w.file, "line": w.line, "col": w.col, "severity": "warning", "code": w.code, "message": w.message, "notes": []})


# Each thing once: several nodes can share what's wrong, such as the skeleton they're on
func _say(one: Dictionary) -> void:
	if not diagnostics.has(one):
		diagnostics.append(one)


const ANIMATIONS_MOVE := &"purr_animations_move"
const ANIMATIONS_SET := &"purr_animations_set"


# The nodes of a scene that its AnimationPlayers have tracks to move: {node: the player's path}. Every body asks, so they're
# looked for once, and kept on the root, which the build made to read its scene
static func _animations_move(root: Node) -> Dictionary:
	if not root.has_meta(ANIMATIONS_MOVE):
		_look_at_animations(root)
	return root.get_meta(ANIMATIONS_MOVE)


# ...and those they set anything else of, or a shape's place: {node: [{player, by: the node whose PurrAnimator plays it, null for
# none, name: the animation's, animation, track, property: "shape:size", rests: whether it's RESET's}]}
static func _animations_set(root: Node) -> Dictionary:
	if not root.has_meta(ANIMATIONS_SET):
		_look_at_animations(root)
	return root.get_meta(ANIMATIONS_SET)


static func _look_at_animations(root: Node) -> void:
	var moved := {}
	var sets := {}
	for player: AnimationPlayer in ([root] if root is AnimationPlayer else []) + root.find_children("*", "AnimationPlayer", true, false):
		var from := player.get_node_or_null(player.root_node)
		if from == null:
			continue
		var by := PurrBuildAnimator.who_plays(root, player)
		for name in player.get_animation_list():
			var animation := player.get_animation(name)
			for t in animation.get_track_count():
				var path := animation.track_get_path(t)
				var type := animation.track_get_type(t)
				var moves := _moves(type, path)
				if not moves and (not type in [Animation.TYPE_VALUE, Animation.TYPE_BEZIER] or path.get_subname_count() == 0 or not animation.track_is_enabled(t)):
					continue
				var node := from.get_node_or_null(NodePath(path.get_concatenated_names()))
				if node == null:
					continue
				if not moves or _is_shape(node) and animation.track_is_enabled(t):
					var property: String = {Animation.TYPE_POSITION_3D: "position", Animation.TYPE_ROTATION_3D: "rotation", Animation.TYPE_SCALE_3D: "scale"}.get(type, str(path.get_concatenated_subnames()))
					# (RESET is the editor's: how the scene is saved)
					sets.get_or_add(node, []).append({"player": player, "by": by, "name": name, "animation": animation, "track": t, "property": property, "rests": name.get_file() == "RESET"})
				if moves and not moved.has(node):
					moved[node] = str(root.get_path_to(player))
	root.set_meta(ANIMATIONS_MOVE, moved)
	root.set_meta(ANIMATIONS_SET, sets)


# Whether an animation's track of a kind moves the node its path names
static func _moves(kind: int, path: NodePath) -> bool:
	if kind in [Animation.TYPE_VALUE, Animation.TYPE_BEZIER] and path.get_subname_count() > 0:
		return str(path.get_subname(0)) in MOVED_BY_TRACK
	return kind in [Animation.TYPE_POSITION_3D, Animation.TYPE_ROTATION_3D, Animation.TYPE_SCALE_3D] and path.get_subname_count() == 0


# The AnimationPlayer of a scene that has a track which moves `node`, by its path; "" for none
static func _moved_by_animation(root: Node, node: Node) -> String:
	return _animations_move(root).get(node, "")


# Whether a node's script is a SimulatedComponent's
static func _is_component_node(node: Node, simulated: Dictionary) -> bool:
	var script := node.get_script() as Script
	if script == null:
		return false
	var kind = simulated.get(script.resource_path)
	return (typeof(kind) == TYPE_STRING and kind == "component") or is_component_script(script)


# A SimulatedComponent whose parent the match has no entity for: its fields would go nowhere
func _stray_component(root: Node, node: Node) -> void:
	var where := root.scene_file_path if root.scene_file_path != "" else PurrLower.main_scene_path()
	var cls := (node.get_script() as Script).get_global_name()
	diagnostics.append({"file": where, "line": 0, "col": 0, "severity": "error", "code": "",
		"message": "Purr: %s (%s, a SimulatedComponent) isn't right under a simulated node, whose entity its fields go on. Move it under the simulated node or body it belongs to, in %s." % [
			str(root.get_path_to(node)), cls if cls != "" else node.get_script().resource_path.get_file(), where], "notes": []})


const SCENE_KINDS := ["tscn", "scn"]
var _found := {}   # {path: what _scene_root says} of the scenes _found_scenes looked at, {} for one the match can't have


## The project's scenes whose root has one of the scripts `roots`, each as `_scene_root` says it: those that code may load by a
## path worked out as the game runs. Only scenes that name such a script, or another scene that does, are loaded for it. What is
## wrong with one is a warning, as nothing may make it yet, and it's left out
func _found_scenes(roots: Dictionary, simulated: Dictionary) -> Dictionary:
	var out := {}
	for path: String in scenes_rooted(roots):
		if not _found.has(path):
			var said := diagnostics.size()
			_found[path] = _scene_root(path, simulated)
			for problem: Dictionary in diagnostics.slice(said):
				if problem.severity == "error":
					problem.severity = "warning"
					problem.message = "`load` can't give this scene to simulated code until this is mended: " + problem.message
					_found[path] = {}
		if not _found[path].is_empty():
			out[path] = _found[path].duplicate(true)
	return out


## The paths of the project's scenes whose root has one of the scripts `roots`, `{path: true}`, in one order on every machine
static func scenes_rooted(roots: Dictionary) -> Array:
	var paths := []
	_scene_files("res://", paths, SCENE_KINDS)
	paths.sort()
	var naming := {}
	return paths.filter(func(path: String) -> bool:
		if not _names_script(path, roots, naming):
			return false
		var packed := load(path) as PackedScene
		return packed != null and roots.has(_root_script(packed)))


# Whether the scene at `path` names one of `scripts`, or a scene that does. `known`: the answers so far
static func _names_script(path: String, scripts: Dictionary, known: Dictionary) -> bool:
	if not known.has(path):
		known[path] = false
		for reference in ResourceLoader.get_dependencies(path):
			var on := _path_of(reference)
			if scripts.has(on) or on.get_extension() in SCENE_KINDS and _names_script(on, scripts, known):
				known[path] = true
				break
	return known[path]


# The path of the script at a scene's root, its own or that of the scene it's made from; "" for none
static func _root_script(packed: PackedScene) -> String:
	while packed != null:
		var state := packed.get_state()
		for i in state.get_node_property_count(0) if state.get_node_count() > 0 else 0:
			if state.get_node_property_name(0, i) == &"script":
				var script := state.get_node_property_value(0, i) as Script
				return script.resource_path if script != null else ""
		packed = state.get_node_instance(0) if state.get_node_count() > 0 else null
	return ""


# The scripts of a scene's nodes, which the runner reads before it loads the scene
static func _scripts_in(packed: PackedScene) -> Array:
	var out := {}
	var state := packed.get_state()
	for n in state.get_node_count():
		for i in state.get_node_property_count(n):
			var held: Variant = state.get_node_property_value(n, i)
			if held is Script and held.resource_path != "" and not held.resource_path.contains("::"):
				out[held.resource_path] = true
	return out.keys()


# A scene code instantiates: its root, described as a node of the main scene is
func _scene_root(path: String, simulated: Dictionary) -> Dictionary:
	var packed := load(path) as PackedScene if ResourceLoader.exists(path) else null
	if packed == null:
		return {}
	return EditorThread.run(_described_root.bind(packed, path, simulated))


func _described_root(packed: PackedScene, path: String, simulated: Dictionary) -> Dictionary:
	var root := packed.instantiate(PackedScene.GEN_EDIT_STATE_DISABLED)
	root.set_meta(MADE_BY_CODE, true)
	if _is_component_node(root, simulated):
		_stray_component(root, root)
	var d := describe(root, root, simulated)
	_unplayed(root, root, d, simulated)
	if not d.is_empty():
		# Its nodes under the root the match has (bodies, simulated nodes, joints), each placed in the root's own frame,
		# as code puts the root where it wants it
		var nested := []
		var pointed := _pointed_at(root, simulated)
		for child in root.get_children():
			_walk(root, child, simulated, nested, d, pointed)
		bake_curves(root, [d] + nested)
		from_root(root, nested)
		d["nested"] = nested
		_record_unresolved_links(packed, [d] + nested)
		misplaced_spawners([d] + nested, path, diagnostics)
		_navigation.read(root, path, _world_of)
	free_instance(root)
	return d


## Says each player spawner among the nodes of a scene code makes, `path`, in `said` (GDScript's builds and C#'s)
static func misplaced_spawners(nodes: Array, path: String, said: Array) -> void:
	for n: Dictionary in nodes:
		if n.has("spawner"):
			var problem := {"file": path, "line": 0, "col": 0, "severity": "error", "code": PurrLowerSpawner.CODE,
				"message": PurrLowerSpawner.misplaced(n, path), "notes": []}
			if not said.has(problem):
				said.append(problem)


## What is under a scene's root (nodes and joints as `describe` says them), put from the root's own place and turn, which
## code that makes the scene sets. As far from it as they are shown: its scale is in that
static func from_root(root: Node, nodes: Array) -> void:
	for n: Dictionary in nodes:
		var at: Dictionary = n.get("joint", n)
		if at.get("flat", false):
			if root is Node2D:
				PurrBuild2D.put_from(PurrBuild2D.from_root(root as Node2D), at)
				PurrLowerPlain.put_from(PurrBuild2D.from_root(root as Node2D), n)
		elif root is Node3D:
			var turned := (root as Node3D).transform.basis.get_rotation_quaternion()
			at.position = turned.inverse() * ((at.position as Vector3) - (root as Node3D).position)
			at.rotation = turned.inverse() * (at.rotation as Quaternion)
			PurrLowerPlain.put_from(Transform3D(Basis(turned), (root as Node3D).position).affine_inverse(), n)


# A hand-written scene can store a NodePath but omit the node_paths entry Godot needs to resolve it.
# Keep only explicit, nonempty paths where the instantiated field is null. The lowering knows which
# fields are exported simulated node references (including those declared by an ancestor).
static func _record_unresolved_links(packed: PackedScene, nodes: Array) -> void:
	var slots := {}
	for n in nodes:
		for holder in [n] + n.get("components", []):
			for name in holder.get("fields", {}):
				if holder.fields[name] == null:
					if not slots.has(holder.path):
						slots[holder.path] = {}
					slots[holder.path][name] = holder
	for link in unresolved_links(packed, slots):
		var holder: Dictionary = slots[link.path][link.field]
		if not holder.has("unresolved_links"):
			holder["unresolved_links"] = {}
		holder.unresolved_links[link.field] = link.target


## Both bakes supply null slots keyed by node path and field name. No assignment means an optional reference.
static func unresolved_links(packed: PackedScene, slots: Dictionary) -> Array:
	var out := []
	if slots.is_empty():
		return out
	var state := packed.get_state()
	for i in state.get_node_count():
		var path := str(state.get_node_path(i)).trim_prefix("./")
		if not slots.has(path):
			continue
		for j in state.get_node_property_count(i):
			var name := str(state.get_node_property_name(i, j))
			if not slots[path].has(name):
				continue
			var value = state.get_node_property_value(i, j)
			if value is NodePath and not value.is_empty():
				out.append({"path": path, "field": name, "target": str(value)})
	return out


## What the match has of a node: {path, class ("" for scenery), fields, position, rotation, scale (in the world), body
## ({} for none: {type, mass, ..., locks, shapes})}; {} for a node the match hasn't. `lost`: what's wrong with a
## simulated script on a node that can't have one (lost_script). `pointed`: the nodes the match has as a field is set to
## them (_pointed_at); one that it has for nothing else, and that has no body, says so in `pointed`. A ray or a region with a
## script or a component of its own is one for their code too, which can have it with no name (`get_parent() as RayCast3D`)
static func describe(root: Node, node: Node, simulated: Dictionary, pointed := {}) -> Dictionary:
	var d := _describe(root, node, simulated, pointed)
	if not d.is_empty() and (node is RayCast3D or node is RayCast2D):
		d["ray"] = PurrLowerRay.describe(root, node)
		if pointed.get(node, "") == "":
			d.ray["asked"] = true
	var of_ground := PurrLowerObstacle.describe(node) if not d.is_empty() and (node != root or pointed.has(node)) else []
	if not of_ground.is_empty():
		d[of_ground[0]] = of_ground[1]
		if pointed.get(node, "") == "":
			of_ground[1]["asked"] = true
	if d.has("tilemap") and pointed.get(node, " ") == "" and not d.tilemap.collides:
		d.tilemap["asked"] = true
	if not d.is_empty() and pointed.get(node, " ") == "" and PurrLowerRay.kind_of(d) == "" and d.get("class", "") == "" and not d.has("components") and not d.has("spawner") \
			and d.get("body", {}).get("type", "") in ["", "Area"]:
		d["node"] = {"asked": true}
	if not d.is_empty() and d.get("class", "") != "":
		d["reach"] = PurrLowerNode.reached(root, node)
	if not d.is_empty():   # The root of the scene it was placed in, and whether it's one itself (PurrLowerScene.owner)
		d["owner"] = str(root.get_path_to(node.owner)) if node != root and node.owner != null else ""
		d["owns"] = node == root or node.scene_file_path != ""
	if not d.is_empty() and not no_script(node):
		d["off"] = PurrLowerOff.describe(root, node)
	var script := node.get_script() as Script
	if script == null or not no_script(node):
		return d
	var kind = simulated.get(script.resource_path)
	if typeof(kind) != TYPE_BOOL or not kind:
		return d
	if d.is_empty():   # A wheel under no car, a joint of nothing: Godot's own, but its script was to be the match's
		d = {"path": str(root.get_path_to(node)), "class": "", "fields": {}, "links": {}, "parent": "", "body": {}}
	d["lost"] = lost_script(node, d.path, PurrSchema.class_of(script))
	return d


## Whether the match has a node as part of its bodies, a joint or a car's wheel, with no entity for a script of its own
static func no_script(node: Node) -> bool:
	return node is Joint3D or node is Joint2D or node is VehicleWheel3D


## What the build says of a simulated script on such a node, in GDScript's games and in C#'s
static func lost_script(node: Node, path: String, cls: String) -> String:
	var wheel := node is VehicleWheel3D
	return "%s has the simulated script %s, and %s has none of its own in the match. %s" % ["The root" if path == "." else path, cls,
		"a car's wheel" if wheel else "a joint", "Put the code in its car's script, which reaches the wheel by a field of the type VehicleWheel3D, or in a SimulatedComponent under the wheel." \
			if wheel else "Put the code in the script of a body it joins."]


static func _describe(root: Node, node: Node, simulated: Dictionary, pointed: Dictionary) -> Dictionary:
	var own_script := node.get_script() as Script
	if own_script:
		var kind = simulated.get(own_script.resource_path)
		if (typeof(kind) == TYPE_STRING and (kind == "component" or kind == "system")) or is_component_script(own_script) or is_system_script(own_script):
			return {}
	if node is Node2D:
		var comps2 := _child_components(root, node, simulated) if not node is Joint2D else []
		var d2 := PurrBuild2D.describe(root, node as Node2D, simulated, pointed, not comps2.is_empty())
		if not d2.is_empty() and not d2.has("joint"):
			if not comps2.is_empty():
				d2["components"] = comps2
			var anim2 := PurrBuildAnimator.describe(node, str(root.get_path_to(node)))
			if not anim2.is_empty():
				d2["animator"] = anim2
			_on_rig_2d(root, node as Node2D, d2)
		return d2
	if not (node is Node3D):
		return {}
	if node is Joint3D:
		return _joint(root, node as Joint3D)
	if node is VehicleWheel3D:
		return _wheel(root, node as VehicleWheel3D, simulated)
	var script := own_script
	var cls := ""
	var fields := {}
	if script and simulated.has(script.resource_path):
		for p in script.get_script_property_list():
			if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
				fields[p.name] = node.get(p.name)
		cls = PurrSchema.class_of(script)
	var body := _body(node)
	var comps := _child_components(root, node, simulated)
	var spawner := PurrLowerSpawner.is_spawner(node)
	var bare: bool = cls == "" and comps.is_empty() and body.get("type", "") in ["", "Area"] and not spawner
	if bare and not pointed.has(node):
		return {}
	var carrier := PurrLowerCarried.above(root, node, simulated, body, pointed)
	var bone := PurrBuildAnimator.on_bone(root, node, root.get_node_or_null(carrier) if carrier != "" else null)
	if not bone.is_empty() and body.type == "Static":   # It moves, so what it touches is to feel it
		body.type = "Kinematic"
	var t := _world_of(root, node as Node3D)
	# A simulated node under another, itself not a body: its entity is the other's child, and moves with it (under a
	# body too, whose Transform follows the body: PurrLower._scene)
	var parent := above_in_match(root, node, simulated, pointed) if (cls != "" or spawner or pointed.has(node) or not comps.is_empty()) and body.is_empty() else ""
	# ...or it's on a bone the match plays, by a BoneAttachment3D: its entity is where the tick's pose has it
	var posed := PurrBuildAnimator.posed(root, node, parent) if body.is_empty() else {}
	if not posed.is_empty():
		parent = posed.above
	var d := {"path": str(root.get_path_to(node)), "class": cls, "fields": fields, "parent": parent, "position": t.origin,
		"rotation": t.basis.get_rotation_quaternion(), "scale": t.basis.get_scale(), "body": body, "links": links(root, fields)}
	if bare and body.is_empty():
		d["pointed"] = true
	if not body.is_empty():
		d["above"] = above_in_match(root, node, simulated, pointed)
	if carrier == "":
		d["apart"] = PurrLowerCarried.broken(root, node, parent)
	if body.is_empty():
		d["plain"] = PurrLowerPlain.describe(root, node, func(n: Node3D) -> Transform3D: return _world_of(root, n))
	if not comps.is_empty():
		d["components"] = comps
	if spawner:
		d["spawner"] = PurrLowerSpawner.describe(node, t, func(n: Node3D) -> Transform3D: return _world_of(root, n))
	if not bone.is_empty():
		d["bone"] = bone
	elif not posed.is_empty():
		d["posed"] = posed
	else:
		d["carried"] = carrier
	var anim3 := PurrBuildAnimator.describe(node, str(root.get_path_to(node)))
	if not anim3.is_empty():
		d["animator"] = anim3
	return d


## The path of what a node with no body is under in the match, whose place its own is from: the nearest node above it that
## can move there, a body or a node a field is set to among them; "" for none. Where Godot's own chain of places is broken
## between them, the nearest simulated node. Scenery that nothing moves is left out as the scene is settled
## (PurrLowerCarried.settle), by its `above`
static func above_in_match(root: Node, node: Node, simulated: Dictionary, pointed: Dictionary) -> String:
	var up := PurrLowerCarried.holder(root, node, simulated, pointed, false)
	var script := node.get_script() as Script
	return up if up != "" or pointed.has(node) and (script == null or not simulated.has(script.resource_path)) else simulated_above(root, node, simulated)


# A 2D node on a bone the match plays: a body goes with it, and moves; a simulated node's entity is where the tick's pose has it
static func _on_rig_2d(root: Node, node: Node2D, d: Dictionary) -> void:
	if d.body.is_empty():
		var posed := PurrBuildAnimator.posed(root, node, d.parent)
		if not posed.is_empty():
			d.parent = posed.above
			d["posed"] = posed
			d.erase("carried")
		return
	var bone := PurrBuildAnimator.on_bone(root, node, root.get_node_or_null(d.carried) if d.get("carried", "") != "" else null)
	if bone.is_empty():
		return
	d["bone"] = bone
	d.erase("carried")
	if d.body.type == "Static":   # It moves, so what it touches is to feel it
		d.body.type = "Kinematic"


## The path of the nearest simulated node above `node`, "" for none
static func simulated_above(root: Node, node: Node, simulated: Dictionary) -> String:
	var up := node.get_parent() if node != root else null
	while up != null:
		var s := up.get_script() as Script
		if (up is Node3D or up is Node2D) and s and typeof(simulated.get(s.resource_path)) == TYPE_BOOL and simulated.get(s.resource_path):
			return str(root.get_path_to(up))
		up = up.get_parent() if up != root else null
	return ""


# Direct child nodes whose script extends `SimulatedComponent`: attached to the parent entity, never entities of their own
static func _child_components(root: Node, node: Node, simulated: Dictionary) -> Array:
	var comps := []
	for child in node.get_children():
		var cscript := child.get_script() as Script
		if cscript == null:
			continue
		var ckind = simulated.get(cscript.resource_path)
		if not ((typeof(ckind) == TYPE_STRING and ckind == "component") or is_component_script(cscript)):
			continue
		var cfields := {}
		for p in cscript.get_script_property_list():
			if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
				cfields[p.name] = child.get(p.name)
		comps.append({"class": PurrSchema.class_of(cscript), "path": str(root.get_path_to(child)), "fields": cfields, "links": links(root, cfields),
			"reach": PurrLowerNode.reached(root, child)})
	return comps


## The nodes a script's slots hold in the Inspector: {field: the node's path from the root, or an array of them, where
## an empty slot is "" (the null entity, so the others keep their index)}. A SimulatedComponent child is named by its
## parent, whose entity it is on.
static func links(root: Node, fields: Dictionary) -> Dictionary:
	var out := {}
	for name in fields:
		var v = fields[name]
		if v is Node:
			out[name] = _link_path(root, v)
		elif v is Array and v.any(func(one): return one is Node):
			out[name] = v.map(func(one): return _link_path(root, one) if one is Node else "")
	return out


static func _link_path(root: Node, node: Node) -> String:
	var s := node.get_script() as Script
	if s != null and node != root and node.get_parent() != null and is_component_script(s):
		node = node.get_parent()
	return str(root.get_path_to(node))


## A Joint3D as the match has it: {path, joint: {kind, a, b (paths from the root, "" for the world), position, rotation
## (its frame in the world), collide, and its limits}}
static func _joint(root: Node, j: Joint3D) -> Dictionary:
	var t := _world_of(root, j)
	var d := {"kind": "", "a": _joint_end(root, j, j.node_a), "b": _joint_end(root, j, j.node_b),
		"position": t.origin, "rotation": t.basis.get_rotation_quaternion(), "collide": not j.exclude_nodes_from_collision}
	# A joint of one body, whichever slot it's in: GodotPhysics takes it for A, and Jolt has the world where the project says, at A
	# unless it does
	if (d.a == "") != (d.b == ""):
		var body: String = d.a + d.b
		var second := is_jolt() and int(ProjectSettings.get_setting("physics/jolt_physics_3d/joints/world_node", 0)) == 0
		d.a = "" if second else body
		d.b = body if second else ""
	if j is PinJoint3D:
		d.kind = "Pin"
	elif j is HingeJoint3D:
		var h := j as HingeJoint3D
		d.kind = "Hinge"
		d["limit"] = h.get_flag(HingeJoint3D.FLAG_USE_LIMIT)
		d["lower"] = h.get_param(HingeJoint3D.PARAM_LIMIT_LOWER)
		d["upper"] = h.get_param(HingeJoint3D.PARAM_LIMIT_UPPER)
		d["motor"] = h.get_flag(HingeJoint3D.FLAG_ENABLE_MOTOR)
		d["speed"] = h.get_param(HingeJoint3D.PARAM_MOTOR_TARGET_VELOCITY)
		d["torque"] = h.get_param(HingeJoint3D.PARAM_MOTOR_MAX_IMPULSE)
	elif j is SliderJoint3D:
		var s := j as SliderJoint3D
		d.kind = "Slider"
		d["lower"] = s.get_param(SliderJoint3D.PARAM_LINEAR_LIMIT_LOWER)
		d["upper"] = s.get_param(SliderJoint3D.PARAM_LINEAR_LIMIT_UPPER)
		d["turn_lower"] = s.get_param(SliderJoint3D.PARAM_ANGULAR_LIMIT_LOWER)
		d["turn_upper"] = s.get_param(SliderJoint3D.PARAM_ANGULAR_LIMIT_UPPER)
	elif j is ConeTwistJoint3D:
		var c := j as ConeTwistJoint3D
		d.kind = "ConeTwist"
		d["swing"] = c.get_param(ConeTwistJoint3D.PARAM_SWING_SPAN)
		d["twist"] = c.get_param(ConeTwistJoint3D.PARAM_TWIST_SPAN)
	elif j is Generic6DOFJoint3D:
		var g := j as Generic6DOFJoint3D
		d.kind = "Generic6DOF"
		# Each axis, x y z, of its frame: moving along it ("linear") and turning about it ("angular")
		for way in ["linear", "angular"]:
			var lin: bool = way == "linear"
			var axes := []
			for axis in 3:
				var flag := func(f: int) -> bool: return [g.get_flag_x, g.get_flag_y, g.get_flag_z][axis].call(f)
				var param := func(p: int) -> float: return [g.get_param_x, g.get_param_y, g.get_param_z][axis].call(p)
				# Godot 4.8's Drive, which Jolt alone has: the most that the spring and the motor each give, once it's set
				var most: Variant = g.get("%s_drive_%s/%s_limit" % [way, "xyz"[axis], "force" if lin else "torque"]) if is_jolt() else null
				axes.append({
					"limit": flag.call(Generic6DOFJoint3D.FLAG_ENABLE_LINEAR_LIMIT if lin else Generic6DOFJoint3D.FLAG_ENABLE_ANGULAR_LIMIT),
					"lower": param.call(Generic6DOFJoint3D.PARAM_LINEAR_LOWER_LIMIT if lin else Generic6DOFJoint3D.PARAM_ANGULAR_LOWER_LIMIT),
					"upper": param.call(Generic6DOFJoint3D.PARAM_LINEAR_UPPER_LIMIT if lin else Generic6DOFJoint3D.PARAM_ANGULAR_UPPER_LIMIT),
					"spring": flag.call(Generic6DOFJoint3D.FLAG_ENABLE_LINEAR_SPRING if lin else Generic6DOFJoint3D.FLAG_ENABLE_ANGULAR_SPRING),
					"stiffness": param.call(Generic6DOFJoint3D.PARAM_LINEAR_SPRING_STIFFNESS if lin else Generic6DOFJoint3D.PARAM_ANGULAR_SPRING_STIFFNESS),
					"damping": param.call(Generic6DOFJoint3D.PARAM_LINEAR_SPRING_DAMPING if lin else Generic6DOFJoint3D.PARAM_ANGULAR_SPRING_DAMPING),
					"rest": param.call(Generic6DOFJoint3D.PARAM_LINEAR_SPRING_EQUILIBRIUM_POINT if lin else Generic6DOFJoint3D.PARAM_ANGULAR_SPRING_EQUILIBRIUM_POINT),
					"motor": flag.call(Generic6DOFJoint3D.FLAG_ENABLE_LINEAR_MOTOR if lin else Generic6DOFJoint3D.FLAG_ENABLE_MOTOR),
					"speed": param.call(Generic6DOFJoint3D.PARAM_LINEAR_MOTOR_TARGET_VELOCITY if lin else Generic6DOFJoint3D.PARAM_ANGULAR_MOTOR_TARGET_VELOCITY),
					"force": param.call(Generic6DOFJoint3D.PARAM_LINEAR_MOTOR_FORCE_LIMIT if lin else Generic6DOFJoint3D.PARAM_ANGULAR_MOTOR_FORCE_LIMIT),
					"most": most if most != null and most < 3.4e38 else -1.0})
			d[way] = axes
	else:
		d.kind = j.get_class()
	var break_force := 0.0
	var break_torque := 0.0
	var fixed := false
	if j.get("break_force") != null:
		break_force = maxf(break_force, float(j.get("break_force")))
	if j.get("break_torque") != null:
		break_torque = maxf(break_torque, float(j.get("break_torque")))
	if j.get("fixed") != null and bool(j.get("fixed")):
		fixed = true
	if j.has_meta("purr_break_force"):
		break_force = maxf(break_force, float(j.get_meta("purr_break_force")))
	if j.has_meta("purr_break_torque"):
		break_torque = maxf(break_torque, float(j.get_meta("purr_break_torque")))
	if j.has_meta("purr_fixed") and bool(j.get_meta("purr_fixed")):
		fixed = true
	for child in j.get_children():
		if child.get("break_force") != null:
			break_force = maxf(break_force, float(child.get("break_force")))
		if child.get("break_torque") != null:
			break_torque = maxf(break_torque, float(child.get("break_torque")))
		if child.get("fixed") != null and bool(child.get("fixed")):
			fixed = true
	if fixed:
		d.kind = "Weld"
	if break_force > 0.0:
		d["break_force"] = break_force
	if break_torque > 0.0:
		d["break_torque"] = break_torque
	return {"path": str(root.get_path_to(j)), "class": "", "joint": d}


## A VehicleWheel3D as the match has it: {path, wheel: {car (its VehicleBody3D's path), unique (`%Name` finds it), at and
## turn (where it hangs from and how, on the car), across (the car's scale), mask (what the car's Collision Mask is), and
## its settings by Godot's names}}. {} for one that isn't right under a VehicleBody3D, which Godot says of it itself
static func _wheel(root: Node, wheel: VehicleWheel3D, simulated: Dictionary) -> Dictionary:
	var car := wheel.get_parent() as VehicleBody3D if wheel != root else null
	if car == null:
		return {}
	var t := _world_of(root, wheel)
	var across := _world_of(root, car).basis.get_scale()
	var w := {"car": str(root.get_path_to(car)), "unique": wheel.unique_name_in_owner, "at": wheel.position * across,
		"turn": PurrRunner.wheel_frame(wheel.transform.basis).get_rotation_quaternion(), "across": across, "mask": car.collision_mask}
	for names: Dictionary in [PurrLowerVehicle.SETTINGS, PurrLowerVehicle.TAKES, PurrLowerVehicle.SAID]:
		for name: String in names:
			w[name] = wheel.get(name)
	var d := {"path": str(root.get_path_to(wheel)), "class": "", "fields": {}, "links": {}, "parent": "", "body": {}, "wheel": w,
		"position": t.origin, "rotation": t.basis.get_rotation_quaternion(), "scale": Vector3.ONE}
	var comps := _child_components(root, wheel, simulated)
	if not comps.is_empty():
		d["components"] = comps
	return d


static func _joint_end(root: Node, j: Joint3D, path: NodePath) -> String:
	if path.is_empty():
		return ""
	var n := j.get_node_or_null(path)
	return str(root.get_path_to(n)) if n else "?" + str(path)


static func _world_of(root: Node, node: Node3D) -> Transform3D:
	var t := node.transform
	while node != root and not node.top_level and node.get_parent() is Node3D:   # (Top Level: its own is the world's already)
		node = node.get_parent()
		t = node.transform * t
	return t


## Godot's 3D gravity, in meters a second squared, its way (Project Settings > Physics > 3D)
static func gravity_3d() -> Vector3:
	return (ProjectSettings.get_setting("physics/3d/default_gravity_vector", Vector3.DOWN) as Vector3) * \
		float(ProjectSettings.get_setting("physics/3d/default_gravity", 9.8))


static func is_jolt() -> bool:
	return str(ProjectSettings.get_setting("physics/3d/physics_engine", "")).containsn("jolt")


## How slow a 3D body is that may fall asleep, in meters a second, where the project doesn't leave that as Godot has it; -1 where it
## does, and 0 where it lets none sleep. One going straight sleeps in Jolt at up to twice the project's speed: Jolt asks whether it
## stayed in a ball that has that speed for its radius
static func sleep_speed_3d() -> float:
	if is_jolt() and not ProjectSettings.get_setting("physics/jolt_physics_3d/simulation/allow_sleep", true):
		return 0.0
	var name := "physics/jolt_physics_3d/simulation/sleep_velocity_threshold" if is_jolt() else "physics/3d/sleep_threshold_linear"
	var speed := float(ProjectSettings.get_setting(name, -1.0))
	return speed * (2.0 if is_jolt() else 1.0) if speed >= 0.0 and not is_equal_approx(speed, float(ProjectSettings.property_get_revert(name))) else -1.0


## How fast two 3D bodies meet that bounce, in meters a second: Box3D's own, which is Jolt's too, unless the project says another
static func bounce_speed_3d() -> float:
	return float(ProjectSettings.get_setting("physics/jolt_physics_3d/simulation/bounce_velocity_threshold", 1.0)) if is_jolt() else 1.0


## How fast the project lets a 3D body spin, in radians a second (Project Settings > Physics > Jolt Physics 3D > Limits), or
## -1 with GodotPhysics, which has no limit
static func top_spin_3d() -> float:
	return maxf(float(ProjectSettings.get_setting("physics/jolt_physics_3d/limits/max_angular_velocity", deg_to_rad(2700.0))), 0.0) if is_jolt() else -1.0


## A RigidBody2D's or RigidBody3D's damping, linear and angular, as Godot's: the project's default and the body's
## together (Combine, the first mode), or the body's alone (Replace). `kind` is "2d" or "3d"; `angular` is Godot's own
## first angular default for it.
static func dampings(body: Node, kind: String, angular: float) -> Array[float]:
	var out: Array[float] = [body.linear_damp, body.angular_damp]
	if body.linear_damp_mode == RigidBody3D.DAMP_MODE_COMBINE:
		out[0] += float(ProjectSettings.get_setting("physics/%s/default_linear_damp" % kind, 0.1))
	if body.angular_damp_mode == RigidBody3D.DAMP_MODE_COMBINE:
		out[1] += float(ProjectSettings.get_setting("physics/%s/default_angular_damp" % kind, angular))
	return out


# A physics node as Box3D's body: its kind, its settings, its CollisionShape3D and CollisionPolygon3D children's shapes
static func _body(node: Node) -> Dictionary:
	var b := {}
	if node is RigidBody3D:
		var r := node as RigidBody3D
		var damp := dampings(r, "3d", 0.1)
		b = {"type": "Dynamic", "mass": r.mass, "gravity_scale": r.gravity_scale, "linear_damp": damp[0],
			"angular_damp": damp[1], "velocity": r.linear_velocity, "spin": r.angular_velocity, "can_sleep": r.can_sleep,
			"sleep_speed": sleep_speed_3d(), "sleeping": r.sleeping, "continuous": r.continuous_cd, "inertia": r.inertia.length(),
			"pushed": r.constant_force != Vector3.ZERO or r.constant_torque != Vector3.ZERO}
		if r.center_of_mass_mode == RigidBody3D.CENTER_OF_MASS_MODE_CUSTOM:
			b["center"] = r.center_of_mass
		if r.freeze:
			b.type = "Static" if r.freeze_mode == RigidBody3D.FREEZE_MODE_STATIC else "Kinematic"
		if r is VehicleBody3D:
			var car := r as VehicleBody3D
			b["vehicle"] = {"engine_force": car.engine_force, "steering": car.steering, "brake": car.brake}
		var locks := []
		if r.lock_rotation or r.axis_lock_angular_x:
			locks.append("lockRotationX")
		if r.lock_rotation or r.axis_lock_angular_y:
			locks.append("lockRotationY")
		if r.lock_rotation or r.axis_lock_angular_z:
			locks.append("lockRotationZ")
		if r.axis_lock_linear_x:
			locks.append("lockPositionX")
		if r.axis_lock_linear_y:
			locks.append("lockPositionY")
		if r.axis_lock_linear_z:
			locks.append("lockPositionZ")
		b["locks"] = locks
	elif node is CharacterBody3D:
		var cb := node as CharacterBody3D
		b = {
			"type": "Character",
			# Whether its script is a SimulatedCharacterBody3D, whose code moves it (its `rewind` is on no other CharacterBody3D)
			"moved": (node.get("rewind") != null or node.get("Rewind") != null) and (node.get_script() as Script).get_instance_base_type() == &"CharacterBody3D",
			"character": {
				"velocity": cb.velocity,
				"up": cb.up_direction.normalized() if cb.up_direction.length_squared() > 0.0 else Vector3.UP,
				"floor_max_angle": cb.floor_max_angle,
				"snap": cb.floor_snap_length,
				"margin": cb.safe_margin,
				"slides": maxi(cb.max_slides, 1),
				"stop_on_slope": cb.floor_stop_on_slope,
				"floating": cb.motion_mode == CharacterBody3D.MOTION_MODE_FLOATING,
				"wall_min_slide": cb.wall_min_slide_angle,
				"on_leave": cb.platform_on_leave,
			}
		}
	elif node is AnimatableBody3D:
		b = {"type": "Kinematic", "synced": (node as AnimatableBody3D).sync_to_physics, "belt": PurrLowerBelt.of(node)}
	elif node is StaticBody3D:
		b = {"type": "Static", "belt": PurrLowerBelt.of(node)}
	elif node is Area3D:
		b = {"type": "Area", "deaf": not (node as Area3D).monitoring}
	else:
		return PurrBuildFloors.body(node)
	var co := node as CollisionObject3D
	b["native_class"] = node.get_class()
	b["layer"] = co.collision_layer
	b["mask"] = co.collision_mask
	if node.get("rewind") == true or node.get("Rewind") == true:   # null on a body without the property, which bool() can't take
		b["rewind"] = true
	var material: PhysicsMaterial = node.get("physics_material_override") if "physics_material_override" in node else null
	var shapes := []
	var shapes_off := []   # those disabled in the scene, which only code that names one can turn on (PurrLowerShape.link)
	for child in node.get_children():
		if child is CollisionPolygon3D:
			for s in PurrBuildFloors.polygon(child):
				PurrBuildFloors.rubs(s, material)
				shapes.append(s)
		var c := child as CollisionShape3D
		if c == null or c.shape == null:
			continue
		# Its scale and turn as its basis has them, which go together where it's mirrored (its Scale in the Inspector may not)
		var s := {"offset": c.position, "rotation": c.basis.get_rotation_quaternion(), "scale": c.basis.get_scale(), "node": str(c.name),
			"unique": c.unique_name_in_owner, "at": shapes.size() + shapes_off.size(), "sized": PurrLowerShape.sized(c, c.shape)}
		s.merge(PurrBuildFloors.shape(c.shape))
		if s.kind == "Unsupported":
			s["path"] = str(c.name)
		PurrBuildFloors.rubs(s, material)
		(shapes_off if c.disabled else shapes).append(s)
	b["shapes"] = shapes
	b["shapes_off"] = shapes_off
	return b
