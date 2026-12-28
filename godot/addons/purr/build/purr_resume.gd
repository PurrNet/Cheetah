## Project Settings > Cheetah > Debug > Resume Match: the next Play goes on with the match from where the last was
## stopped, with the code as it is now. Off unless turned on, and the editor's Play alone: no export has it.
##
## The editor's Stop ends the game at once, with no time to save, so the game itself keeps its match in .godot/purr/resume
## once a second. Each Play leaves a word there first (before_play), which the first game it starts takes: the option is
## on, and what this build's scenes have. A saved match whose scenes had something else, or that others could have joined,
## isn't gone on with, and the editor tells why.
@tool
extends Node

const SETTING := "cheetah/debug/resume_match"
const NAME := "purr_resume"   # What its message to the editor goes under ("purr_resume:told")
const FOLDER := "res://.godot/purr/resume"
const ASKED := FOLDER + "/asked"
const SAVED := FOLDER + "/match"
const SAVING := FOLDER + "/saving"
const SECONDS := 1.0
const OTHERS := "other players could join the match. Set Hosting Mode to Single Player to resume it"

var _runner: PurrRunner
var _built := ""     # What this build's scenes have, as the Play began
var _scene := ""     # ...and the scene it began in
var _began := false  # This Play has had a match, which went on from the saved one or didn't
var _since := 0.0
var _last := []      # The tick saved last, or why there was nothing to save


## The editor's, before a Play whose game is built
static func before_play() -> void:
	if not bool(ProjectSettings.get_setting(SETTING, false)):
		forget()
		return
	DirAccess.make_dir_recursive_absolute(FOLDER)
	var f := FileAccess.open(ASKED, FileAccess.WRITE)
	if f != null:
		f.store_string(_placed())


## The next Play starts from the beginning
static func forget() -> void:
	for file: String in [ASKED, SAVED, SAVING]:
		if FileAccess.file_exists(file):
			DirAccess.remove_absolute(file)


## The game's, as its match opens: nothing where the option is off, or another game of the same Play has it
static func begin(runner: PurrRunner) -> void:
	var taken := "%s-%d" % [ASKED, OS.get_process_id()]
	if not FileAccess.file_exists(ASKED) or DirAccess.rename_absolute(ASKED, taken) != OK:
		return
	var resume: Node = new()
	resume._built = FileAccess.get_file_as_string(taken)
	DirAccess.remove_absolute(taken)
	resume._runner = runner
	runner.add_child(resume)


# What the build put in the match of the scenes, in a few bytes: the blocks of the generated source that place a scene's
# nodes, with every value set there. A value of zero is as good as none, so a field added to a script changes nothing
static func _placed() -> String:
	var zeros := RegEx.create_from_string("(, )?\\b\\w+ = (0|0\\.0|false|float[234]\\(0\\.0(, 0\\.0)*\\)|quaternion\\(0\\.0, 0\\.0, 0\\.0, 1\\.0\\))(?=[, ])")
	var game := FileAccess.get_file_as_string(PurrBuild.SOURCE.path_join("game.purr"))
	var text := PackedStringArray()
	var scenes := PurrBuild.SOURCE.path_join("scene.purr")
	if FileAccess.file_exists(scenes):   # C#'s: what the scenes place is a file of its own, and the scenes code spawns are lines of the game's
		for line in game.split("\n"):
			if line.contains(PurrBuildCSharp.SCENE_MARK):
				text.append(line)
		game = FileAccess.get_file_as_string(scenes)
	for block in game.split("\n}"):
		if block.contains("GodotSource { node = ") or block.contains("GodotScene { scene = "):
			text.append(block.substr(block.rfind("\n{")))
	return zeros.sub("\n".join(text), "", true).replace("{ , ", "{ ").sha256_text()


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	process_priority = -1   # Before the runner's frame: a match goes on before its first tick


func _exit_tree() -> void:
	if _began:
		_save()


func _process(delta: float) -> void:
	if _scene == "":
		var scene := get_tree().current_scene
		if scene == null:
			return
		_scene = scene.scene_file_path if scene.scene_file_path != "" else "a scene with no file"
	if _runner.simulation == null or not _runner.simulation.is_running():
		return
	if not _began:
		if _none(_runner.simulation.status()):
			return   # A menu: the saved match waits for this Play's first
		_began = true
		_go_on()
	_since += delta / maxf(Engine.time_scale, 0.001)
	if _since >= SECONDS:
		_since = 0.0
		_save()


static func _none(status: Dictionary) -> bool:
	return int(status.get("state", 0)) == 0   # purr_session_state's none


# Why the match here isn't one to go on with later, "" where it is
func _why_not() -> String:
	var status: Dictionary = _runner.simulation.status()
	if _none(status):
		return "no match was running when Play stopped"
	if bool(status.get("open", false)) or int(status.get("consensus", 0)) != 0:
		return OTHERS
	return "" if bool(status.get("server", false)) else "another computer ran the match"


func _go_on() -> void:
	var file := SAVED if FileAccess.file_exists(SAVED) else SAVING   # (Ended between the two)
	var f := FileAccess.open(file, FileAccess.READ) if FileAccess.file_exists(file) else null
	if f == null:
		return   # The first Play with it on, or one the match was discarded for
	var saved: Dictionary = f.get_var()
	f.close()
	var why: String = saved.get("why", "")
	if why == "":
		why = _why_not()
	if why == "" and saved.scene != _scene:
		why = "it was saved in %s, and this is %s" % [saved.scene, _scene]
	if why == "" and saved.built != _built:
		why = "a scene, or a value saved in one, has changed"
	if why == "" and not _runner.simulation.load_checkpoint(saved.world):
		why = _runner.simulation.last_error().trim_prefix("Purr: ").trim_suffix(".")
	if why == "":
		var lost: String = _runner.simulation.checkpoint_lost()
		_tell("The match goes on from where Play was stopped" + (", without what your changed code couldn't keep: " + lost if lost != "" else ""))
		return
	for old: String in [SAVED, SAVING]:
		if FileAccess.file_exists(old):
			DirAccess.remove_absolute(old)
	_tell("The match started from the beginning: " + why)


func _tell(what: String) -> void:
	EngineDebugger.send_message(NAME + ":told", [what + "."])


func _save() -> void:
	if _runner.simulation == null or not _runner.simulation.is_running():
		return
	var why := _why_not()
	var now := [why, _runner.simulation.status().get("verified_tick", 0) if why == "" else 0]
	if now == _last:
		return   # Paused, or still nothing to save
	_last = now
	var kept := {"why": why, "scene": _scene, "built": _built}
	if why == "":
		kept.world = _runner.simulation.save_checkpoint()
		if kept.world.is_empty():
			kept.why = _runner.simulation.last_error().trim_prefix("Purr: ").trim_suffix(".")
	# Written beside the last, so a Play stopped meanwhile leaves one of the two whole
	var f := FileAccess.open(SAVING, FileAccess.WRITE)
	if f == null:
		return
	f.store_var(kept)
	f.close()
	DirAccess.rename_absolute(SAVING, SAVED)
