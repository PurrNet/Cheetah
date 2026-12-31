## What a game writes for Godot's own multiplayer, with nothing of Cheetah's in it: a chat, who is ready, a cursor, a
## spawner and a synchronizer. peer_cases.gd has one on each of its machines
extends Node

var heard := []     # What each RPC said here
var events := []    # What Godot said of who is connected
var ready_players := {}
var score := 0


func _init() -> void:
	var spawns := Node.new()
	spawns.name = "Spawns"
	add_child(spawns)
	var spawner := MultiplayerSpawner.new()
	spawner.name = "Spawner"
	spawner.spawn_path = ^"../Spawns"
	spawner.spawn_function = func(number: int) -> Node:
		var made := Node.new()
		made.set_meta(&"number", number)
		return made
	add_child(spawner)
	var synchronizer := MultiplayerSynchronizer.new()
	synchronizer.name = "Synchronizer"
	synchronizer.replication_config = SceneReplicationConfig.new()
	synchronizer.replication_config.add_property(^".:score")
	add_child(synchronizer)


func _enter_tree() -> void:
	multiplayer.connected_to_server.connect(func() -> void: events.append("to server"))
	multiplayer.server_disconnected.connect(func() -> void: events.append("no server"))
	multiplayer.connection_failed.connect(func() -> void: events.append("failed"))
	multiplayer.peer_connected.connect(func(id: int) -> void: events.append("peer %d" % id))
	multiplayer.peer_disconnected.connect(func(id: int) -> void: events.append("peer %d gone" % id))


func spawn(number: int) -> void:
	($Spawner as MultiplayerSpawner).spawn(number)


func spawned() -> Array:
	return $Spawns.get_children().map(func(made: Node) -> int: return made.get_meta(&"number"))


@rpc("any_peer", "call_local")
func chat(text: String) -> void:
	heard.append([multiplayer.get_remote_sender_id(), text])


@rpc("any_peer")
func big(bytes: PackedByteArray) -> void:
	heard.append([multiplayer.get_remote_sender_id(), bytes])


@rpc("any_peer", "call_local")
func set_ready() -> void:
	ready_players[multiplayer.get_remote_sender_id()] = true
	start.rpc(ready_players.size())


@rpc
func start(count: int) -> void:
	heard.append(["start", count])


@rpc("any_peer", "unreliable_ordered")
func cursor(number: int) -> void:
	heard.append([multiplayer.get_remote_sender_id(), number])


@rpc("any_peer", "unreliable")
func loud(_text: String) -> void:
	pass


@rpc("any_peer", "unreliable")
func told(number: int, _text: String) -> void:
	heard.append([multiplayer.get_remote_sender_id(), number])


@rpc("any_peer", "unreliable")
func said_at(frame: int) -> void:
	heard.append([multiplayer.get_remote_sender_id(), Engine.get_process_frames() - frame])


@rpc("any_peer", "reliable", "call_remote", 3)
func file(bytes: PackedByteArray) -> void:
	heard.append([multiplayer.get_remote_sender_id(), bytes.size()])
