## Opens, joins and leaves matches on this machine, and kicks or bans players.
##   Session.open()                             # opens this match, and Session.room holds its code
##   Session.open(7777)                         # also listens on UDP port 7777
##   Session.join(code)                         # joins a room by code, or "<address>:<port>" on Godot's UDP
##   var result := await Session.join_async(code)   # the same, and tells you how it went
##   if not result.ok: label.text = result.message
##   Session.connect_to("192.168.1.20", 7777)   # connects directly to a host (godot_network = false)
##   Session.connect_to("192.168.1.20/0", 7777) # creates a match on a dedicated server
##   Session.leave()                            # leaves the current match
## This machine is in no match until one starts: from Project Settings > Cheetah > Testing's start flags, or from a call here.
class_name Session
extends Object

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")

## Why this machine is no longer in a match, as `disconnected` gives it
## (purr_disconnect_reason, which C# has as DisconnectReason)
enum Reason {
	# <embed_api reasons>
	LEFT = 0, ## This machine left
	TIMED_OUT = 1, ## The host stopped answering, or never did
	WRONG_BUILD = 2, ## The host runs another build of the game: the message says what differs
	SERVER_LEFT = 3, ## The host's machine left, which ended the match
	FAILED = 4, ## It couldn't start: no network, a port in use, an address that isn't one, a room nobody has
	ENDED = 5, ## The match ended: its last scene unloaded
	KICKED = 6, ## The host sent it away, with a message
	BANNED = 7, ## The host sent it away and keeps it out for the rest of the match, with a message
	FULL = 8, ## The match, or the server it's on, has no room left
	CLOSED = 9, ## The match takes no new players
	DENIED = 10, ## Who this player is wasn't accepted
	# </embed_api>
}

## How a call of `join_async`, `open_async` or `connect_to_async` went.
class _Result extends RefCounted:
	## Whether this machine is in the match, or others can join the one it opened.
	var ok := false
	## Why it failed. `LEFT` if another Session call took its place.
	var reason := Reason.FAILED
	## Why it failed, in words to show the player. "" if there is nothing to add.
	var message := ""
	## The code others join the match with. "" for a match without one.
	var room := ""

	signal _told
	var _over := false

	func _tell(ok_: bool, reason_: Reason, message_: String, room_: String) -> void:
		ok = ok_
		reason = reason_
		message = message_
		room = room_
		_over = true
		_told.emit()


## Emitted once this machine is in a match, the one its start flags start included. `players` already has everyone in it.
static var connected: Signal:
	get:
		return _signal(&"connected")


## Emitted when this machine leaves a match, is removed from it, or can't join it. `message` is "" if there is nothing to add.
##   Session.disconnected.connect(func(reason: Session.Reason, message: String):
##       if reason == Session.Reason.DENIED: login.show_error(message))
static var disconnected: Signal:
	get:
		return _signal(&"disconnected")


## Emitted when `room` changes: with the code once others can join, and with "" once they can't.
##   Session.room_changed.connect(func(room: String): code_label.text = room)
static var room_changed: Signal:
	get:
		return _signal(&"room_changed")


## Emitted when another player joins the match this machine is in, with their number. Those who were there before
## this machine are in `players` once `connected` is emitted.
##   Session.player_joined.connect(func(player: int): add_row(player))
static var player_joined: Signal:
	get:
		return _signal(&"player_joined")


## Emitted when another player leaves the match this machine is in, with their number.
static var player_left: Signal:
	get:
		return _signal(&"player_left")


## Emitted when another machine takes over the match, as its host left. `here` is true if it's this one.
## A Consensus room has no host, so it's never emitted in one.
static var host_changed: Signal:
	get:
		return _signal(&"host_changed")


## The number of every player in the match, this machine's included. Empty when this machine is in no match.
static var players: Array[int]:
	get:
		var runner: Variant = _runner()
		if runner == null:
			return []
		return runner.players


## What others join with: a room code, or "<address>:<port>" on Godot's UDP. A guest can read the joined code once connected.
static var room: String:
	get:
		var runner: Variant = _runner()
		return str(runner.status.get("room", "")) if runner else ""


## Where the match's Consensus room is, like "france", for everyone in it. "" in any other match, and in none. After a join
## it can take a moment to be known.
static var region: String:
	get:
		var runner: Variant = _runner()
		return str(runner.status.get("region", "")) if runner else ""


## How far this machine is on its way into the match, from 0 to 1, for a loading bar: 1 once it's in, and 0 outside a match.
## It never goes back during a join.
##   bar.value = Session.join_progress
static var join_progress: float:
	get:
		var runner: Variant = _runner()
		return float(runner.status.get("join_progress", 0.0)) if runner else 0.0


## Starts a match of this machine's own, leaving any current one. `open` lets others join it.
static func start(scene := "") -> bool:
	return _ask(PurrRunner.Request.START, "", 0, scene)


## Lets others join this match, and starts one first if this machine is in none. With `port > 0`, also listens on that
## UDP port. `code` is a room code of your own instead of a random one: 6 letters and digits, without I, O, 0 and 1.
## If another room has it, the room doesn't open and `disconnected` says so.
##   Session.open(0, "K7QF2M")
static func open(port: int = 0, code: String = "", scene := "") -> bool:
	return _ask(PurrRunner.Request.OPEN, code, port, scene)


## Lets others join this match, like `open`, and returns once they can, with the code in `result.room`.
##   var result := await Session.open_async()
##   code_label.text = result.room if result.ok else result.message
static func open_async(port: int = 0, code: String = "", scene := "") -> _Result:
	return await _ask_async(PurrRunner.Request.OPEN, code, port, scene)


## Stops new players from joining. Players already in the match stay.
static func close() -> bool:
	return _ask(PurrRunner.Request.CLOSE)


## Joins the room with `code` (the host's `Session.room`), leaving any current match.
static func join(code: String, scene := "") -> bool:
	return _ask(PurrRunner.Request.JOIN, code, 0, scene)


## Joins the room with `code`, like `join`, and tells you how it went. A join that fails returns a result with `ok` false
## and why in `message`. `disconnected` is emitted for it too.
##   var result := await Session.join_async(code)
##   if not result.ok: label.text = result.message
static func join_async(code: String, scene := "") -> _Result:
	return await _ask_async(PurrRunner.Request.JOIN, code, 0, scene)


## Connects directly to a match at `address` and `port`. Add "/0" to the address to create one on a dedicated server.
static func connect_to(address: String, port: int = 7777, scene := "") -> bool:
	return _ask(PurrRunner.Request.CONNECT, address, port, scene)


## Connects directly to a match, like `connect_to`, and tells you how it went, like `join_async`.
static func connect_to_async(address: String, port: int = 7777, scene := "") -> _Result:
	return await _ask_async(PurrRunner.Request.CONNECT, address, port, scene)


## Leaves this match. This machine is then in none, until `start`, `open` or a join.
static func leave() -> bool:
	return _ask(PurrRunner.Request.LEAVE)


## Ends the match for every player. Only the host can.
static func end() -> bool:
	return _ask(PurrRunner.Request.END)


## Removes a player from the match this machine hosts.
static func kick(player: int, message: String = "") -> bool:
	return _ask(PurrRunner.Request.KICK, message, player)


## Removes every player on another machine from the match this machine hosts.
static func kick_all(message: String = "") -> bool:
	return _ask(PurrRunner.Request.KICK_ALL, message)


## Removes a player and keeps them out for the rest of the match.
static func ban(player: int, message: String = "") -> bool:
	return _ask(PurrRunner.Request.BAN, message, player)


## Lets a banned player join again.
static func unban(player: int) -> bool:
	return _ask(PurrRunner.Request.UNBAN, "", player)


## Sends a packet, an object of your own class that extends MatchPacket, to other players' machines: to everyone else, to
## one player, or to an array of them (an empty one is nobody). Returns false, with a warning, if it couldn't be sent.
##   Session.send_packet(frame)
##   Session.send_packet(frame, teammates)
## Packets aren't part of the match: one can be lost, arrive twice or arrive late, and nothing sends it again. You can send 60
## of each class a second, of 512 bytes each. This machine doesn't hear its own.
static func send_packet(packet: MatchPacket, to: Variant = &"everyone") -> bool:
	var runner: Variant = _runner()
	if runner == null:
		push_error("Purr: Session.send_packet can't send anything, as " + _Only.no_runner())
		return false
	return runner._packets.send(packet, to)


## Calls `handler` with each packet of the class `type` another player's machine sends this one, and who sent it. It stays
## subscribed from one match to the next. A machine is only sent what it subscribes to.
##   Session.subscribe(VoiceFrame, _heard)   # func _heard(sender: int, frame: VoiceFrame) -> void:
static func subscribe(type: Script, handler: Callable) -> void:
	var runner: Variant = _runner()
	if runner == null:
		push_error("Purr: Session.subscribe can't hear anything, as " + _Only.no_runner())
		return
	runner._packets.subscribe(type, handler)


## Stops calling `handler` for packets of the class `type`. A freed node's handlers stop by themselves.
static func unsubscribe(type: Script, handler: Callable) -> void:
	var runner: Variant = _runner()
	if runner != null:
		runner._packets.unsubscribe(type, handler)


## Keeps the last `seconds` of ticks for time travel and recording. 0 turns it off.
static func set_time_travel(seconds: float) -> void:
	var runner: Variant = _runner()
	if runner:
		runner.set_time_travel(seconds)


## Pauses the match or recording, to look at earlier ticks.
static func pause() -> bool:
	var runner: Variant = _runner()
	return runner.pause() if runner else false


## Resumes the match from its latest tick, or the recording.
static func resume() -> bool:
	var runner: Variant = _runner()
	return runner.resume() if runner else false


## While paused, moves one tick forward.
static func step() -> bool:
	var runner: Variant = _runner()
	return runner.step() if runner else false


## While paused or replaying, shows the world after `tick` ticks.
static func show_tick(tick: int) -> bool:
	var runner: Variant = _runner()
	return runner.show_tick(tick) if runner else false


## While paused on an earlier tick, continues the match from there.
static func continue_from_here() -> bool:
	var runner: Variant = _runner()
	return runner.continue_from_here() if runner else false


## Returns the current recording (`.purrrec`), or nothing if time travel is off.
static func recording() -> PackedByteArray:
	var runner: Variant = _runner()
	return runner.recording() if runner else PackedByteArray()


## Saves the current recording (`.purrrec`) to `path`.
static func save_recording(path: String) -> bool:
	var runner: Variant = _runner()
	return runner.save_recording(path) if runner else false


## Replays a `.purrrec` recording from its first tick, paused.
static func replay(bytes: PackedByteArray) -> bool:
	var runner: Variant = _runner()
	return runner.replay(bytes) if runner else false


## Stops the replay and returns to the match.
static func end_replay() -> void:
	var runner: Variant = _runner()
	if runner:
		runner.end_replay()


## The time travel state: `first`, `kept`, `last`, `shown`, `hash`, `paused` and more.
static func travel() -> Dictionary:
	var runner: Variant = _runner()
	return runner.travel() if runner else {}


## The full state at the shown tick.
static func inspect_packet() -> PackedByteArray:
	var runner: Variant = _runner()
	return runner.inspect_packet() if runner else PackedByteArray()


static func _runner() -> Node:
	var tree := Engine.get_main_loop() as SceneTree
	return tree.root.get_node_or_null("Purr") if tree and tree.root else null   # (none as the game quits)


static func _signal(called: StringName) -> Signal:
	var runner := _runner()
	if runner == null:
		push_error("Purr: Session.%s isn't there, as %s" % [called, _Only.no_runner()])
		return Signal()
	return Signal(runner, called)


static func _ask_async(kind: int, text := "", number := 0, scene := "") -> _Result:
	var result := _Result.new()
	var runner: Variant = _runner()
	if runner == null:
		result.message = "Session can't reach a match, as " + _Only.no_runner()
		push_error("Purr: " + result.message)
		return result
	runner.ask(kind, text, number, result._tell, scene)
	if not result._over:
		await result._told
	if result.ok and result.room == "" and kind == PurrRunner.Request.JOIN:
		result.room = room   # Some transports only report the code on the host
	return result


static func _ask(kind: int, text := "", number := 0, scene := "") -> bool:
	var runner: Variant = _runner()
	if runner == null:
		push_error("Purr: Session can't reach a match, as " + _Only.no_runner())
		return false
	return runner.request(kind, text, number, scene)
