## What this process says to shared_play.mjs and what it is told, a file each way beside the project
extends RefCounted

var _path: String
var _next := 0


func _init(who: String) -> void:
	_path = OS.get_environment("TEST_PLAY") + "." + who


func order() -> Dictionary:
	if not FileAccess.file_exists(_path + ".do"):
		return {}
	var text := FileAccess.get_file_as_string(_path + ".do")
	if text.is_empty():   # Windows may hold a file just renamed for a moment: the next frame reads it
		return {}
	var said: Variant = JSON.parse_string(text)
	DirAccess.remove_absolute(_path + ".do")
	_next = 0
	return said


func say(what: Dictionary) -> void:
	if Time.get_ticks_msec() < _next:
		return
	_next = Time.get_ticks_msec() + 50
	var f := FileAccess.open(_path + ".tmp", FileAccess.WRITE)
	if f == null:
		return
	f.store_string(JSON.stringify(what))
	f.close()
	DirAccess.rename_absolute(_path + ".tmp", _path)
