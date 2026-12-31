## Project Settings > Cheetah > Testing: the games that start a match by themselves as they start, with no menu and no room
## code. Those that meet do in a test room, whose code is worked out from the project and this computer. Anywhere the flags
## don't name, no match starts until the game calls Session. PurrRunner asks.
class_name PurrStarts
extends RefCounted

const SERVER_SETTING := "cheetah/testing/start_server_flags"
const CLIENT_SETTING := "cheetah/testing/start_client_flags"
const HINT := "Editor,Client Build,Server Build"
enum { EDITOR = 1, CLIENT_BUILD = 2, SERVER_BUILD = 4 }
## Where nothing is saved, as the Unity addon's: the editor's games run the match and play in it, exported ones join it,
## and an exported server runs it with no player of its own
const SERVER_DEFAULT := EDITOR | SERVER_BUILD
const CLIENT_DEFAULT := EDITOR | CLIENT_BUILD
## Where a Dedicated Server game joins its server by itself, and the port the editor runs one on
const ADDRESS_SETTING := "cheetah/testing/server_address"
const PORT_SETTING := "cheetah/testing/server_port"
const ADDRESS_DEFAULT := "127.0.0.1"
const PORT_DEFAULT := 7777
## No match, one of this machine's own, the test room's host, its server with no player here, in the test room, on the
## dedicated server, or running that server on this computer and on it or not
enum Start { NONE, ALONE, HOST, SERVE, JOIN, CONNECT, SERVER_PLAYED, SERVER }

const _LETTERS := "23456789ABCDEFGHJKLMNPQRSTUVWXYZ"   # PURR_ROOM_CODE_LETTERS
static var _asked := false
static var _hosting: TCPServer   # held while this game hosts, so that the next one on this computer joins it
## A Consensus test room is of the games that run at once. The editor's Stop ends them with no word to their room, which
## keeps their players until it misses them, so the next Play needs another room. The first game picks the room and says
## which in ROOM_FILE, with a port that answers while it runs: a word a stopped one left isn't taken for a room to join
const ROOM_FILE := "user://purr_test_room"
static var _picked := ""        # what sets this game's test room apart from the ones before, "" for none
static var _alive: TCPServer
static var _looks := 0          # when keep() looks next


## What this game does as it starts, once: a match opened later is what the game's own code asks
static func ask(arguments: PackedStringArray, mode: PurrRunner.HostingMode) -> Start:
	if _asked:
		return Start.NONE
	_asked = true
	for word in ["--start", "--host", "--join", "--connect"]:
		if word in arguments:
			return Start.NONE   # The arguments say which
	var here := _flag()
	var serves := (int(ProjectSettings.get_setting(SERVER_SETTING, SERVER_DEFAULT)) & here) != 0
	var plays := (int(ProjectSettings.get_setting(CLIENT_SETTING, CLIENT_DEFAULT)) & here) != 0
	if not serves and not plays:
		return Start.NONE
	match mode:
		PurrRunner.HostingMode.SINGLE_PLAYER:
			return Start.ALONE
		PurrRunner.HostingMode.CONSENSUS:
			_meet()
			return Start.HOST   # No player hosts: whoever is first makes the room, and to open it is to join it
		PurrRunner.HostingMode.DEDICATED_SERVER:
			if serves and here == EDITOR:
				return Start.SERVER_PLAYED if plays else Start.SERVER
			if serves and here == SERVER_BUILD:
				push_error("Purr: this exported server runs no match, because Hosting Mode is Dedicated Server and that server is a program of its own, without Godot. Build it with Project > Tools > Cheetah: Build Dedicated Server.... To run matches in an exported server instead, set Project Settings > Cheetah > Hosting Mode to Player Hosted.")
				return Start.NONE
			return Start.CONNECT if plays else Start.NONE
	if serves and _first_here():
		return Start.HOST if plays else Start.SERVE
	if plays:
		return Start.JOIN
	push_warning("Purr: another game on this computer already runs this project's match, so this one starts none. To have it join that match, tick it in Project Settings > Cheetah > Testing > Start Client Flags too.")
	return Start.NONE


## Whether the editor's Play runs a Dedicated Server game's server on this computer, which it builds first (plugin.gd)
static func runs_server(mode: PurrRunner.HostingMode) -> bool:
	return (mode == PurrRunner.HostingMode.DEDICATED_SERVER
			and (int(ProjectSettings.get_setting(SERVER_SETTING, SERVER_DEFAULT)) & EDITOR) != 0)


## The dedicated server a game joins by itself
static func server_address() -> String:
	var address := str(ProjectSettings.get_setting(ADDRESS_SETTING, ADDRESS_DEFAULT)).strip_edges()
	return address if address != "" else ADDRESS_DEFAULT


static func server_port() -> int:
	return int(ProjectSettings.get_setting(PORT_SETTING, PORT_DEFAULT))


# The flag that names this game, 0 for a script's run: a test opens what it asks for
static func _flag() -> int:
	if OS.has_feature("editor"):
		var args := OS.get_cmdline_args()
		return 0 if args.has("--script") or args.has("-s") else EDITOR
	return SERVER_BUILD if OS.has_feature("dedicated_server") or DisplayServer.get_name() == "headless" else CLIENT_BUILD


# Whether no other game of this project hosts on this computer, whose place is then this one's until it leaves
static func _first_here() -> bool:
	if OS.has_feature("web"):
		return true
	_hosting = TCPServer.new()
	if _hosting.listen(port(), "127.0.0.1") == OK:
		return true
	_hosting = null
	return not _answers(port())   # Else the system keeps the port from everyone


# Whether a game on this computer listens at `at`
static func _answers(at: int) -> bool:
	var other := StreamPeerTCP.new()
	if other.connect_to_host("127.0.0.1", at) != OK:
		return false
	for i in 20:
		other.poll()
		if other.get_status() != StreamPeerTCP.STATUS_CONNECTING:
			break
		OS.delay_msec(10)
	return other.get_status() == StreamPeerTCP.STATUS_CONNECTED


# The test room of the games that run now, or a new one where this is the first
static func _meet() -> void:
	if OS.has_feature("web") or OS.has_feature("mobile"):
		return
	for i in 20:   # The first may not have said its room yet
		if _first_here():
			if _hosting != null:
				_picked = Crypto.new().generate_random_bytes(8).hex_encode()
				_tell()
			return
		var said := FileAccess.get_file_as_string(ROOM_FILE).split(" ") if FileAccess.file_exists(ROOM_FILE) else PackedStringArray()
		if said.size() == 2 and _answers(said[0].to_int()):
			_picked = said[1]
			return
		OS.delay_msec(10)


# Says the test room to the games that start after this one
static func _tell() -> void:
	_alive = TCPServer.new()
	if _alive.listen(0, "127.0.0.1") != OK:
		return
	var file := FileAccess.open(ROOM_FILE, FileAccess.WRITE)
	if file != null:
		file.store_string("%d %s" % [_alive.get_local_port(), _picked])


## Each frame: once the game that picked the test room is gone, one of those still in it says it to the next
static func keep() -> void:
	if _picked == "" or _hosting != null or Time.get_ticks_msec() < _looks:
		return
	_looks = Time.get_ticks_msec() + 1000
	var place := TCPServer.new()
	if place.listen(port(), "127.0.0.1") == OK:
		_hosting = place
		_tell()


## This game hosts no more, or left the test room
static func left() -> void:
	_hosting = null
	_alive = null
	_picked = ""


## The test room's code
static func room() -> String:
	var bytes := _of() if _picked == "" else (_of().hex_encode() + _picked).sha256_buffer()
	var code := ""
	for i in 6:
		code += _LETTERS[bytes[i] & 31]
	return code


## The port that games of this project meet at on this computer
static func port() -> int:
	return 20000 + _of().decode_u16(8) % 10000


static func _of() -> PackedByteArray:
	return ("%s\n%s" % [ProjectSettings.get_setting("application/config/name", ""), _device()]).sha256_buffer()


# This computer. A phone and a page make one up and keep it: an app that reads its device's own ID has to tell the stores
static func _device() -> String:
	if not OS.has_feature("web") and not OS.has_feature("mobile"):
		return OS.get_unique_id()
	const KEPT := "user://purr_device"
	if not FileAccess.file_exists(KEPT):
		var file := FileAccess.open(KEPT, FileAccess.WRITE)
		if file == null:
			return ""
		file.store_string(Crypto.new().generate_random_bytes(16).hex_encode())
		file.close()
	return FileAccess.get_file_as_string(KEPT)
