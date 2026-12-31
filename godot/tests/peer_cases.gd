## Godot's own multiplayer over CheetahMultiplayerPeer, between several machines of this one process on a link that loses,
## reorders and limits packets as a match's does: @rpc, MultiplayerSpawner, MultiplayerSynchronizer, who is peer 1 and what
## happens as they leave. net_host.gd has it on a real match.
extends SceneTree

const Game := preload("res://tests/peer_game.gd")
const LOSS := 0.2


# The match of all of them
class Wire:
	var ends := {}        # player -> _Peer
	var present: Array[int] = []
	var flying := []      # [when, to, from, bytes, its class]
	var credit := {}
	var refused := 0
	var sent := {}        # How many of each class
	var loss := LOSS
	var rng := RandomNumberGenerator.new()
	var liar := 0         # A player who says in each state that they are the server

	func now() -> float:
		return Time.get_ticks_usec() / 1e6

	func _may(what: Variant, rate: float, burst: float) -> Array:
		var c: Array = credit.get_or_add(what, [burst, now()])
		c[0] = minf(burst, c[0] + (now() - c[1]) * rate)
		c[1] = now()
		return c

	# PURR_PACKET_BYTES, and the limits of engine/src/packets.h
	func send(from: int, packet: MatchPacket, to: Variant) -> bool:
		var one := _may([from, packet.get_script()], 60.0, 15.0)
		var all := _may(from, 240.0, 60.0)
		if packet.data.size() > 510 or one[0] < 1.0 or all[0] < 1.0:
			refused += 1
			return false
		one[0] -= 1.0
		all[0] -= 1.0
		sent[from] = sent.get(from, 0) + 1
		if from == liar and packet is CheetahMultiplayerPeer._State:
			packet.data.encode_u32(4, 999)
			packet.data.encode_u32(8, liar)
		for player: int in present:
			if player == from or to is Array and not player in to:
				continue
			if rng.randf() >= loss:
				flying.append([now() + 0.02 + rng.randf() * 0.03, player, from, packet.data.duplicate(), packet.get_script()])
		return true

	func step() -> void:
		var later := []
		var come := []
		for one: Array in flying:
			(later if one[0] > now() else come).append(one)
		flying = later
		for one: Array in come:
			if one[1] in present and one[2] in present and ends.has(one[1]):
				ends[one[1]].take(one[2], one[3], one[4])


class _Peer extends CheetahMultiplayerPeer:
	var wire: Wire
	var number := 0
	var came := Callable()   # Called as pieces of an RPC did

	func _hook() -> void:
		pass

	func _players() -> Array[int]:
		return wire.present if number in wire.present else ([] as Array[int])

	func _player() -> int:
		return number

	func take(from: int, data: PackedByteArray, of: Script) -> void:
		var packet: MatchPacket = of.new()
		packet.data = data
		if of == _State:
			_hear_state(from, packet)
		elif of == _Pieces:
			_hear_pieces(from, packet)
			if came.is_valid():
				came.call()
		else:
			_hear_loose(from, packet)


var wire := Wire.new()
var games := {}      # player -> its Game
var failures := 0


func _initialize() -> void:
	wire.rng.seed = 11
	process_frame.connect(func() -> void: wire.step())   # After Godot polled its multiplayer, as the match's packets come
	run()


func check(what: String, ok: bool, saw: Variant = "") -> void:
	if ok:
		print("ok: ", what, " ", saw)
	else:
		failures += 1
		printerr("FAIL: %s: %s" % [what, saw])


# Until it holds, for as long as it takes to say it doesn't
func until(holds: Callable, seconds := 10.0) -> bool:
	var end := wire.now() + seconds
	while not holds.call():
		if wire.now() > end:
			return false
		await process_frame
	return true


func enter(player: int, peer := true) -> Game:
	var machine := Node.new()
	machine.name = "Machine%d" % player
	root.add_child(machine)
	set_multiplayer(SceneMultiplayer.new(), machine.get_path())
	var game := Game.new()
	game.name = "Game"
	machine.add_child(game)
	games[player] = game
	wire.present.append(player)
	wire.present.sort()
	if peer:
		set_peer(player)
	return game


func set_peer(player: int) -> void:
	var made := _Peer.new()
	made.wire = wire
	made.number = player
	made._passes_on = func(packet: MatchPacket, to: Variant) -> bool: return wire.send(player, packet, to)
	wire.ends[player] = made
	made._entered()
	games[player].multiplayer.multiplayer_peer = made


func leave(player: int) -> void:
	wire.present.erase(player)
	wire.ends.erase(player)
	games[player].get_parent().free()
	games.erase(player)


func all(holds: Callable) -> Callable:
	return func() -> bool: return games.values().all(holds)


func ids() -> Dictionary:
	var now := {}
	for player: int in games:
		now[player] = [games[player].multiplayer.get_unique_id(), Array(games[player].multiplayer.get_peers())]
	return now


func clear() -> void:
	for game: Game in games.values():
		game.heard.clear()
		game.events.clear()


func run() -> void:
	await process_frame
	# One player alone is the server
	var one := enter(1)
	await until(func() -> bool: return one.multiplayer.is_server() and one.multiplayer.multiplayer_peer.get_connection_status() == 2)
	one.chat.rpc("alone")
	check("a player alone is the server, and hears itself", one.multiplayer.is_server() and one.heard == [[1, "alone"]], one.heard)

	var two := enter(2)
	var three := enter(3)
	check("everyone meets", await until(all(func(game: Game) -> bool: return game.multiplayer.get_peers().size() == 2)), ids())
	check("peer IDs are player numbers", ids().keys().all(func(player: int) -> bool: return ids()[player][0] == player), ids())
	check("a guest hears of the server first", two.events.slice(0, 2) == ["to server", "peer 1"], two.events)
	clear()

	for i in 60:
		two.chat.rpc(str(i))
	await until(all(func(game: Game) -> bool: return game.heard.size() == 60))
	check("60 RPCs come once and in order", games.values().all(func(game: Game) -> bool:
		return game.heard.size() == 60 and range(60).all(func(i: int) -> bool: return game.heard[i] == [2, str(i)])), one.heard.size())
	clear()

	var bytes := PackedByteArray()
	bytes.resize(20000)
	for i in bytes.size():
		bytes[i] = i * 7 % 251
	var began := wire.now()
	three.big.rpc(bytes)
	await until(func() -> bool: return one.heard.size() == 1 and two.heard.size() == 1)
	check("20 KB come whole to everyone", one.heard == [[3, bytes]] and two.heard == [[3, bytes]], "%.2f s" % (wire.now() - began))
	clear()

	three.start.rpc(9)
	three.set_ready.rpc_id(1)
	two.set_ready.rpc_id(1)
	await until(func() -> bool: return two.heard.size() == 2 and three.heard.size() == 2)
	check("the server hears who is ready and tells all, and a guest can't", two.heard == [["start", 1], ["start", 2]] and three.heard == two.heard, two.heard)
	clear()

	for i in 60:
		two.cursor.rpc(i)
		await process_frame
		await create_timer(0.02).timeout
	await until(func() -> bool: return false, 0.2)
	var numbers := one.heard.map(func(said: Array) -> int: return said[1])
	var sorted := numbers.duplicate()
	sorted.sort()
	check("unreliable_ordered RPCs come in order, some lost", numbers.size() > 25 and numbers.size() < 60 and numbers == sorted, numbers.size())
	clear()
	# Three in one frame, to one player and to the other in turns: what's to the same players goes together
	wire.loss = 0.0
	for i in 20:
		for part in 3:
			two.cursor.rpc_id(1, i * 3 + part)
			two.cursor.rpc_id(3, 100 + i * 3 + part)
		await until(func() -> bool: return false, 0.08)
	await until(func() -> bool: return false, 0.2)
	check("many small unreliable RPCs share packets", one.heard.map(func(said: Array) -> int: return said[1]) == range(60) and three.heard.map(func(said: Array) -> int: return said[1]) == range(100, 160), [one.heard.size(), three.heard.size()])
	wire.loss = LOSS
	clear()

	one.score = 5
	one.spawn(42)
	check("MultiplayerSpawner and MultiplayerSynchronizer", await until(func() -> bool: return two.score == 5 and three.score == 5 and two.spawned() == [42] and three.spawned() == [42]), [two.spawned(), two.score])
	var four := enter(4)
	check("who comes later gets both", await until(func() -> bool: return four.score == 5 and four.spawned() == [42]), [four.spawned(), four.score])
	await until(all(func(game: Game) -> bool: return game.multiplayer.get_peers().size() == 3))
	clear()

	leave(3)
	check("who leaves is gone, and nobody else", await until(all(func(game: Game) -> bool: return game.multiplayer.get_peers().size() == 2)) and two.events == ["peer 3 gone"], two.events)
	clear()

	# The server leaves
	leave(1)
	await until(all(func(game: Game) -> bool: return game.multiplayer.get_peers().size() == 1))
	check("the lowest number left is the server then", two.multiplayer.is_server() and four.multiplayer.get_unique_id() == 4 and Array(four.multiplayer.get_peers()) == [1], ids())
	check("and Godot said so", four.events == ["no server", "to server", "peer 1"], four.events)
	clear()
	four.set_ready.rpc_id(1)
	check("RPCs go on", await until(func() -> bool: return four.heard == [["start", 1]]), four.heard)
	clear()

	# The first player comes back: the server stays who it is
	one = enter(1)
	await until(all(func(game: Game) -> bool: return game.multiplayer.get_peers().size() == 2))
	check("a player 1 who isn't the server has the server's number", two.multiplayer.is_server() and one.multiplayer.get_unique_id() == 2 and not one.multiplayer.is_server() and four.events == ["peer 2"], [ids(), four.events])
	var peer: CheetahMultiplayerPeer = four.multiplayer.multiplayer_peer
	check("IDs and players", peer.get_player(1) == 2 and peer.get_player(2) == 1 and peer.get_player(4) == 4 and peer.get_player(9) == 0 and peer.get_peer_id(1) == 2 and peer.get_peer_id(2) == 1)
	peer = null
	clear()

	# A machine takes its peer away and sets another
	wire.loss = 0.0   # Its goodbye goes twice, and both can be lost
	four.multiplayer.multiplayer_peer = null
	wire.ends.erase(4)
	check("a peer that's taken away is gone at once", await until(func() -> bool: return one.events == ["peer 4 gone"] and two.events == ["peer 4 gone"], 2.0), [one.events, two.events])
	wire.loss = LOSS
	clear()
	set_peer(4)
	await until(all(func(game: Game) -> bool: return game.multiplayer.get_peers().size() == 2))
	four.chat.rpc("again")
	check("and another one connects", await until(all(func(game: Game) -> bool: return game.heard == [[4, "again"]])), [one.heard, two.heard])
	clear()

	# The server sends one away
	wire.loss = 0.0
	two.multiplayer.multiplayer_peer.disconnect_peer(4)
	await until(func() -> bool: return four.events.has("no server"))
	check("a peer the server disconnects is out", four.events == ["no server"] and four.multiplayer.multiplayer_peer.get_connection_status() == 0 and two.multiplayer.get_peers() == PackedInt32Array([2]), [four.events, ids()])

	check("and the others hear it left", await until(func() -> bool: return not 4 in one.multiplayer.get_peers(), 2.0), ids())
	wire.loss = LOSS

	# Someone claims to be the server while it's there
	wire.ends.erase(4)
	four = enter(3)
	await until(func() -> bool: return four.events.has("peer 2") and two.events.has("peer 3"))
	clear()
	wire.liar = 1
	await until(func() -> bool: return false, 1.5)
	check("nobody makes themselves the server", two.multiplayer.is_server() and four.multiplayer.get_unique_id() == 3 and four.events.is_empty() and two.events.is_empty(), [ids(), two.events, four.events])
	wire.liar = 0
	while not games.is_empty():
		leave(games.keys()[0])
	wire.flying.clear()

	# Everyone sets it in the same moment of a match that runs: they agree on one
	for player in [5, 6, 7, 8]:
		enter(player, false)
	for player in [8, 6, 5, 7]:
		set_peer(player)
	check("four who begin at once agree", await until(all(func(game: Game) -> bool: return game.multiplayer.get_peers().size() == 3)) and games[5].multiplayer.is_server(), ids())
	enter(9, false)   # It never sets one
	enter(10)
	check("a machine without one holds nobody up", await until(func() -> bool: return games[10].multiplayer.get_peers().size() == 4), ids())
	games[8].multiplayer.multiplayer_peer.refuse_new_connections = true
	games[5].multiplayer.multiplayer_peer.refuse_new_connections = true
	var late := enter(11)
	check("a server that takes nobody more says so", await until(func() -> bool: return late.events == ["failed"]), late.events)
	check("the match let every packet through", wire.refused == 0, "%d refused, %s sent" % [wire.refused, wire.sent])
	while not games.is_empty():
		leave(games.keys()[0])
	wire.ends.clear()
	await process_frame
	# What's said goes at the end of its frame, and what came is heard at the end of the one it came in: a frame each more
	# is 50 ms of a round trip
	wire = Wire.new()
	wire.loss = 0.0
	var here := Game.new()
	here.name = "Game"
	root.add_child(here)
	games[1] = here
	wire.present.append(1)
	set_peer(1)
	var there := enter(2)
	await until(func() -> bool: return here.multiplayer.get_peers().size() == 1 and there.multiplayer.get_peers().size() == 1)
	await until(func() -> bool: return false, 1.0)
	here.get_node("Synchronizer").replication_interval = 100.0   # Else it says something each frame, and the RPC waits its turn
	await until(func() -> bool: return false, 0.3)
	for how: Array in [["reliable", here.chat.rpc, "a"], ["unreliable", here.cursor.rpc, 1]]:
		var before := [0]
		var after := [0]
		(func() -> void:
			before[0] = wire.sent[1]
			how[1].call(how[2])
			(func() -> void: after[0] = wire.sent[1]).call_deferred()).call_deferred()
		await until(func() -> bool: return after[0] > 0, 1.0)
		check("%s RPC goes in its own frame" % how[0], after[0] == before[0] + 1, [before[0], after[0]])
	await until(func() -> bool: return false, 0.3)
	clear()
	there.chat.rpc("b")
	var came := [-1, -1]
	wire.ends[1].came = func() -> void:
		(func() -> void: came[0] = here.heard.size()).call_deferred()
	await until(func() -> bool: return came[0] >= 0, 1.0)
	check("an RPC is heard in the frame it came in", came[0] == 1, came)
	wire.ends[1].came = Callable()
	# More than the peer can send is said, with what to do, and less than that isn't
	var said := []
	wire.ends[1]._warns = func(text: String) -> void: said.append(text)
	check("a game that sends little hears no warning", not await until(func() -> bool: return not said.is_empty(), 1.5), said)
	var full := "x".repeat(450)
	for i in 100:
		here.loud.rpc(full)
	check("nor one that did once", not await until(func() -> bool: return not said.is_empty(), 1.5), said)
	await until(func() -> bool:
		for i in 3:
			here.loud.rpc(full)
		return not said.is_empty(), 6.0)
	check("one that sends too much is told once", said.size() == 1 and "unreliable RPCs were dropped" in said[0] and "replication_interval" in said[0], said)
	leave(2)
	here.multiplayer.multiplayer_peer = null
	games.clear()
	wire.ends.clear()
	here.free()
	await process_frame

	# A game that quits in a match with its peer set: run.cmake fails on the errors that would say
	var last := CheetahMultiplayerPeer.new()
	last._me = 1
	last._links[2] = CheetahMultiplayerPeer._Link.new()
	get_multiplayer().multiplayer_peer = last
	quit(1 if failures > 0 else 0)
