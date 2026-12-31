## The match's network on Godot's own UDP (PacketPeerUDP), supplied to the embed (purr/embed.h, "The match's network
## from the other program"): Open listens on a port, Join reaches "<address>:<port>", and each frame the datagrams
## cross as batches. PurrRunner drives it: before_frame, then the embed's frame, then after_frame.
class_name PurrUdpNetwork
extends RefCounted

const IDLE := 0
const HOST := 1
const JOIN := 2
const DEFAULT_PORT := 7777
const DATAGRAM := 1200          # what one datagram carries at the most: Purr's own MTU
const FAILED := 4               # purr_disconnect_reason's PURR_DISCONNECT_FAILED

## Where a match this machine opens listens, and where a join's socket is bound: "*" every address (what others on
## the network reach), "127.0.0.1" this machine alone (tests; no firewall asks)
var bind_address := "*"
## The game a match this machine hosts is announced as, to finders on the LAN (PurrLanFinder): "" announces nothing
var game := ""

var _serial := -1
var _room := ""
var _announced_at := -1
var _ask := IDLE
var _socket: PacketPeerUDP
var _peers := {}        # hosting: "<ip>:<port>" -> the peer's number
var _addresses := {}    # hosting: the peer's number -> [ip, port]
var _next_peer := 1


## What arrived since the last frame, handed to the match before it runs
func before_frame(sim: Object) -> void:
	if _socket == null:
		return
	var batch := PackedByteArray()
	while _socket.get_available_packet_count() > 0:
		var data := _socket.get_packet()
		var peer := 0
		if _ask == HOST:
			var ip := _socket.get_packet_ip()
			var port := _socket.get_packet_port()
			var key := "%s:%d" % [ip, port]
			if not _peers.has(key):
				_peers[key] = _next_peer
				_addresses[_next_peer] = [ip, port]
				_next_peer += 1
				sim.network_peer(_serial, _peers[key], true)
			peer = _peers[key]
		_append(batch, peer, data)
	if not batch.is_empty():
		sim.network_in(_serial, batch)


## What the frame wrote, sent; then what the match asks of the network now
func after_frame(sim: Object) -> void:
	flush(sim)
	if _ask == HOST and _socket != null and game != "" and (_announced_at < 0 or Time.get_ticks_msec() - _announced_at >= PurrLanFinder.EVERY_MS):
		_announce()
	var n: Dictionary = sim.network_of()
	if n.get("serial", -1) != _serial:
		_start(sim, n)


## What was written since, sent: by the frame, or packets the game sent after it
func flush(sim: Object) -> void:
	var out: PackedByteArray = sim.network_out()
	var i := 0
	while _socket != null and i + 8 <= out.size():
		var peer := out.decode_u32(i)
		var size := out.decode_u32(i + 4)
		var data := out.slice(i + 8, i + 8 + size)
		if _ask == HOST and _addresses.has(peer):
			_socket.set_dest_address(_addresses[peer][0], _addresses[peer][1])
			_socket.put_packet(data)
		elif _ask == JOIN:
			_socket.put_packet(data)
		i += 8 + ((size + 3) & ~3)


func close() -> void:
	if _socket:
		_socket.close()
	_socket = null
	_peers.clear()
	_addresses.clear()
	_next_peer = 1
	_room = ""
	_announced_at = -1


# The room, said to the LAN's finders: broadcast, or to this machine alone when the match listens only here
func _announce() -> void:
	_announced_at = Time.get_ticks_msec()
	var alone := bind_address.begins_with("127.")
	_socket.set_broadcast_enabled(not alone)
	_socket.set_dest_address("127.0.0.1" if alone else "255.255.255.255", PurrLanFinder.PORT)
	_socket.put_packet(PurrLanFinder.announcement(game, _room))


func _start(sim: Object, n: Dictionary) -> void:
	close()
	_serial = n.serial
	_ask = n.ask
	if _ask == HOST:
		var port: int = n.port if n.port > 0 else DEFAULT_PORT
		_socket = PacketPeerUDP.new()
		var err := _socket.bind(port, bind_address)
		if err != OK:
			_socket = null
			sim.network_failed(_serial, FAILED, "Godot can't listen on UDP port %d at %s (%s). Open on another port." % [port, bind_address, error_string(err)])
			return
		_room = "%s:%d" % [_shown_address(), port]
		sim.network_address(_serial, _room)
	elif _ask == JOIN:
		var text: String = n.text
		var host := text
		var port := DEFAULT_PORT
		var colon := text.rfind(":")
		if colon > 0 and text.substr(colon + 1).is_valid_int():
			host = text.substr(0, colon)
			port = text.substr(colon + 1).to_int()
		var ip := host if host.is_valid_ip_address() else IP.resolve_hostname(host, IP.TYPE_IPV4)
		if ip == "" or port <= 0 or port > 65535:
			sim.network_failed(_serial, FAILED, "Can't join \"%s\". Use <address>:<port> from the host's Session.room, e.g. 127.0.0.1:7777." % text)
			return
		_socket = PacketPeerUDP.new()
		var err := _socket.bind(0, bind_address)
		if err == OK:
			err = _socket.set_dest_address(ip, port)
		if err != OK:
			_socket = null
			sim.network_failed(_serial, FAILED, "Godot can't open a UDP socket to reach %s:%d (%s)." % [ip, port, error_string(err)])
			return
		sim.network_peer(_serial, 0, true)   # UDP has no handshake: datagrams go to the host from now on


# What others join by: the address listened on, or where it's every address, this machine's first on a network
func _shown_address() -> String:
	if bind_address != "*" and bind_address != "":
		return bind_address
	for a in IP.get_local_addresses():
		if a.is_valid_ip_address() and a.count(".") == 3 and not a.begins_with("127.") and not a.begins_with("169.254."):
			return a
	return "127.0.0.1"


static func _append(batch: PackedByteArray, peer: int, data: PackedByteArray) -> void:
	var head := PackedByteArray()
	head.resize(8)
	head.encode_u32(0, peer)
	head.encode_u32(4, data.size())
	batch.append_array(head)
	batch.append_array(data)
	batch.resize(batch.size() + (((data.size() + 3) & ~3) - data.size()))
