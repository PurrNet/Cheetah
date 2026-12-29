## Godot's own errors, heard as they are said: its words for a script it can't read, and the addon's scripts' own.
## Godot 4.5 and later say them to a Logger; before that nothing is heard, and who asks goes by what came back.
@tool
extends RefCounted

const SCRIPT_ERROR := 2   # Logger.ERROR_TYPE_SCRIPT

static var _source: GDScript


## Calls `on` with each script error (file, line, what was said) until `stop` is given what this returns
static func start(on: Callable) -> Object:
	if not ClassDB.class_exists("Logger"):
		return null
	if _source == null:   # (made as it runs, as Godot 4.4 has no Logger for a file to extend)
		_source = GDScript.new()
		_source.source_code = "extends Logger\nvar on: Callable\nfunc _log_error(_f: String, file: String, line: int, code: String, rationale: String, _n: bool, type: int, _t: Array[ScriptBacktrace]) -> void:\n\tif type == %d and OS.get_thread_caller_id() == OS.get_main_thread_id():\n\t\ton.call(file, line, rationale if rationale != \"\" else code)\n" % SCRIPT_ERROR
		if _source.reload() != OK:
			return null
	var heard: Object = _source.new()
	heard.set("on", on)
	OS.call("add_logger", heard)
	return heard


static func stop(heard: Object) -> void:
	if heard != null:
		OS.call("remove_logger", heard)
		heard.set("on", Callable())
