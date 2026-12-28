@tool
class_name PurrToolchain
extends RefCounted

## The addon's own purr: the one its release names (addons/purr/purr.json, written by tools/release.mjs), fetched once
## a machine, without asking, into the folder every engine's package keeps its own in. The extension fetches it, as
## Unreal's plugin does (platform/editor/get_purr.h). Play waits for it, with no error.

const RELEASE := "res://addons/purr/purr.json"
const PLUGIN := "res://addons/purr/plugin.cfg"
const Program := preload("res://addons/purr/build/purr_program.gd")
const NO_EXTENSION := "purr, which builds the game, can't be downloaded: the Cheetah extension isn't loaded, or is an older one than the addon. " \
	+ "Restart the editor. If it says this again, install the addon again (res://addons/purr)."

## get_purr.h's: the release names no purr (a checkout's), or none for this system, ...
enum Phase { NONE, MISSING, IDLE, FETCHING, READY, FAILED }

## The addon's, read from its files once: `var own: PurrToolchain = PurrToolchain.the()`. Kept by the main loop and
## untyped here: a static var holding it, or a cast to this class in its own script, would tie the script to itself and
## leak both at exit
static func the() -> Variant:
	var loop := Engine.get_main_loop()
	if loop.has_meta(&"_purr_toolchain"):
		return loop.get_meta(&"_purr_toolchain")
	var made := new()
	var config := ConfigFile.new()
	var version := ""
	if config.load(PLUGIN) == OK:
		version = str(config.get_value("plugin", "version", ""))
	made.configure(FileAccess.get_file_as_string(RELEASE) if FileAccess.file_exists(RELEASE) else "", version)
	loop.set_meta(&"_purr_toolchain", made)
	return made


var version := ""
var phase: Phase:
	get: return _read()[0]

var _release := ""
var _wait_ms := 0
var _native: Object   # A PurrSimulation with no game
var _old := false     # The extension that's loaded can't fetch: the addon was updated under it
var _began := false
var _others := {}     # What `other` said of each file as it was


## `release`: the text of purr.json; `plugin_version`: the addon's; `wait_ms`: a test's first wait before asking again
func configure(release: String, plugin_version: String, wait_ms := 0) -> void:
	version = plugin_version
	_release = release
	_wait_ms = wait_ms
	_began = false
	if _native:
		_native._get_open(_release, version, _wait_ms)


## Begins the fetch where it isn't there and none is going on (a fetch that failed is made again)
func begin() -> void:
	_began = true
	if _opened():
		_native._get_begin()


## Ends the fetch (the editor closes, the plugin is turned off): what came stays, and the next goes on from there
func stop() -> void:
	if _native:
		_native._get_stop()


## What to do, where this system has no purr (MISSING) or the last fetch failed (FAILED); "" else
func words() -> String:
	return _read()[3]


## How far the fetch is, 0 to 1
func progress() -> float:
	var is_now := _read()
	return float(is_now[1]) / maxf(is_now[2], 1.0)


## The folder it's fetched into, and the purr in it; "" where the release names none
func folder() -> String:
	return _native._get_places()[0] if _opened() else ""


func command() -> String:
	return _native._get_places()[1] if _opened() else ""


## What's wrong with a purr the developer named, by `variable` of the environment or (for "") Purr Path: it isn't there (a
## bare name is the PATH's to have), or isn't of the addon's version, which `purr --for` says. "" where it is one, and for
## any there is in a checkout. Asked once of a file as it is.
func other(purr: String, variable: String) -> String:
	var known := phase # Opens the extension
	if _native == null:
		return ""
	if not FileAccess.file_exists(purr):
		return "" if purr.get_base_dir() == "" else _native._get_absent(variable, purr)
	if known == Phase.NONE:
		return ""
	var stamp := "%s|%s|%d" % [variable, purr, FileAccess.get_modified_time(purr)]
	if not _others.has(stamp):
		var ran := Program.run(purr, ["--for", version], false)
		# One that can't be started (-1) is the build's to say
		_others[stamp] = "" if ran.code in [0, -1] else _native._get_other(variable, purr, ran.output)
	return _others[stamp]


# Whether the extension is there. On a project's first open it's loaded after the addon's scripts, so it's looked for again.
func _opened() -> bool:
	if _native == null and not _old and ClassDB.class_exists(&"PurrSimulation"):
		var made: Object = ClassDB.instantiate(&"PurrSimulation")
		_old = not made.has_method(&"_get_open")
		if _old:
			made.free()
		else:
			_native = made
			_native._get_open(_release, version, _wait_ms)
	return _native != null


func _read() -> Array:
	if _opened():
		return _native._get_read()
	var read: Variant = JSON.parse_string(_release) if _release.strip_edges() != "" else {}
	if typeof(read) == TYPE_DICTIONARY and read.get("archives", []).is_empty():
		return [Phase.NONE, 0, 0, ""]
	return [Phase.FAILED, 0, 0, NO_EXTENSION] if _began else [Phase.IDLE, 0, 0, ""]


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and _native:
		_native.free()
