# The packets one player's machine sends others' outside the match (Session.send_packet, Session.subscribe). A class's name
# and its fields make its type (purr_embed_packet_type), so two add-ons' never meet, and neither do two versions of one. The
# runner has one of these. C#'s packets go through it too (PurrGodotPackets.cs), as a machine hears one list of types.
# purr_packet_fields.gd makes them bytes. The runner frees it: counted, C#'s hold on it would keep it until C# is torn
# down as the game quits, which is after GDScript was.
extends Object

const MOST_TYPES := 32   # PURR_PACKET_TYPES
const SAID_MS := 5000   # As the embed says its own (packet_refused): code that sends each frame would fill the log
const EVERYONE := &"everyone"

const Fields = preload("res://addons/purr/runtime/purr_packet_fields.gd")

var _runner: Node
var _run := 0       # Another number for each game the program runs, 0 while none does
var _runs := 0
var _kinds := {}    # Each class of packet sent or heard so far, by its script
var _hears := {}    # What this machine hears: each _Kind by its type's number, null for one of C#'s
var _changed := false   # ...and that it's to be told again
var _out := Fields._Out.new()
var _in := Fields._In.new()
var _csharp := Callable()   # C#'s, which takes what came for it each frame
var _csharp_types := PackedInt32Array()
var _afters: Array[Callable] = []
var _refused := ""          # Why the last thing C# asked wasn't done


func _init(runner: Node) -> void:
	_runner = runner
	_out.runner = runner
	_in.runner = runner


## The game runs from now on, or no longer does
func begin() -> void:
	_runs += 1
	_run = _runs
	_changed = true


func end() -> void:
	_run = 0
	_hears = {}
	_csharp_types = PackedInt32Array()


func subscribe(type: Script, handler: Callable) -> void:
	if not _on_main("subscribe"):
		return
	var kind := _kind(type, null)
	if kind == null:
		push_error("Purr: Session.subscribe hears a packet by its class, a script that extends MatchPacket: `Session.subscribe(VoiceFrame, _heard)`.")
		return
	if kind.error != "":
		push_error("Purr: " + kind.error)
		return
	if not handler.is_valid():
		push_error("Purr: Session.subscribe can't call %s, so it hears no %s. Give it a function that takes who sent the packet and the packet: `func _heard(sender: int, packet: %s) -> void:`." % [handler, kind.name, kind.said_name()])
		return
	if handler in kind.handlers:
		push_error("Purr: Session.subscribe already calls %s for each %s. Call Session.unsubscribe first, or subscribe once, like in _ready." % [handler, kind.name])
		return
	kind.handlers = kind.handlers.duplicate()   # Another array, so one being gone through stays as it was
	kind.handlers.append(handler)
	_changed = true


func unsubscribe(type: Script, handler: Callable) -> void:
	if not _on_main("unsubscribe"):
		return
	var kind: _Kind = _kinds.get(type)
	if kind == null or not (handler in kind.handlers):
		push_error("Purr: Session.unsubscribe: %s wasn't subscribed to %s. Give it the class and the function Session.subscribe had." % [handler, kind.name if kind else "that class"])
		return
	kind.handlers = kind.handlers.filter(func(one: Callable) -> bool: return one != handler)
	_changed = true


func send(packet: MatchPacket, to: Variant) -> bool:
	if not _on_main("send_packet"):
		return false
	if packet == null:
		push_error("Purr: Session.send_packet was given null instead of a packet.")
		return false
	var kind := _kind(packet.get_script(), packet)
	if kind.error != "":
		if kind.may_say(&"error"):
			push_error("Purr: " + kind.error)
		return false
	var players := PackedInt32Array()
	var everyone: bool = (to is StringName or to is String) and to == EVERYONE
	if to is int:
		if to <= 0:
			kind.refused(&"nobody", "Session.send_packet: the player is nobody (%d), so %s wasn't sent. Give one of Session.players, or leave the player out to send it to everyone else." % [to, kind.name])
			return false
		players.append(to)
	elif to is Array:
		for player: Variant in to:
			if not (player is int):
				kind.refused(&"players", "Session.send_packet: %s is no player's number, so %s wasn't sent. Give an array of players from Session.players." % [player, kind.name], true)
				return false
			players.append(player)
	elif to is PackedInt32Array or to is PackedInt64Array:
		for player: int in to:
			players.append(player)
	elif not everyone:
		kind.refused(&"players", "Session.send_packet: %s was sent to %s, which is no player. Give one of Session.players, an array of them, or nothing for everyone else." % [kind.name, "null" if to == null else type_string(typeof(to))], true)
		return false
	if run() == 0:
		kind.refused(&"no_match", "Session.send_packet: this machine is in no match, so %s wasn't sent. Send it after Session.connected." % kind.name)
		return false
	if not _numbered(kind):
		return false
	_out.start()
	kind.of.write_fields(_out, packet)
	if _out.wrong != "":
		kind.refused(&"value", "Session.send_packet: %s %s, so it wasn't sent." % [kind.name, _out.wrong])
		return false
	_runner._flush_soon()
	return _runner.simulation.send_packet(kind.type, everyone, players, _out.stream.data_array)


## Once a frame, after what became of the session was told: hands each packet that came to who hears it. A handler may
## subscribe, send, or end the game
func frame() -> void:
	var now := run()
	if now == 0:
		return
	if _changed:
		_tell()
	var csharp := []
	while not _hears.is_empty() and run() == now:
		var next: Array = _runner.simulation.packet_next()
		if next.is_empty():
			break
		if not _hears.has(next[1]):
			continue
		var kind: _Kind = _hears[next[1]]
		if kind == null:
			csharp.append_array(next)
			continue
		_in.start(next[2])
		var packet: Object = kind.of.made()
		kind.of.read_fields(_in, packet)
		if not _in.whole():
			continue   # Only a changed game sends one that isn't
		for handler in kind.handlers:
			if handler.is_valid():
				handler.call(next[0], packet)
			else:   # What had it was freed
				kind.handlers = kind.handlers.filter(func(one: Callable) -> bool: return one != handler)
				_changed = true
	if _csharp.is_valid() and run() == now:
		_csharp.call(csharp)
	var afters := _afters
	_afters = []
	for what in afters:
		if what.is_valid():
			what.call()


## Calls `what` once every packet of this frame was heard, from what hears one
func after(what: Callable) -> void:
	_afters.append(what)


## The game that runs, 0 while none does (a page's hasn't loaded yet)
func run() -> int:
	return _run if _runner.simulation != null and _runner.schema != null else 0


# C#'s (PurrGodotPackets.cs) ----------------------------------------------------------------------------------------------

func csharp_hears_with(frame_: Callable) -> void:
	_csharp = frame_


func csharp_type(name: String, shape: String) -> int:
	var type: int = _runner.simulation.packet_type(name, shape)
	_refused = "" if type != 0 else _why()
	return type


func csharp_hears(types: PackedInt32Array) -> bool:
	_csharp_types = types
	return _tell()


func csharp_send(type: int, everyone: bool, players: PackedInt32Array, bytes: PackedByteArray) -> bool:
	_runner._flush_soon()
	return _runner.simulation.send_packet(type, everyone, players, bytes)


func refused() -> String:
	return _refused


# What this machine hears -------------------------------------------------------------------------------------------------

func _tell() -> bool:
	_changed = false
	_hears = {}
	for type in _csharp_types:
		_hears[type & 0xffffffff] = null
	for kind: _Kind in _kinds.values():
		if kind.handlers.is_empty() or not _numbered(kind):
			continue
		if _hears.size() == MOST_TYPES:
			push_error("Purr: this machine hears %d types of packets at most, so it doesn't hear %s. Unsubscribe from another first, or make several one class with a field that says which it is." % [MOST_TYPES, kind.name])
			continue
		_hears[kind.type] = kind
	var ok: bool = _runner.simulation.hear_packets(PackedInt32Array(_hears.keys()))
	_refused = "" if ok else _why()
	if not ok:
		push_error("Purr: this machine hears no packets: " + _refused)
	return ok


func _why() -> String:
	return str(_runner.simulation.last_error()).trim_prefix("Purr: ")


# Whether the running game has a number for the type
func _numbered(kind: _Kind) -> bool:
	if kind.run != _run:
		kind.run = _run
		kind.type = _runner.simulation.packet_type(kind.name, kind.of.shape)
		if kind.type == 0:
			push_error("Purr: packets of the class %s can't be sent or heard: %s" % [kind.name, _why()])
	return kind.type != 0


static func _on_main(member: String) -> bool:
	if OS.get_thread_caller_id() == OS.get_main_thread_id():
		return true
	push_error("Purr: Session.%s must be called on the main thread. Keep what another thread made, like a microphone's sound, and send it in the next _process, or use `Session.%s.call_deferred(...)`." % [member, member])
	return false


# Classes ----------------------------------------------------------------------------------------------------------------

# One class of packet: null for a script that is none. `packet`: one of it, where there is one
func _kind(script: Script, packet: MatchPacket) -> _Kind:
	if _kinds.has(script):
		return _kinds[script]
	var base := script
	while base != null and base != MatchPacket:
		base = base.get_base_script()
	if base == null or script == MatchPacket and packet == null:
		return null
	var kind := _Kind.new()
	kind.source = script
	var made := Fields._Record.new()
	kind.error = made.of(script, packet)
	kind.name = made.name
	kind.of = made
	if kind.error == "":
		var making := {script: made}
		kind.error = Fields._Kinds.fields_of(made, making, kind.name)
	if kind.error != "":
		kind.error = "packets of the class %s can't be sent or heard: %s" % [kind.name, kind.error]
	_kinds[script] = kind
	return kind


class _Kind:
	var source: Script
	var name := ""
	var error := ""   # Why its class can't be a packet's
	var of: Fields._Record
	var type := 0     # Its number in the game...
	var run := 0      # ...that is this one
	var handlers: Array[Callable] = []
	var _said := {}   # When each reason one wasn't sent was last said

	func may_say(why: StringName) -> bool:
		var now := Time.get_ticks_msec()
		if now - int(_said.get(why, -SAID_MS)) < SAID_MS:
			return false
		_said[why] = now
		return true

	func refused(why: StringName, text: String, error_ := false) -> void:
		if not may_say(why):
			return
		if error_:
			push_error("Purr: " + text)
		else:
			push_warning("Purr: " + text)

	func said_name() -> String:
		return source.get_global_name() if source.get_global_name() != "" else &"MatchPacket"
