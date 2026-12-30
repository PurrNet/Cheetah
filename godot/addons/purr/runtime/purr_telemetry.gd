## Anonymous usage counts, as Unity's addon sends them (docs/pages/telemetry.md says what, and how to turn it off): one as
## a project is opened in the editor (plugin.gd), and one as this machine opens a room or is in a match with others
## (purr_runner.gd).
@tool
extends RefCounted

## Project Settings > Cheetah > Privacy > Send Telemetry, which an exported game carries
const SETTING := "cheetah/privacy/send_telemetry"
const ADDON := "res://addons/purr/plugin.cfg"   # An export has it too (purr_export.gd)
const INSTALLATION := "user://purrnet_installation"
const SECONDS := 10.0

# A test's own. No Callable: Godot 4.7 crashes as it ends where a static variable holds one
static var endpoint := "https://purrnet.dev/api/telemetry/event"
static var tested := false       # Sends with no window and on CI too
static var kept: Array = []      # What a test that keeps them would have sent
static var keeps := false


## Whether a process may send at all, whatever the project says
static func may_send(headless: bool, web: bool, ci: String) -> bool:
	return not headless and not web and ci.to_lower() != "true"


static func on() -> bool:
	return (bool(ProjectSettings.get_setting(SETTING, true))
		and (tested or may_send(DisplayServer.get_name() == "headless", OS.has_feature("web"), OS.get_environment("CI"))))


static func started(under: Node) -> void:
	_say(under, "cheetah_project_start", {"os": ("%s %s" % [OS.get_name(), OS.get_version()]).strip_edges()})


static func connection(under: Node, transport: String, players: int) -> void:
	_say(under, "cheetah_connection", {"transport": transport, "player_count": players})


## What carries a match, or "" for one with no room and nobody else in it, which isn't counted
static func transport_of(godot_network: bool, consensus: int, server: bool, players: int, room: String) -> String:
	if players < 1:
		return ""   # One just left, whose room is told as gone
	if consensus == 2:
		return "Consensus"
	if server and players < 2 and room == "":
		return ""
	if godot_network:
		return "Godot"
	# A dedicated server's match has its address and number for a code ("play.example.com:5001/1")
	return "PurrLay" if room != "" and not "/" in room else "Direct"


static func _say(under: Node, type: String, metadata: Dictionary) -> void:
	if not on():
		return
	metadata["cheetah_version"] = _version()
	metadata["godot_version"] = Engine.get_version_info().string
	var event := {"installation_id": _installation(), "event_type": type,
		"source": "editor" if OS.has_feature("editor") else "build", "metadata": metadata}
	if keeps:
		kept.append(event)
	else:
		_post(under, event)


static func _version() -> String:
	var config := ConfigFile.new()
	return str(config.get_value("plugin", "version", "")) if config.load(ADDON) == OK else ""


static func _installation() -> String:
	var id := FileAccess.get_file_as_string(INSTALLATION).strip_edges() if FileAccess.file_exists(INSTALLATION) else ""
	if id != "":
		return id
	var bytes := Crypto.new().generate_random_bytes(16)
	bytes[6] = bytes[6] & 0x0f | 0x40
	bytes[8] = bytes[8] & 0x3f | 0x80
	var hex := bytes.hex_encode()
	id = "-".join([hex.substr(0, 8), hex.substr(8, 4), hex.substr(12, 4), hex.substr(16, 4), hex.substr(20)])
	var file := FileAccess.open(INSTALLATION, FileAccess.WRITE)
	if file:
		file.store_string(id)
	return id


# The game never hears of it failing
static func _post(under: Node, event: Dictionary) -> void:
	var request := HTTPRequest.new()
	request.timeout = SECONDS
	request.process_mode = Node.PROCESS_MODE_ALWAYS   # In a paused game too
	under.add_child(request)
	request.request_completed.connect(func(_result: int, _code: int, _headers: PackedStringArray, _body: PackedByteArray) -> void: request.queue_free())
	if request.request(endpoint, ["Content-Type: application/json"], HTTPClient.METHOD_POST, JSON.stringify(event)) != OK:
		request.queue_free()
