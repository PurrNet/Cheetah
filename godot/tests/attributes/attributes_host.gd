## purr_godot_attributes: what `#@...` above a function runs, on two machines with no window. This process opens the rig's
## match on Godot's UDP (127.0.0.1) and starts a second Godot (attributes_client.gd) that joins it. Each player gets a
## racer (racer.gd), turns it, shoots twice and names it. On both machines the match must have run each function its
## attributes give it, the racer's tick in the order `@after` says; this machine what `@local` says, as predicted and once
## the server confirmed it, in the racer, in its component and for the whole match's signals; a command only what its
## `@with_ownership` allows, and `@sender` must be who sent it. A node the match removed hears nothing more. Of the drones
## and the beacons the client predicts the ones `#@should_predict` says yes to for its player, and no other.
extends SceneTree

const PORT := 45883
const RESULT := "user://attributes_client.json"
const LIMIT_MS := 30000
# Not by its class: this script is compiled before the autoloads are there, and the rig's name one
const RACER := "res://tests/attributes/racer.gd"

var opened := false
var client := -1
var mine_ok := ""
var hand := Hand.new()


## What a player does here once both racers are in the match: a turn, two shots, a name, and one that isn't theirs to give
class Hand:
	var look := MarkedLook.new()
	var sent := false
	var presses := 0
	var pressed_at := -100

	func play(runner: PurrRunner, yaw: float, called: String) -> void:
		runner.get_viewport().get_camera_3d().position.x = -5.0 * signf(yaw)   # which beacon is on this player's side
		var racers := Simulated.find_all(load(RACER))
		if racers.size() != 2 or runner.packet == null:
			return
		look.yaw = yaw
		if presses < 4 and runner.packet.tick > pressed_at + 12:   # down, up, down, up
			pressed_at = runner.packet.tick
			look.fire = presses % 2 == 0
			presses += 1
		if not runner.set_input(look):
			printerr("FAIL: Purr.set_input said no")
		if not sent:
			sent = true
			for r: Node in racers:
				Simulated.send_command(r.rename, [called if r.is_owner else "a thief's"])
				if not r.is_owner:
					Simulated.send_command(r.claim)


func _initialize() -> void:
	DirAccess.remove_absolute(ProjectSettings.globalize_path(RESULT))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _finish(["the host's runner failed: " + runner.error])
	if not opened and runner.simulation and runner.packet and runner.packet.tick > 5:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.OPEN, "", PORT):
			return _finish(["the host couldn't open its match: the error above says why"])
		opened = true
	if opened and client < 0 and runner.status.get("open", false):
		client = OS.create_process(OS.get_executable_path(), ["--headless", "--path",
			ProjectSettings.globalize_path("res://"), "--script", "res://tests/attributes/attributes_client.gd", "--", str(PORT)])
		if client < 0:
			return _finish(["couldn't start the second Godot"])
	if client > 0:
		hand.play(runner, 1.25, "Hosta")
		var said := seen(runner, "Hosta", "Guesta", 1.25, -2.5)
		mine_ok = said if said.begins_with("ok") else ""
		if FileAccess.file_exists(RESULT) and FileAccess.get_file_as_string(RESULT).ends_with("}"):   # (else it is being written)
			var r = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
			if typeof(r) == TYPE_DICTIONARY and r.get("done", false) and (mine_ok != "" or not r.get("failures", []).is_empty()):
				var failures := []
				for f in r.get("failures", []):
					failures.append("client: " + str(f))
				return _finish(failures, "ok: two machines, each `#@...` as it says (host: %s; client: %s)" % [mine_ok, r.get("seen", "")])
		if Time.get_ticks_msec() > LIMIT_MS:
			return _finish(["not all of it came to be in %d ms; the host saw: %s" % [LIMIT_MS, said]])
	return false


## "ok ..." where the match is as it must be on this machine, else what isn't
static func seen(runner: PurrRunner, host_called: String, guest_called: String, host_yaw: float, guest_yaw: float) -> String:
	var racers := Simulated.find_all(load(RACER))
	if racers.size() != 2:
		return "%d racers, and two players are in the match" % racers.size()
	var server: bool = runner.status.get("server", false)
	var tracks := Simulated.find_all(load("res://tests/attributes/track.gd"))
	if tracks.is_empty():
		return "the track isn't in the match"
	var track: Node = tracks[0]
	if server and (track._joined.size() != 2 or track._back != [[track._joined[0], false], [track._joined[1], false]] or track._sure != track._joined):
		return "the track heard %s, %s and %s of the two who joined" % [track._joined, track._back, track._sure]
	if track.heard != 2 or track._rung != [1, 2]:
		return "the bell rang 1, then 2: the match heard %d rings, and this machine %s once confirmed" % [track.heard, track._rung]
	var apart := _apart(runner.get_tree().current_scene, server)
	if apart != "":
		return apart
	var bystander: Array = Engine.get_main_loop().get_meta(&"bystander", [])
	if bystander != [1, "gone"]:
		return "a node removed between two rings heard %s: the first, and its own end" % [bystander]
	var console: Array = Engine.get_main_loop().get_meta(&"_purr_local_commands", [])
	if console.size() != 2:
		return "this machine's console has %s: each racer's `_say_hello`, and not the removed node's" % [console]
	var said := PackedStringArray()
	for r: Node in racers:
		var hosts: bool = r.is_owner == server
		var yaw := host_yaw if hosts else guest_yaw
		var other: int = racers[1 - racers.find(r)].owner_id
		if r.steps != "turn shoot":
			return "player %d's racer ran \"%s\", and `_shoot` is after `_turn`" % [r.owner_id, r.steps]
		if r.turned != yaw or r.shots != 2 or r.hp != 6:
			return "player %d's racer is turned %s, shot %d times and has %d hp: its player turned it %s and shot twice, and it had 10" % [r.owner_id, r.turned, r.shots, r.hp, yaw]
		if r.called != (host_called if hosts else guest_called) or r.asked_by != other:
			return "player %d's racer is called \"%s\" and was asked for by %d: its player named it \"%s\", and %d asked" % [
				r.owner_id, r.called, r.asked_by, host_called if hosts else guest_called, other]
		if r._confirmed != 2 or r._flashes < 4:
			return "player %d's racer was hit twice, and this machine heard %d hits, predicted and confirmed, and %d confirmed" % [r.owner_id, r._flashes, r._confirmed]
		if r._scored_hp != [8, 6] or r._shown_hp.size() < 4 or r._shown_hp.slice(-2) != [8, 6]:
			return "player %d's racer went from 10 hp to 8 and 6, and this machine heard %s, %s confirmed" % [r.owner_id, r._shown_hp, r._scored_hp]
		if r._rung < 2:
			return "player %d's racer heard %d rings of 2" % [r.owner_id, r._rung]
		if r.tank.fuel != 2.0 or r.tank._shown != 2.0 or r.tank.leaks != 2:
			return "player %d's tank has %s, leaked %d, and this machine heard of %s" % [r.owner_id, r.tank.fuel, r.tank.leaks, r.tank._shown]
		if r.tank._sure_drips != 2 or r.tank._drips < 2 or server and r.tank._made != 1:
			return "player %d's tank heard %d of its 2 leaks, %d confirmed, and that it was made %d times" % [r.owner_id, r.tank._drips, r.tank._sure_drips, r.tank._made]
		if not console.has(r._say_hello):
			return "`#@command @dev @local` made no command of the console"
		said.append("%s turned %s" % [r.called, r.turned])
	return "ok " + ", ".join(said)


# "" where the client is ahead of the server with the drone and the beacon that are its player's, and with no other
static func _apart(rig: Node, server: bool) -> String:
	var ages := ["HostsDrone", "HostsBeacon", "GuestsDrone", "GuestsBeacon"].map(func(called: String) -> int: return rig.get_node(called).age)
	if ages[0] != ages[1] or ages[2] != ages[3] or (ages[2] != ages[0] if server else ages[2] <= ages[0]):
		return "the drones and the beacons had %s ticks, the host's two first: %s" % [ages,
			"the server has each as old as the others" if server else "the guest's two are predicted here, so older, and the host's aren't"]
	return ""


func _finish(failures: Array, ok := "") -> bool:
	if client > 0:
		OS.kill(client)
	if failures.is_empty():
		print(ok)
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return true
