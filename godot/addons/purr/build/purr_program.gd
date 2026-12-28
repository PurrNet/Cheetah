## A program the addon starts: purr, the .NET that runs purr-cs, a game's dedicated server. Every one goes through here.
## On Windows the extension starts it, in the project's folder (godot/extension/program.h). Godot's own OS.execute and
## OS.execute_with_pipe start it in whichever folder the process is in, which DirAccess changes for a moment with each
## folder it opens on any thread: a program could then run in one of the game's folders, or not start at all.
@tool
extends RefCounted

var why := ""   # Why it couldn't start, as the system says it: "" where it did, and where Godot doesn't tell

var _native: Object   # A PurrSimulation with no game
var _pipe := {}
var _killed := false   # Godot says an error where it's asked of one that was


## Runs it and waits: {code, output, why}. `code` is -1 where it couldn't start, `output` what it printed, with what it
## said as errors unless `errors` is false. No Godot scene or editor call: safe on a worker thread.
static func run(exe: String, args: PackedStringArray, errors := true) -> Dictionary:
	var native := _starter()
	if native != null:
		var ran: Array = native._program_run(exe, args, _folder(), errors)
		native.free()
		return {"code": ran[0], "output": ran[1], "why": ran[2]}
	if OS.get_name() != "Windows" and _for_a_shell(exe + "".join(args)):
		return _run_apart(exe, args, errors)
	var lines := []
	var code := OS.execute(exe, args, lines, errors)
	return {"code": code, "output": "".join(lines), "why": ""}


# Up to 4.7 Godot runs a program through `sh` on Linux and macOS with each word in double quotes, where these still mean
# something: a project in a folder named My$Game would be looked for in another. A program with pipes has no `sh`.
static func _for_a_shell(words: String) -> bool:
	return "$" in words or "`" in words or "\"" in words or "\\" in words


static func _run_apart(exe: String, args: PackedStringArray, errors: bool) -> Dictionary:
	var program := new()
	if not program.start(exe, args):
		return {"code": -1, "output": "", "why": program.why}
	var said := Thread.new()   # Read as it runs: either would fill its pipe unread
	said.start(program.read_all.bind(true))
	var output: String = program.read_all()
	var wrong: String = said.wait_to_finish()
	return {"code": program.code(), "output": output + (wrong if errors else ""), "why": ""}


## Starts it, to be written to and read as it runs. False where it can't: `why` has the reason, where there's one.
func start(exe: String, args: PackedStringArray) -> bool:
	_native = _starter()
	if _native == null:
		_pipe = OS.execute_with_pipe(exe, args)
		return not _pipe.is_empty()
	why = _native._program_start(exe, args, _folder())
	return why == ""


## Waits for something it prints, or says as an error: nothing once it ended. Each may have a thread of its own to wait on
func read(errors := false) -> PackedByteArray:
	if _native != null:
		return _native._program_read(errors)
	return (_pipe.stderr if errors else _pipe.stdio).get_buffer(65536)


## All it prints from here on, or says as errors, to its end
func read_all(errors := false) -> String:
	var bytes := PackedByteArray()
	while true:
		var part := read(errors)
		if part.is_empty():
			return bytes.get_string_from_utf8()
		bytes.append_array(part)
	return ""


func write(text: String) -> void:
	if _native != null:
		_native._program_write(text.to_utf8_buffer())
		return
	_pipe.stdio.store_buffer(text.to_utf8_buffer())
	_pipe.stdio.flush()


func running() -> bool:
	return _native._program_running() if _native != null else not _killed and OS.is_process_running(_pipe.pid)


## What it ended with. Waits for that.
func code() -> int:
	if _native != null:
		return _native._program_code()
	if _killed:
		return 1
	while OS.is_process_running(_pipe.pid):
		OS.delay_msec(5)
	return OS.get_process_exit_code(_pipe.pid)


func kill() -> void:
	if _native != null:
		_native._program_kill()
	else:
		OS.kill(_pipe.pid)
		_killed = true


func _notification(what: int) -> void:
	if what == NOTIFICATION_PREDELETE and _native != null:
		_native.free()


# What starts it, or null where Godot does: on every other system, and where the extension that's loaded is an older one
# than the addon
static func _starter() -> Object:
	if OS.get_name() != "Windows" or not ClassDB.class_exists(&"PurrSimulation") or not ClassDB.class_has_method(&"PurrSimulation", &"_program_run"):
		return null
	return ClassDB.instantiate(&"PurrSimulation")


static func _folder() -> String:
	return ProjectSettings.globalize_path("res://")
