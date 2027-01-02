## purr_godot_aim's second run: a player whose ticks take most of their time (burn/) is in a match on Godot's UDP
## (slow_client.gd, a second Godot) and taps T now and then, let go of again before its runner reads anything. This
## process hosts, and passes the player's datagrams on to its own match, so it knows when each came. A tap of a frame whose
## ticks take long has to be here before that frame is over, as the player's inputs go out before its ticks run, and none
## is in the match twice.
extends SceneTree

const AimHost := preload("res://tests/aim/aim_host.gd")
const PORT := 45884
const DOOR := 45885   # where the player joins
const RESULT := "user://slow_client.json"
const LIMIT_MS := 60000
const BURN := "14"   # of the 16.7 a tick has

var opened := false
var client := -1
var look := Look.new()
var door := PacketPeerUDP.new()
var inside := PacketPeerUDP.new()
var came := PackedFloat64Array()   # When each of the player's taps was first in a datagram of its
var heard := 0                     # ...and how many its Aimer has here


## The player's yaw from its tap `n` on, as its bytes. The first and the last bit differ from the one's before, so an input
## has all 32 as they are (purr_bits_put_changed_xor), at any bit of its datagram
static func mark(n: int) -> PackedByteArray:
	var bytes := PackedByteArray([0, 0, 0, 0])
	bytes.encode_u32(0, (0xC49A5201 if n % 2 == 0 else 0x3E2B4C00) + n * 0x1230)
	return bytes


static func _bits(bytes: PackedByteArray) -> String:
	var bits := ""
	for b in bytes:
		for i in 8:
			bits += "1" if b >> i & 1 else "0"
	return bits


# The player's datagrams to the match, before the runner's frame reads them, and the match's to the player
func _pass_on() -> void:
	while door.get_available_packet_count() > 0:
		var data := door.get_packet()
		door.set_dest_address(door.get_packet_ip(), door.get_packet_port())
		inside.put_packet(data)
		var at := now_ms()
		if _bits(data).contains(_bits(mark(came.size()))):
			came.append(at)
	while inside.get_available_packet_count() > 0:
		door.put_packet(inside.get_packet())


static func now_ms() -> float:
	return Time.get_unix_time_from_system() * 1000.0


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
	_pass_on()
	AimHost.give(runner, look, float(Time.get_ticks_msec() / 100 % 2), true)   # Another ten times a second: the player runs its ticks again
	if not opened and runner.simulation and runner.packet and runner.packet.tick > 5:
		runner.bind_address = "127.0.0.1"
		runner.godot_network = true
		if not runner.request(PurrRunner.Request.OPEN, "", PORT):
			return _finish(["the host couldn't open its match: the error above says why"])
		if door.bind(DOOR, "127.0.0.1") != OK or inside.connect_to_host("127.0.0.1", PORT) != OK:
			return _finish(["port %d of this machine is taken" % DOOR])
		opened = true
	if opened and client < 0 and runner.status.get("open", false):
		OS.set_environment("PURR_TEST_BURN", BURN)
		client = OS.create_process(OS.get_executable_path(), ["--headless", "--path",
			ProjectSettings.globalize_path("res://"), "--script", "res://tests/slow/slow_client.gd", "--", str(DOOR)])
		OS.unset_environment("PURR_TEST_BURN")
		if client < 0:
			return _finish(["couldn't start the second Godot"])
	for a: Aimer in Simulated.find_all(Aimer):
		if not a.is_owner:
			heard = maxi(heard, a.keyed)
	if FileAccess.file_exists(RESULT) and FileAccess.get_file_as_string(RESULT).ends_with("}"):   # (else it is being written)
		var r = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
		if typeof(r) == TYPE_DICTIONARY:
			return _judge(r)
	if Time.get_ticks_msec() > LIMIT_MS:
		return _finish(["the client said nothing in %d ms" % LIMIT_MS])
	return false


func _judge(r: Dictionary) -> bool:
	if r.failure != "":
		return _finish(["client: " + r.failure])
	if came.size() != r.taps.size():
		return _finish(["the player tapped T %d times, and %d came" % [r.taps.size(), came.size()]])
	var long := 0
	var first := 0
	var said := PackedStringArray()
	for i in came.size():
		var took: float = r.taps[i][1] - r.taps[i][0]
		if took < 50.0:
			continue
		long += 1
		first += int(came[i] < r.taps[i][1])
		said.append("%d of %d ms" % [came[i] - r.taps[i][0], took])
	var all := "%d of %d taps in long frames came before the frame was over: %s" % [first, long, ", ".join(said)]
	if heard > came.size() or heard < came.size() - 2:   # (One can come too late on a machine this busy)
		return _finish(["the player tapped T %d times, and the host's match has %d. %s" % [came.size(), heard, all]])
	return _finish([] if long >= 5 and first * 2 > long else [all], "ok: " + all)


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
