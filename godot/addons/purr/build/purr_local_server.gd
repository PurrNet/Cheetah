## The dedicated server of a game whose Hosting Mode is Dedicated Server, on this computer, for Play: where Project Settings >
## Cheetah > Testing > Start Server Flags name the editor. It's the program Cheetah: Build Dedicated Server makes, of the
## game as Play has it, so what's played here is what the deployed server runs. The editor builds it before Play and as a
## script is saved meanwhile (plugin.gd); the game runs it, joins it, and ends it. No export has it.
extends Node

const FOLDER := "res://.godot/purr-server"
const BUILT := FOLDER + "/built"     # The last build: the game it's of, then its program by its path in FOLDER
const GOES := FOLDER + "/running"    # The server ends once this file is gone, whatever ended the game (--parent)
const ENDS_WITHIN := 1000            # Milliseconds it has to say goodbye to its players
const LISTENS := "purr: dedicated server listening"
const Program := preload("res://addons/purr/build/purr_program.gd")


## Where the next build goes: a program that runs can't be written over on Windows, so each has a folder of its own, and
## those that nothing runs any more are removed.
static func next() -> String:
	var folder := ProjectSettings.globalize_path(FOLDER)
	DirAccess.make_dir_recursive_absolute(folder)
	var last := 0
	for had in DirAccess.get_directories_at(folder):
		last = maxi(last, int(had))
	var kept := _program().get_base_dir()
	for had in DirAccess.get_directories_at(folder):
		if had != kept:
			_remove(folder.path_join(had))
	var here := folder.path_join(str(last + 1))
	DirAccess.make_dir_recursive_absolute(here)
	return here.path_join("server")


## The program at `next()` is whole
static func made(program: String) -> void:
	var file := FileAccess.open(BUILT, FileAccess.WRITE)
	file.store_string(_game() + "\n" + program.get_base_dir().get_file().path_join("server" + (".exe" if OS.get_name() == "Windows" else "")))
	file.close()


## Whether the last build is of the game as Play has it now
static func is_current() -> bool:
	return _built()[0] == _game() and FileAccess.file_exists(FOLDER.path_join(_program()))


## Whether the last build has the game's check of who joins beside it, which the server asks
static func has_check() -> bool:
	return FileAccess.file_exists(FOLDER.path_join(_program().get_basename() + ".authenticator"))


static func _built() -> PackedStringArray:
	var said := (FileAccess.get_file_as_string(BUILT) if FileAccess.file_exists(BUILT) else "").split("\n")
	return said if said.size() == 2 else PackedStringArray(["", ""])


static func _program() -> String:
	return _built()[1]


# Which game Play has: its library is another file after each build that changed it, game-<n> with the greatest n
static func _game() -> String:
	var newest := ""
	for file in DirAccess.get_files_at(PurrRunner.DEFAULT_FOLDER):   # (int() takes the "-" of "game-6.dll" for a minus)
		if file.begins_with("game-") and file.get_extension() in ["dll", "so", "dylib"] and int(file.trim_prefix("game-")) > int(newest.trim_prefix("game-")):
			newest = file
	return FileAccess.get_sha256(PurrRunner.DEFAULT_FOLDER.path_join(newest)) if newest != "" else ""


static func _remove(folder: String) -> void:
	for file in DirAccess.get_files_at(folder):
		DirAccess.remove_absolute(folder.path_join(file))
	for inner in DirAccess.get_directories_at(folder):
		_remove(folder.path_join(inner))
	DirAccess.remove_absolute(folder)


var _runner: PurrRunner
var _joins := false      # This game plays on the server too
var _again := false      # The game changed as it played: the server of its new build starts once it's there
var _look_at := 0
var _server: Program   # null: none runs
var _reader: Thread
var _lock := Mutex.new()
var _heard := PackedStringArray()
var _last := PackedStringArray()   # Its last few lines, for why it ended
var _connecting := false


func follow(runner: PurrRunner, joins: bool) -> void:
	_runner = runner
	_joins = joins
	name = "PurrLocalServer"
	runner.logged.connect(func(kind: int, _text: String) -> void:
		if kind == PurrRunner.Log.RELOADED or kind == PurrRunner.Log.STARTED_OVER:
			_changed())
	runner.add_child(self)
	_start()


func _start() -> void:
	var port := PurrStarts.server_port()
	# Another game of this project that Play started at the same moment, or a server the developer runs
	if not PurrStarts._first_here() or _taken(port):
		print("Purr: a server already runs on port %d of this computer, so this game uses that one." % port)
		_connect()
		return
	if not is_current():
		push_error("Purr: the dedicated server didn't start: it isn't built for this game. Press Play in the editor, which builds it, or run your own (Project > Tools > Cheetah: Build Dedicated Server...) before this game starts.")
		return
	var program := ProjectSettings.globalize_path(FOLDER.path_join(_program()))
	var goes := FileAccess.open(GOES, FileAccess.WRITE)
	if goes == null:
		push_error("Purr: the dedicated server didn't start: can't write %s (%s)." % [GOES, error_string(FileAccess.get_open_error())])
		return
	goes.close()
	var args := PackedStringArray(["--one-match", "--udp-only", "--while", ProjectSettings.globalize_path(GOES),
			"--parent", str(OS.get_process_id()), "--port", str(port)])
	if PurrStarts.server_address() in [PurrStarts.ADDRESS_DEFAULT, "localhost"]:
		args.append("--local")
	if _runner.tick_rate > 0:
		args.append_array(["--tick-rate", str(_runner.tick_rate)])
	if not has_check():
		args.append("--anonymous")
	_last.clear()
	_connecting = _joins
	var hidden := OS.get_environment("PURR_HIDDEN")   # A test's, which a server takes for a run with an end
	OS.unset_environment("PURR_HIDDEN")
	_server = Program.new()
	var started := _server.start(program, args)
	if hidden != "":
		OS.set_environment("PURR_HIDDEN", hidden)
	if not started:
		push_error("Purr: the dedicated server didn't start: %s can't be run%s." % [program, " (%s)" % _server.why if _server.why != "" else ""])
		_server = null
		return
	_reader = Thread.new()
	_reader.start(_read.bind(_server))


# On a thread of its own: a read waits for something to be said
func _read(server: Program) -> void:
	var errors := Thread.new()
	errors.start(_read_all.bind(server, true))
	_read_all(server, false)
	errors.wait_to_finish()


func _read_all(server: Program, errors: bool) -> void:
	var had := PackedByteArray()
	while true:
		var bytes := server.read(errors)
		if bytes.is_empty():
			return   # It ended
		had.append_array(bytes)
		var end := had.rfind(0x0a)
		if end < 0:
			continue
		var lines := had.slice(0, end).get_string_from_utf8().split("\n", false)
		had = had.slice(end + 1)
		_lock.lock()
		for line in lines:
			_heard.append(line.strip_edges(false))
		_lock.unlock()


func _process(_delta: float) -> void:
	if _again:
		if Time.get_ticks_msec() >= _look_at:
			_look_at = Time.get_ticks_msec() + 250
			if is_current():
				_again = false
				_start()
		return
	if _server == null:
		return
	var ended := not _reader.is_alive()
	_lock.lock()
	var lines := _heard
	_heard = PackedStringArray()
	_lock.unlock()
	for line in lines:
		if line.begins_with(LISTENS):
			if _connecting:
				_connecting = false
				_connect()
			continue
		_last.append(line)
		if _last.size() > 5:
			_last.remove_at(0)
		if not ended:
			print("Server: " + line)
	if ended:
		_reader.wait_to_finish()
		_server = null
		push_error("Purr: the dedicated server stopped: %s" % ("\n".join(_last) if not _last.is_empty() else "it gave no reason."))


# The game's own code may have gone into another match meanwhile
func _connect() -> void:
	if _joins and int(_runner.status.get("state", 0)) == 0:
		_runner.request(PurrRunner.Request.CONNECT, PurrStarts.server_address(), PurrStarts.server_port())


# Scripts changed while it plays: this game has the new build, and a server of the last one isn't its any more
func _changed() -> void:
	if _server == null:
		return   # Another game's, or the developer's own
	_runner.request(PurrRunner.Request.LEAVE)
	_stop()
	_again = true
	print("Purr: the game changed, so its dedicated server is built again and the match starts over.")


func _stop() -> void:
	if _server == null:
		return
	DirAccess.remove_absolute(ProjectSettings.globalize_path(GOES))
	var end := Time.get_ticks_msec() + ENDS_WITHIN
	while _server.running() and Time.get_ticks_msec() < end:
		OS.delay_msec(5)
	if _server.running():
		_server.kill()
	_reader.wait_to_finish()
	_server = null
	_heard.clear()


# Whether something on this computer has the UDP port
static func _taken(port: int) -> bool:
	for address in ["*", "127.0.0.1"]:
		var socket := PacketPeerUDP.new()
		if socket.bind(port, address) != OK:
			return true
		socket.close()
	return false


func _exit_tree() -> void:
	_stop()
