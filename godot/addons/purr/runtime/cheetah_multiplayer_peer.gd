## Runs the code a game has for Godot's own multiplayer (`@rpc`, MultiplayerSpawner, MultiplayerSynchronizer) between the
## players of a match: set it where the game set an ENetMultiplayerPeer. In new code, send commands and packets.
##
## Each machine can send about 20 KB a second, to all players together: a chat, a lobby or a small game. What moves all the
## time belongs in the match. A MultiplayerSynchronizer sends every frame until you set its replication_interval.
##
##   func _ready() -> void:
##       multiplayer.multiplayer_peer = CheetahMultiplayerPeer.new()
##
##   @rpc("any_peer", "call_local")
##   func chat(text: String) -> void:
##       print(multiplayer.get_remote_sender_id(), ": ", text)
##
## Set it once on every machine, before a match or in one: it connects with each match this machine is in, and waits
## between them. Godot's server, peer 1, is the first player there who has set one, and every other peer's ID is their
## player number. When that player leaves, `multiplayer.server_disconnected` is emitted and the lowest number left becomes
## peer 1. Simulated code can't use it: write a command there.
class_name CheetahMultiplayerPeer
extends MultiplayerPeerExtension

## The longest RPC, in bytes as it is sent.
const MAX_BYTES := 1 << 20

const PACKET := 500           # A MatchPacket holds 512, its field's own length in them
const PIECE := 400            # A reliable message goes in pieces of this many bytes at most...
const MOST_TO := 11           # ...so one that is full has room to say which it is to this many players
const WINDOW := 32            # Pieces on their way to a player at once
const PER_SECOND := 50.0      # Of each kind of packet: a match lets 60 through, and 15 at once
const BURST := 10.0
const SAID_EVERY := 0.5       # Seconds between two states of a machine with nothing new to say...
const SAID_AGAIN := 0.03      # ...and with something
const ELECT_AFTER := 2.0      # Seconds until who has said nothing isn't waited for
const SILENT_AFTER := 5.0     # ...and until who said something once is gone
const BEHIND := 1000          # Pieces that wait for a player when the log says so
const STATE_HEAD := 12
const STATE_EACH := 14
const LOOSE_HEAD := 8
const LATE := 0.1             # Seconds an unreliable message waits for its turn at most
const DROPS := 5              # Unreliable messages dropped a second, for 3 of them, when the log says so...
const SAID_DROPPED_EVERY := 30.0   # ...and how often


# What each machine says of itself, to everyone: when (ms), who is the server and in which term, and for each player the
# number of its connection to them (0: closed), the one it knows of theirs, and which of their pieces came
class _State extends MatchPacket:
	var data: PackedByteArray


# Pieces of reliable messages: for each player they are to, the connection's number and the first piece's, then the pieces
class _Pieces extends MatchPacket:
	var data: PackedByteArray


# Unreliable messages, whole: the mode, channel, number and size of each, then itself
class _Loose extends MatchPacket:
	var data: PackedByteArray


# The connection with one player
class _Link:
	var mine := randi_range(1, 0xffff)   # Another number for each connection, so nothing of one before it is taken
	var theirs := 0
	var up := false          # Each has the other's number
	var announced := false   # Godot was told of the peer
	var closed := false      # This machine ended it
	var known := false       # Something came from them
	var said_at := 0         # The time in their last state: one that comes after a newer one is dropped
	var heard := 0.0
	var server := 0          # Who they say it is
	var term := 0
	# Out: each piece as [bytes, when it was sent (0: never, INF: it came), how often]
	var out := []
	var base := 0            # The first one's number
	var trip := 0.1
	# In
	var next := 0
	var held := {}
	var whole := PackedByteArray()
	var ordered := {}        # The last unreliable_ordered message of each channel

	func again() -> float:
		return maxf(0.2, 2.0 * trip + 0.05)

	# Which piece is to go now, -1 for none
	func due(now: float) -> int:
		for i in mini(WINDOW, out.size()):
			if out[i][1] == 0.0 or now - out[i][1] > again():
				return i
		return -1

	func came(until: int, mask: int, now: float) -> void:
		if until < base or until > base + out.size():
			return
		for i in until - base:
			_timed(out[i], now)
		out = out.slice(until - base) if until > base else out
		base = until
		for i in mini(WINDOW, out.size()):
			if mask >> i & 1:
				_timed(out[i], now)
				out[i][1] = INF

	func _timed(piece: Array, now: float) -> void:
		if piece[2] == 1 and piece[1] != INF:   # Sent twice, nothing says which of them came
			trip = lerpf(trip, now - piece[1], 0.2)


static var _newest: WeakRef

var _links := {}               # Each other player's _Link
var _me := 0                   # This machine's player, 0 in no match
var _server := 0               # The player who is peer 1, 0 while nobody is known to be
var _term := 0                 # How many there were
var _since := 0.0              # When that was last sure
var _ready := false            # Connected, as Godot sees it
var _closed := false
var _down_until := -1          # The frame until which Godot is to see it disconnected, and so clears what it kept
var _hooked := false
var _passes_on := _pass        # (a test has its own)
var _warns := _warn            # (and here)
var _refusing := false
var _now := 0.0                # Seconds, without those the game was frozen for
var _ticks := Time.get_ticks_usec()
var _credit := {}
var _say_at := 0.0
var _owes := false             # Something is new since the last state was sent
var _said_behind := -INF
var _said_dropped := -INF
var _dropped := 0              # Unreliable messages, since...
var _dropped_since := 0.0
var _dropped_long := 0         # ...and for how many seconds there were too many
var _turn := 0
var _served := {}              # When each player was last sent an unreliable message, by _turn
var _numbers := {}             # The last unreliable_ordered message sent on each channel
var _inbox := []               # [player, mode, channel, bytes]
var _loose := []               # [bytes, players, what was given, mode, when]
var _goes := false             # Something was said this frame
var _target := 0
var _channel := 0
var _mode := MultiplayerPeer.TRANSFER_MODE_RELIABLE


func _init() -> void:
	_hook()


## The player whose peer ID is `id`, as in Session.players. 0 if there is none.
func get_player(id: int) -> int:
	if _server == 0 or id <= 0:
		return 0
	var player := _swapped(id)
	return player if player == _me or _links.has(player) else 0


## The peer ID of a player, for `rpc_id`. 0 if nobody is connected yet.
func get_peer_id(player: int) -> int:
	return _swapped(player) if _server != 0 and player > 0 else 0


# The server is 1, and a player 1 who isn't has the server's number
func _swapped(number: int) -> int:
	return _server if number == 1 else 1 if number == _server else number


# The match ----------------------------------------------------------------------------------------------------------------

# The runner isn't there yet for an autoload before it
func _hook() -> void:
	if _hooked or Session._runner() == null:
		return
	_hooked = true
	var before: CheetahMultiplayerPeer = _newest.get_ref() if _newest != null else null
	if before != null:   # A machine has one: this takes its place
		before._close()
	_newest = weakref(self)
	Session.connected.connect(_entered)
	Session.disconnected.connect(_left_match)
	Session.subscribe(_State, _hear_state)
	Session.subscribe(_Pieces, _hear_pieces)
	Session.subscribe(_Loose, _hear_loose)
	if not _players().is_empty():
		_entered()


func _players() -> Array[int]:
	return Session.players


func _player() -> int:
	return int(Session._runner().status.get("player", 0))


func _entered() -> void:
	if _closed:
		return
	var alone := _links.values().all(func(link: _Link) -> bool: return not link.announced)
	_reset(not alone)   # From a match with nobody else in it to another, the game lost nobody
	_links = {}
	_me = _player()
	_term = 0
	_server = 0
	_keep_links()
	if _links.is_empty():
		_follow(_me, 1)


func _left_match(_reason: int, _message: String) -> void:
	if _closed or not _players().is_empty():   # (an open that was refused leaves the match as it was)
		return
	_reset(true)
	_links = {}
	_me = 0
	_server = 0


# A connection for everyone else in the match
func _keep_links() -> void:
	var players := _players()
	for player: int in _links.keys():
		if not player in players:
			_lose(player, true)
	for player in players:
		if player != _me and not _links.has(player):
			_links[player] = _Link.new()
			_owes = true
	for player: int in _links.keys():
		var link: _Link = _links.get(player)
		if link != null and link.known and _now - link.heard > SILENT_AFTER:
			_lose(player)


# Every connection starts over. `down`: Godot is told it was disconnected, where it was connected or tried to be
func _reset(down: bool) -> void:
	if down:
		_down_until = Engine.get_process_frames() + 1
	_ready = false
	_inbox.clear()
	_loose.clear()
	for player: int in _links:
		_links[player] = _fresh(_links[player])
	_since = _now
	_owes = true


func _fresh(old: _Link) -> _Link:
	var link := _Link.new()
	link.closed = old.closed
	link.known = old.known
	link.said_at = old.said_at
	link.heard = old.heard
	link.server = old.server
	link.term = old.term
	return link


# The connection with a player ended. `left`: they aren't in the match any more
func _lose(player: int, left := false) -> void:
	var link: _Link = _links[player]
	_links.erase(player)
	if not left:
		link.known = false
		_links[player] = _fresh(link)
	_owes = true
	if player == _server:
		_lose_server()
	elif link.announced:
		_inbox = _inbox.filter(func(one: Array) -> bool: return one[0] != player)
		peer_disconnected.emit(_swapped(player))


func _lose_server() -> void:
	var was := _ready
	_reset(was)
	if was:
		_follow(_lowest(), _term + 1)
	else:
		_seek()


# Who is the server ----------------------------------------------------------------------------------------------------------

func _follow(player: int, term: int) -> void:
	_server = player
	_term = term
	_since = _now
	_owes = true


func _seek() -> void:
	_server = 0
	_since = _now
	_owes = true


func _lowest() -> int:
	var lowest := _me
	for player: int in _links:
		if _links[player].known and not _links[player].closed:
			lowest = mini(lowest, player)
	return lowest


# The server stays the one it is for as long as it's there, whatever anyone says: else a player could make themselves it
func _choose() -> void:
	var sure := _server == _me
	var some_up := false
	for player: int in _links:
		var link: _Link = _links[player]
		if link.announced:
			sure = true
			some_up = false
			break
		some_up = some_up or link.up
	if _server != 0 and sure and not some_up:
		_since = _now
		return
	var claim: _Link = null
	var waits := false
	for player: int in _links:
		var link: _Link = _links[player]
		if not link.up:
			waits = waits or not link.closed
		elif link.server == _me:   # Of this machine before it started over
			waits = true
		elif link.server != 0 and _links.has(link.server):
			if claim == null or link.term > claim.term or link.term == claim.term and link.server < claim.server:
				claim = link
	if _server == 0:
		if claim != null:
			_follow(claim.server, claim.term)
		elif not waits or _now - _since > ELECT_AFTER:
			_follow(_lowest(), _term + 1)
	elif _server == _me and claim != null and (claim.term > _term or claim.term == _term and claim.server < _me):
		_reset(_ready)   # Two began as the server at once, and nobody follows this one
		_follow(claim.server, claim.term)
	elif _now - _since > ELECT_AFTER:
		_reset(_ready)
		_seek()


# Tells Godot of who is connected, the server first
func _announce() -> void:
	if _server == 0:
		return
	if _server == _me:
		_ready = true
	else:
		var link: _Link = _links.get(_server)
		if link == null or not link.announced and not (link.up and link.server == _server):
			return
		_ready = true
		_tell(_server, link)
	for player: int in _links.keys():
		var link: _Link = _links.get(player)
		if _ready and link != null and link.up and link.server == _server:   # (what hears of one may end any)
			_tell(player, link)


func _tell(player: int, link: _Link) -> void:
	if link.announced or link.closed or _refuses(link):
		return
	link.announced = true
	peer_connected.emit(_swapped(player))


func _refuses(link: _Link) -> bool:
	return _refusing and _server == _me and not link.announced


# What comes ------------------------------------------------------------------------------------------------------------------

func _hear_state(sender: int, packet: _State) -> void:
	var data := packet.data
	if _closed or _me == 0 or data.size() < STATE_HEAD or (data.size() - STATE_HEAD) % STATE_EACH != 0:
		return
	if not _links.has(sender):
		_keep_links()
	var link: _Link = _links.get(sender)
	if link == null or data.decode_u32(0) < link.said_at:
		return
	for at in range(STATE_HEAD, data.size(), STATE_EACH):
		if data.decode_u16(at) + 1 == _me:
			_hear_of_me(sender, link, data, at)
			return


func _hear_of_me(sender: int, link: _Link, data: PackedByteArray, at: int) -> void:
	var number := data.decode_u16(at + 2)
	var server := data.decode_u32(8)
	if number == 0:
		if server == sender and (_server == sender or _server == 0):   # The server sent this machine away, or takes nobody
			_close()
		elif link.known:
			_lose(sender)
		return
	if number != link.theirs:
		if link.up:   # They started over. (One that isn't up keeps its number, or the two would start over in turns)
			_lose(sender)
			link = _links.get(sender)
			if link == null:
				return
		link.theirs = number
		_owes = true
	link.known = true
	link.heard = _now
	link.said_at = data.decode_u32(0)
	link.term = data.decode_u32(4)
	link.server = server
	if data.decode_u16(at + 4) == link.mine and not link.closed:
		link.up = true
		link.came(data.decode_u32(at + 6), data.decode_u32(at + 10), _now)


func _hear_pieces(sender: int, packet: _Pieces) -> void:
	var data := packet.data
	var link: _Link = _links.get(sender)
	if data.is_empty() or link == null or not link.announced:
		return   # Sent again until it is
	var to := data[0]
	var at := 1 + 8 * to
	if data.size() < at:
		return
	var number := -1
	for i in to:
		if data.decode_u16(1 + 8 * i) + 1 == _me and data.decode_u16(3 + 8 * i) == link.theirs:
			number = data.decode_u32(5 + 8 * i)
	if number < 0:
		return
	_owes = true
	while at + 4 <= data.size():
		var size := data.decode_u16(at)
		if size < 2 or at + 2 + size > data.size():
			return
		if number >= link.next and number < link.next + WINDOW:
			link.held[number] = data.slice(at + 2, at + 2 + size)
		number += 1
		at += 2 + size
	while link.held.has(link.next):
		var piece: PackedByteArray = link.held[link.next]
		link.held.erase(link.next)
		link.next += 1
		link.whole.append_array(piece.slice(2))
		if link.whole.size() > MAX_BYTES:   # Only a changed game sends one
			_lose(sender)
			return
		if piece[0] == 1:
			_inbox.append([sender, MultiplayerPeer.TRANSFER_MODE_RELIABLE, piece[1], link.whole])
			link.whole = PackedByteArray()
	_give()


func _hear_loose(sender: int, packet: _Loose) -> void:
	var data := packet.data
	var link: _Link = _links.get(sender)
	if link == null or not link.announced:
		return
	var at := 0
	while at + LOOSE_HEAD <= data.size():
		var mode := MultiplayerPeer.TRANSFER_MODE_UNRELIABLE_ORDERED if data[at] == 1 else MultiplayerPeer.TRANSFER_MODE_UNRELIABLE
		var channel := data[at + 1]
		var number := data.decode_u32(at + 2)
		var from := at + LOOSE_HEAD
		at = from + data.decode_u16(at + 6)
		if at > data.size():
			return
		if mode == MultiplayerPeer.TRANSFER_MODE_UNRELIABLE_ORDERED:
			if number <= int(link.ordered.get(channel, 0)):
				continue
			link.ordered[channel] = number
		_inbox.append([sender, mode, channel, data.slice(from, at)])
	_give()


# Godot asks for what came as the next frame begins: it's given now, before the game's own nodes run, where the game leaves
# that to the tree. Not at the frame's end, between calls Godot put off (an animation's, to a node an RPC then frees)
func _give() -> void:
	var tree := Engine.get_main_loop() as SceneTree
	var runner := Session._runner()
	if tree and tree.multiplayer_poll and not _inbox.is_empty() and tree.get_multiplayer().multiplayer_peer == self \
			and not (runner and runner.separate_thread):   # (its frame ends after every other node's)
		tree.get_multiplayer().poll()


# What goes -------------------------------------------------------------------------------------------------------------------

func _may(kind: StringName) -> bool:
	var credit: Array = _credit.get_or_add(kind, [BURST, _now])
	credit[0] = minf(BURST, credit[0] + (_now - credit[1]) * PER_SECOND)
	credit[1] = _now
	return credit[0] >= 1.0


# A game that quits frees the runner before this
static func _pass(packet: MatchPacket, to: Variant) -> bool:
	return Session._runner() != null and Session.send_packet(packet, to)


func _send(kind: StringName, packet: MatchPacket, to: Variant = &"everyone") -> bool:
	_credit[kind][0] -= 1.0
	return _passes_on.call(packet, to)


func _say() -> void:
	if _links.is_empty() or _now < _say_at and not (_owes and _now > _say_at - SAID_EVERY + SAID_AGAIN):
		return
	var players := _links.keys()
	var most := (PACKET - STATE_HEAD) / STATE_EACH
	for first in range(0, players.size(), most):
		if not _may(&"state"):
			return
		var some := players.slice(first, first + most)
		var packet := _State.new()
		packet.data.resize(STATE_HEAD + STATE_EACH * some.size())
		packet.data.encode_u32(0, Time.get_ticks_msec())
		packet.data.encode_u32(4, _term)
		packet.data.encode_u32(8, _server)
		for i in some.size():
			var link: _Link = _links[some[i]]
			var at := STATE_HEAD + STATE_EACH * i
			var mask := 0
			for number: int in link.held:
				mask |= 1 << number - link.next
			packet.data.encode_u16(at, some[i] - 1)
			packet.data.encode_u16(at + 2, 0 if link.closed or _refuses(link) else link.mine)
			packet.data.encode_u16(at + 4, link.theirs)
			packet.data.encode_u32(at + 6, link.next)
			packet.data.encode_u32(at + 10, mask)
		if not _send(&"state", packet):
			return
	_owes = false
	_say_at = _now + SAID_EVERY


# Each packet has what one player is to get next, and is to everyone else who is to get the same: an RPC to all is one
func _send_pieces() -> void:
	var players := _links.keys().filter(func(player: int) -> bool: return _links[player].announced and not _links[player].out.is_empty())
	var idle := 0
	while idle < players.size() and _may(&"pieces"):
		_turn += 1
		var first: _Link = _links[players[_turn % players.size()]]
		var at := first.due(_now)
		if at < 0:
			idle += 1
			continue
		idle = 0
		var to := []
		var going := []   # [link, which piece]
		for i in players.size():
			var player: int = players[(_turn + i) % players.size()]
			var link: _Link = _links[player]
			var which := link.due(_now)
			if which >= 0 and link.out[which][0] == first.out[at][0] and to.size() < MOST_TO:
				to.append(player)
				going.append([link, which])
		var packet := _Pieces.new()
		packet.data.resize(1 + 8 * to.size())
		packet.data[0] = to.size()
		for i in to.size():
			packet.data.encode_u16(1 + 8 * i, to[i] - 1)
			packet.data.encode_u16(3 + 8 * i, going[i][0].mine)
			packet.data.encode_u32(5 + 8 * i, going[i][0].base + going[i][1])
		var count := 0
		while at + count < mini(WINDOW, first.out.size()):
			var piece: PackedByteArray = first.out[at + count][0]
			if packet.data.size() + 2 + piece.size() > PACKET or count > 0 and not _all_next(going, count, piece):
				break
			packet.data.resize(packet.data.size() + 2)
			packet.data.encode_u16(packet.data.size() - 2, piece.size())
			packet.data.append_array(piece)
			count += 1
		if not _send(&"pieces", packet, to):
			return
		for one: Array in going:
			for i in count:
				one[0].out[one[1] + i][1] = _now
				one[0].out[one[1] + i][2] += 1


# Whether everyone a packet goes to is to get the same piece as its next one too
func _all_next(going: Array, count: int, piece: PackedByteArray) -> bool:
	for one: Array in going:
		var link: _Link = one[0]
		var i: int = one[1] + count
		if i >= mini(WINDOW, link.out.size()) or link.out[i][1] != 0.0 or link.out[i][0] != piece:
			return false
	return true


# Messages to the same players share a packet. Where more is said than may go, the players who waited longest are first, and
# the rest waits a moment to go with what comes next
func _send_loose() -> void:
	for one: Array in _loose:
		one[1] = one[1].filter(func(player: int) -> bool: return _links.has(player) and _links[player].announced)
	_loose = _loose.filter(func(one: Array) -> bool: return not one[1].is_empty())
	while not _loose.is_empty() and _may(&"loose"):
		var first := 0
		var longest := INF
		for i in _loose.size():
			for player: int in _loose[i][1]:
				if _served.get(player, 0) < longest:
					longest = _served.get(player, 0)
					first = i
		var one: Array = _loose.pop_at(first)
		_turn += 1
		for player: int in one[1]:
			_served[player] = _turn
		var packet := _Loose.new()
		packet.data = one[0]
		var next := first
		while next < _loose.size():
			if _loose[next][1] != one[1]:
				next += 1
				continue
			if packet.data.size() + _loose[next][0].size() > PACKET:   # One after it would overtake it
				break
			packet.data.append_array(_loose.pop_at(next)[0])
		_send(&"loose", packet, one[1])
	var had := _loose.size()
	_loose = _loose.filter(func(one: Array) -> bool: return _now - one[4] < LATE)
	_drops(had - _loose.size())


# A few, or many at once, are as some lost on their way. Seconds in a row of them are said, as the game sends too much
func _drops(count: int) -> void:
	_dropped += count
	if _now - _dropped_since < 1.0:
		return
	_dropped_long = _dropped_long + 1 if _dropped >= DROPS else 0
	_dropped_since = _now
	_dropped = 0
	if _dropped_long >= 3 and _now - _said_dropped > SAID_DROPPED_EVERY:
		_said_dropped = _now
		_warns.call("unreliable RPCs were dropped, as the game sends more than CheetahMultiplayerPeer can: 50 packets a second, about 20 KB, to all players together. Send them less often (a MultiplayerSynchronizer sends each frame until you set its replication_interval, such as to 0.1), or move what changes all the time into the match.")


static func _warn(text: String) -> void:
	push_warning("Purr: " + text)


# Godot's side ---------------------------------------------------------------------------------------------------------------

func _poll() -> void:
	var ticks := Time.get_ticks_usec()
	_now += minf((ticks - _ticks) / 1e6, 0.1)
	_ticks = ticks
	_hook()
	if _closed or _me == 0:
		return
	_keep_links()
	_choose()
	_announce()
	if _closed or _me == 0:   # What heard of a peer may have closed this
		return
	_say()
	_send_pieces()
	_send_loose()


# What was said in a frame goes at its end, not as the next one begins
func _go() -> void:
	_goes = false
	if not _closed and _me != 0:
		_send_pieces()
		_send_loose()


func _get_connection_status() -> MultiplayerPeer.ConnectionStatus:
	if _closed or Engine.get_process_frames() <= _down_until:
		return MultiplayerPeer.CONNECTION_DISCONNECTED
	return MultiplayerPeer.CONNECTION_CONNECTED if _ready else MultiplayerPeer.CONNECTION_CONNECTING


func _put_packet_script(buffer: PackedByteArray) -> Error:
	if not _ready:
		return ERR_UNCONFIGURED
	if buffer.size() > MAX_BYTES:
		push_error("Purr: an RPC of %d bytes wasn't sent: CheetahMultiplayerPeer sends %d at most. Send it in parts." % [buffer.size(), MAX_BYTES])
		return ERR_INVALID_PARAMETER
	if _channel < 0 or _channel > 255:
		push_error("Purr: an RPC on channel %d wasn't sent: CheetahMultiplayerPeer has the channels 0 to 255." % _channel)
		return ERR_INVALID_PARAMETER
	var to := []
	for player: int in _links:
		var id := _swapped(player)
		if _links[player].announced and (_target == 0 or _target == id or _target < 0 and _target != -id):
			to.append(player)
	if to.is_empty():
		return OK if _target <= 0 else ERR_INVALID_PARAMETER
	if not _goes:
		_goes = true
		_go.call_deferred()
	# One too long for a packet goes in pieces, which come whole
	if _mode != MultiplayerPeer.TRANSFER_MODE_RELIABLE and buffer.size() <= PACKET - LOOSE_HEAD:
		_put_loose(buffer, to)
		return OK
	var pieces: Array[PackedByteArray] = []
	for at in range(0, maxi(buffer.size(), 1), PIECE - 2):
		var last := at + PIECE - 2 >= buffer.size()
		pieces.append(PackedByteArray([1 if last else 0, _channel]) + buffer.slice(at, at + PIECE - 2))
	for player: int in to:
		var link: _Link = _links[player]
		for piece in pieces:
			link.out.append([piece, 0.0, 0])
		if link.out.size() > BEHIND and _now - _said_behind > SILENT_AFTER:
			_said_behind = _now
			_warns.call("RPCs to player %d are sent faster than they go: %d KB wait. About 20 KB a second go to all players together, so send less, or put what changes each tick in the match." % [
				player, link.out.size() * PIECE / 1024])
	return OK


func _put_loose(buffer: PackedByteArray, to: Array) -> void:
	# Godot sends one to everyone as one to each
	if not _loose.is_empty():
		var last: Array = _loose.back()
		if last[2] == buffer and last[3] == _mode and last[0][1] == _channel and not to.any(func(player: int) -> bool: return player in last[1]):
			last[1].append_array(to)
			return
	var data := PackedByteArray([0, _channel, 0, 0, 0, 0, 0, 0])
	data.encode_u16(6, buffer.size())
	if _mode == MultiplayerPeer.TRANSFER_MODE_UNRELIABLE_ORDERED:
		data[0] = 1
		_numbers[_channel] = int(_numbers.get(_channel, 0)) + 1
		data.encode_u32(2, _numbers[_channel])
	_loose.append([data + buffer, to, buffer, _mode, _now])


func _get_packet_script() -> PackedByteArray:
	return _inbox.pop_front()[3] if not _inbox.is_empty() else PackedByteArray()


func _get_available_packet_count() -> int:
	return _inbox.size()


func _get_packet_peer() -> int:
	return _swapped(_inbox[0][0]) if not _inbox.is_empty() else 0


func _get_packet_mode() -> MultiplayerPeer.TransferMode:
	return _inbox[0][1] if not _inbox.is_empty() else MultiplayerPeer.TRANSFER_MODE_RELIABLE


func _get_packet_channel() -> int:
	return _inbox[0][2] if not _inbox.is_empty() else 0


func _get_max_packet_size() -> int:
	return MAX_BYTES


func _get_transfer_channel() -> int:
	return _channel


func _set_transfer_channel(channel: int) -> void:
	_channel = channel


func _get_transfer_mode() -> MultiplayerPeer.TransferMode:
	return _mode


func _set_transfer_mode(mode: MultiplayerPeer.TransferMode) -> void:
	_mode = mode


func _set_target_peer(peer: int) -> void:
	_target = peer


func _get_unique_id() -> int:
	return _swapped(_me) if _ready else 0


func _is_server() -> bool:
	return _ready and _server == _me


# Everyone reaches everyone by the match's own connection
func _is_server_relay_supported() -> bool:
	return false


func _is_refusing_new_connections() -> bool:
	return _refusing


func _set_refuse_new_connections(enable: bool) -> void:
	_refusing = enable


# Ends the connection between the two, not the player's part in the match (Session.kick)
func _disconnect_peer(peer: int, force: bool) -> void:
	var player := get_player(peer)
	if not _links.has(player):
		return
	if player == _server:
		_close()
		return
	var link: _Link = _links[player]
	var told := link.announced
	link = _fresh(link)
	link.closed = true
	_links[player] = link
	_inbox = _inbox.filter(func(one: Array) -> bool: return one[0] != player)
	_owes = true
	if told and not force:
		peer_disconnected.emit(peer)


func _close() -> void:
	if _closed:
		return
	if _me != 0:
		_say_goodbye(_links, _term, _passes_on)
	_end()


# Twice, as one may be lost and the others would wait for this machine
static func _say_goodbye(links: Dictionary, term: int, passes_on: Callable) -> void:
	var packet := _State.new()
	for player: int in links:
		var at := maxi(packet.data.size(), STATE_HEAD)
		if at + STATE_EACH > PACKET:   # Who isn't in it hears nothing more, and stops waiting
			break
		packet.data.resize(at + STATE_EACH)
		packet.data.encode_u16(at, player - 1)
	if packet.data.is_empty():
		return
	packet.data.encode_u32(0, Time.get_ticks_msec())
	packet.data.encode_u32(4, term)
	passes_on.call(packet, &"everyone")
	passes_on.call(packet, &"everyone")


func _end() -> void:
	_closed = true
	_ready = false
	_links = {}
	_inbox.clear()
	_loose.clear()


func _notification(what: int) -> void:
	# Taken from its MultiplayerAPI. (Godot runs no method of an object it is freeing, only a static one)
	if what == NOTIFICATION_PREDELETE and not _closed and _me != 0:
		_say_goodbye(_links, _term, _passes_on)
