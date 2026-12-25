## Opens, joins and leaves matches on this machine, and kicks or bans players.
##   Session.open()                             # opens this match, and Session.room holds its code
##   Session.open(7777)                         # also listens on UDP port 7777
##   Session.join(code)                         # joins a room by code, or "<address>:<port>" on Godot's UDP
##   Session.connect_to("192.168.1.20", 7777)   # connects directly to a host (godot_network = false)
##   Session.connect_to("192.168.1.20/0", 7777) # creates a match on a dedicated server
##   Session.leave()                            # leaves the current match
class_name Session
extends Object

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
	BANNED = 7, ## ...and keeps it out for the rest of the match, with a message
	FULL = 8, ## The match, or the server it's on, has no room left
	CLOSED = 9, ## The match takes no new players
	DENIED = 10, ## Who this player is wasn't accepted
	# </embed_api>
}

## Emitted when this machine leaves a match, is removed from it, or can't join it. `message` is "" if there is nothing to add.
##   Session.disconnected.connect(func(reason: Session.Reason, message: String):
##       if reason == Session.Reason.DENIED: login.show_error(message))
static var disconnected: Signal:
	get:
		var runner: Variant = _runner()
		if runner == null:
			push_error("Purr: Session.disconnected isn't there, as " + Simulated._no_runner())
			return Signal()
		return runner.disconnected


## What others join with: a room code, or "<address>:<port>" on Godot's UDP. A guest can read the joined code once connected.
static var room: String:
	get:
		var runner: Variant = _runner()
		return str(runner.status.get("room", "")) if runner else ""


## Starts a match on this machine, leaving any current one.
static func start() -> bool:
	return _ask(PurrRunner.Request.START)


## Lets others join this match. With `port > 0`, also listens on that UDP port.
static func open(port: int = 0) -> bool:
	return _ask(PurrRunner.Request.OPEN, "", port)


## Stops new players from joining. Players already in the match stay.
static func close() -> bool:
	return _ask(PurrRunner.Request.CLOSE)


## Joins the room with `code` (the host's `Session.room`), leaving any current match.
static func join(code: String) -> bool:
	return _ask(PurrRunner.Request.JOIN, code)


## Connects directly to a match at `address` and `port`. Add "/0" to the address to create one on a dedicated server.
static func connect_to(address: String, port: int = 7777) -> bool:
	return _ask(PurrRunner.Request.CONNECT, address, port)


## Leaves this match and starts a fresh solo match.
static func leave() -> bool:
	return _ask(PurrRunner.Request.LEAVE) and start()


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
	return tree.root.get_node_or_null("Purr") if tree else null


static func _ask(kind: int, text := "", number := 0) -> bool:
	var runner: Variant = _runner()
	if runner == null:
		push_error("Purr: Session can't reach a match, as " + Simulated._no_runner())
		return false
	return runner.request(kind, text, number)
