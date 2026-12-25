## The project's authenticator beside a dedicated server, which has no Godot in it: what the server starts
## (`godot --headless --path <its folder> --script` this file), with the project's autoloads and no scene. A proof a
## line on its input, an answer a line on its output (platform/src/authenticator.h), until its input ends.
## build/purr_server_auth.gd puts it there.
class_name PurrAuthenticatorServer
extends SceneTree

var _authenticator: MatchAuthenticator
var _reading := Thread.new()
var _lock := Mutex.new()
var _lines := PackedStringArray()
var _over := false
var _frames := 0


func _initialize() -> void:
	Engine.max_fps = 120   # It waits for lines: this is how soon one is seen
	var path := PurrAuthentication.named()
	var why := PurrAuthentication.problem(path) if path != "" else "Purr: this project has no authenticator. Build the server again."
	if why != "":
		printerr(why)
		quit(2)
		return
	_authenticator = load(path).new()
	_reading.start(_read)


# A byte at a time, which waits for no more than there is on any system: read_string_from_stdin leaves out the line's end
func _read() -> void:
	var line := PackedByteArray()
	while true:
		var byte := OS.read_buffer_from_stdin(1)
		if byte.is_empty():
			break
		if byte[0] != 10:
			line.append(byte[0])
			continue
		_lock.lock()
		_lines.append(line.get_string_from_ascii().trim_suffix("\r"))   # "check 1 " has an empty proof
		_lock.unlock()
		line.clear()
	_lock.lock()
	_over = true
	_lock.unlock()


func _process(_delta: float) -> bool:
	_frames += 1
	if _frames == 2:   # The first is the last where the project's own code quit as it was made, a key it needs missing
		print("purr-auth ready")
	_lock.lock()
	var lines := _lines
	var over := _over
	_lines = PackedStringArray()
	_lock.unlock()
	for line in lines:
		var parts := line.split(" ")
		if parts.size() == 3 and parts[0] == "check":
			_check(parts[1], Marshalls.base64_to_raw(parts[2]) if parts[2] != "" else PackedByteArray())
	return over


func _finalize() -> void:
	if not _reading.is_started():
		return
	_lock.lock()
	var over := _over
	_lock.unlock()
	# Quit by the project's own code: the thread waits on a line that may never come. The server starts it again
	if not over:
		OS.kill(OS.get_process_id())
	_reading.wait_to_finish()


func _check(id: String, proof: PackedByteArray) -> void:
	var result: AuthenticationResult = await _authenticator.validate_client_payload(proof.get_string_from_utf8())
	if result == null or result._broke:
		print("purr-auth fail %s " % id)
		return
	var said := result.account if result.accepted else result.message
	print("purr-auth %s %s %s" % ["accept" if result.accepted else "deny", id, Marshalls.utf8_to_base64(said)])
