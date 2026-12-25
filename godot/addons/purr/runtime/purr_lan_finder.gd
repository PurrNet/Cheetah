## Hosts on the LAN, found: a match opened on Godot's UDP says its room once a second to PORT (PurrUdpNetwork's
## announce, broadcast, or to 127.0.0.1 when it listens there alone), and this hears them. PurrRunner drives it
## (`Purr.find_hosts()`), and says what it heard (`host_found`, `host_gone`).
class_name PurrLanFinder
extends RefCounted

const PORT := 7779
const MAGIC := "purr-lan"
const EVERY_MS := 1000          # how often a host says its room
const GONE_MS := 3500           # a host not heard for this long is gone

## The rooms heard, each "<address>:<port>", with when it was last heard (Time.get_ticks_msec)
var hosts := {}

var _socket: PacketPeerUDP
var _game := ""


## Listens on PORT at the address: "" when it does, otherwise why not
func start(address: String, game: String) -> String:
	stop()
	_game = game
	_socket = PacketPeerUDP.new()
	var err := _socket.bind(PORT, address)
	if err != OK:
		_socket = null
		return "Purr: can't listen for hosts on UDP port %d at %s (%s). Close the program using that port, or join by the host's address." % [PORT, address, error_string(err)]
	return ""


func stop() -> void:
	if _socket:
		_socket.close()
	_socket = null
	hosts.clear()


func listening() -> bool:
	return _socket != null


## What was heard since the last call: [found rooms, gone rooms]
func poll() -> Array:
	var found: Array[String] = []
	var gone: Array[String] = []
	if _socket == null:
		return [found, gone]
	var now := Time.get_ticks_msec()
	while _socket.get_available_packet_count() > 0:
		var said = JSON.parse_string(_socket.get_packet().get_string_from_utf8())
		if typeof(said) != TYPE_DICTIONARY or said.get("purr", "") != MAGIC or said.get("game", "") != _game:
			continue   # another game's, or not a host's
		var room := str(said.get("room", ""))
		if room == "":
			continue
		if not hosts.has(room):
			found.append(room)
		hosts[room] = now
	for room in hosts.keys():
		if now - hosts[room] > GONE_MS:
			hosts.erase(room)
			gone.append(room)
	return [found, gone]


## What a host says, to the finders
static func announcement(game: String, room: String) -> PackedByteArray:
	return JSON.stringify({"purr": MAGIC, "game": game, "room": room}).to_utf8_buffer()
