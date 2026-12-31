## Packets between players' machines (Session.send_packet, runtime/purr_packets.gd) with no match: two machines' registries
## with a stand-in for the simulation between them, which hands on what purr_embed_send_packet would. What a class may hold
## comes back as it was, a class that can't be one says why, and bytes nobody wrote are dropped.
##   godot --headless --path <project> --script res://tests/packets_cases.gd
extends SceneTree

const Packets = preload("res://addons/purr/runtime/purr_packets.gd")

enum Mode { OPEN, TEAM = 5 }


class Heard extends Logger:
	var said: Array[String] = []

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String, _editor_notify: bool,
			_error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		said.append(rationale if rationale != "" else code)


# What the extension's packet methods do, over an array
class Wire extends RefCounted:
	var place := 0
	var others := []   # (of Wires: a class that names itself in its fields is never let go)
	var hears := PackedInt32Array()
	var came: Array[Array] = []
	var names := {}
	var last := ""
	var sent := PackedByteArray()

	func packet_type(name: String, shape: String) -> int:
		var type := hash(name + "\n" + shape) | 1
		names[type] = [name, shape]
		return type

	func hear_packets(types: PackedInt32Array) -> bool:
		hears = types
		return true

	func send_packet(type: int, everyone: bool, players: PackedInt32Array, bytes: PackedByteArray) -> bool:
		sent = bytes
		if bytes.size() > 512:
			return false
		for other in others:
			if everyone or players.has(other.place):
				for one in other.hears:
					if one & 0xffffffff == type:
						other.came.append([place, type, bytes])
		return true

	func packet_next() -> Array:
		return came.pop_front() if not came.is_empty() else []

	func last_error() -> String:
		return last


class Machine extends Node:
	var simulation := Wire.new()
	var schema: Variant = {} # The game is loaded
	var _packets := Packets.new(self)
	var nodes := {}

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE:
			_packets.free()

	func _flush_soon() -> void:
		pass

	func _node_of_ids(birth: int, lineage: int) -> Node:
		return nodes.get([birth, lineage])

	func _entity_of_node(node: Node) -> Dictionary:
		for key in nodes:
			if nodes[key] == node:
				return {"birth": key[0], "lineage": key[1]}
		return {}


class Slot:
	var item := 0
	var tags: Array[String] = []
	var _kept := 3


class Everything extends MatchPacket:
	var yes: bool
	var small: int
	var large: int
	var real: float
	var text: String
	var name_: StringName
	var path: NodePath
	var mode: Mode
	var at: Vector3
	var cell: Vector2i
	var color: Color
	var where: Transform3D
	var data: PackedByteArray
	var steps: PackedInt32Array
	var points: PackedVector3Array
	var words: PackedStringArray
	var numbers: Array[int]
	var slots: Array[Slot]
	var loose: Array
	var named: Dictionary[String, int]
	var any: Variant
	var slot := Slot.new()
	var none := Slot.new()
	var node: Node3D
	var _private := 1


class Voice extends MatchPacket:
	var sequence: int
	var data: PackedByteArray


class Chain extends MatchPacket:
	var first: PacketsLink


class Listed extends MatchPacket:
	var items: Array


class Bare extends MatchPacket:
	pass


class Unsaid extends MatchPacket:
	var slot: Slot


class Pictured extends MatchPacket:
	var picture: Texture2D


class Called extends MatchPacket:
	var what: Callable


class Needing extends MatchPacket:
	var number: int

	func _init(number_: int) -> void:
		number = number_


class Plain:
	var number: int


var heard := Heard.new()
var failed := false
var checks := 0
var one := Machine.new()
var two := Machine.new()
var got: Array = []


func check(good: bool, what: String) -> void:
	checks += 1
	if not good:
		printerr("FAIL: " + what)
		failed = true


func says(what: String, line: Callable, words: Array) -> void:
	heard.said.clear()
	line.call()
	check(heard.said.size() == 1 and words.all(func(word: String) -> bool: return heard.said[0].contains(word)), "%s said %s" % [what, heard.said])


func hear(sender: int, packet: MatchPacket) -> void:
	got.append([sender, packet])


func sent(packet: MatchPacket, to: Variant = &"everyone") -> Array:
	got = []
	check(one._packets.send(packet, to), "it was sent")
	two._packets.frame()
	return got


func _initialize() -> void:
	OS.add_logger(heard)
	for machine: Machine in [one, two]:
		machine._packets.begin()
	one.simulation.place = 1
	two.simulation.place = 2
	one.simulation.others = [two.simulation]
	two.simulation.others = [one.simulation]
	_everything()
	_rules()
	_refusals()
	_strangers()
	check(heard.said.is_empty(), "said beside what was asked: %s" % [heard.said])
	one.simulation.others = []
	two.simulation.others = []
	one.free()
	two.free()
	print("%s: %d checks of the packets between machines" % ["FAILED" if failed else "ok", checks])
	quit(1 if failed else 0)


func _everything() -> void:
	var here := Node3D.new()
	var there := Node3D.new()
	one.nodes = {[7, 1 << 40]: here}
	two.nodes = {[7, 1 << 40]: there}
	two._packets.subscribe(Everything, hear)
	two._packets.frame()
	var packet := Everything.new()
	packet.yes = true
	packet.small = -3
	packet.large = -9223372036854775808
	packet.real = 0.1
	packet.text = "héllo 猫"
	packet.name_ = &"name"
	packet.path = ^"A/B:c"
	packet.mode = Mode.TEAM
	packet.at = Vector3(1, -2.5, 3)
	packet.cell = Vector2i(-4, 5)
	packet.color = Color(0.1, 0.2, 0.3, 0.4)
	packet.where = Transform3D(Basis(Vector3.UP, 1.0), Vector3(4, 5, 6))
	packet.data = PackedByteArray([0, 255, 7])
	packet.steps = PackedInt32Array([1, -2])
	packet.points = PackedVector3Array([Vector3.ONE, Vector3.UP])
	packet.words = PackedStringArray(["a", ""])
	packet.numbers = [1, 200, -30000]
	packet.slots = [Slot.new(), null]
	packet.slots[0].item = 9
	packet.slots[0].tags = ["x", "yy"]
	packet.loose = [1, "two", 3.5, Vector2(1, 2), [4, null], {"k": true}, [5, 6] as Array[int], PackedByteArray([1])]
	packet.named = {"gold": 5}
	packet.any = {1: here}
	packet.slot.item = 4
	packet.slot._kept = 8
	packet.none = null
	packet.node = here
	packet._private = 2
	var all := sent(packet)
	check(all.size() == 1 and all[0][0] == 1 and all[0][1] is Everything, "one came, from who sent it")
	if all.is_empty():
		return
	var back: Everything = all[0][1]
	for field in ["yes", "small", "large", "real", "text", "name_", "path", "mode", "at", "cell", "color", "where", "data", "steps", "points",
			"words", "numbers", "loose", "named"]:
		check(typeof(back.get(field)) == typeof(packet.get(field)) and back.get(field) == packet.get(field), "%s came as %s" % [field, back.get(field)])
	check(back.numbers.get_typed_builtin() == TYPE_INT and back.loose[6].get_typed_builtin() == TYPE_INT, "a list of numbers is one there")
	check(back.slots.size() == 2 and back.slots[0].item == 9 and back.slots[0].tags == ["x", "yy"] and back.slots[1] == null, "a list of objects")
	check(back.slot.item == 4 and back.slot._kept == 3 and back._private == 1, "a field with a _ stays here")
	check(back.none == null, "null is null")
	check(back.node == there and back.any == {1: there}, "a node is the one there")
	packet.node = null
	check(sent(packet)[0][1].node == null, "...and null is null")
	packet.node = here
	two.nodes = {[7, 1 << 40]: Node2D.new()}
	check(sent(packet)[0][1].node == null, "...null where it's of another class")
	two.nodes[[7, 1 << 40]].free()
	two.nodes = {}
	check(sent(packet)[0][1].node == null, "...or isn't there")
	two._packets.unsubscribe(Everything, hear)
	here.free()
	there.free()


func _rules() -> void:
	var frame := Voice.new()
	frame.sequence = 5
	frame.data.resize(100)
	check(sent(frame).is_empty(), "what isn't subscribed to isn't heard")
	two._packets.subscribe(Voice, hear)
	two._packets.frame()
	check(sent(frame).size() == 1, "what is, is")
	check(one.simulation.sent.size() == 102, "a voice's frame takes 2 bytes beside its sound, not %d" % (one.simulation.sent.size() - 100))
	check(sent(frame, 2).size() == 1 and sent(frame, [2, 3]).size() == 1 and sent(frame, PackedInt32Array([2])).size() == 1, "to a player, or several")
	check(sent(frame, []).is_empty() and sent(frame, 3).is_empty(), "nobody is nobody")
	check(sent(Bare.new()).is_empty(), "one with no fields can be sent")
	# A handler that ends its own subscription, and one whose node goes
	var last := []
	var once := func(_sender: int, _frame: Voice) -> void: last.append(1)
	two._packets.subscribe(Voice, once)
	sent(frame)
	two._packets.unsubscribe(Voice, once)
	sent(frame)
	check(last.size() == 1, "no more after unsubscribe")
	var gone := Machine.new()
	two._packets.subscribe(Voice, Callable(gone, &"set_name"))
	gone.free()
	check(sent(frame).size() == 1, "a freed node's handler is left out")
	check(two._packets._kinds[Voice].handlers.size() == 1, "...from then on")
	# Another match of the same machine is another run, which is told again what's heard
	two._packets.end()
	check(sent(frame).is_empty(), "nothing is heard without a match")
	two.simulation.hears = PackedInt32Array()
	two._packets.begin()
	two._packets.frame()
	check(sent(frame).size() == 1, "...and all is again in the next")
	two._packets.unsubscribe(Voice, hear)
	two._packets.frame()
	check(two.simulation.hears.is_empty(), "nothing is asked for once nobody hears")
	# One that holds itself
	two._packets.subscribe(Chain, hear)
	two._packets.frame()
	var chain := Chain.new()
	chain.first = PacketsLink.new(5)
	chain.first.next = PacketsLink.new(6)
	var came := sent(chain)
	check(came.size() == 1 and came[0][1].first.next.number == 6 and came[0][1].first.next.next == null, "an object that holds one of its class")


func _refusals() -> void:
	var frame := Voice.new()
	says("null", func(): one._packets.send(null, &"everyone"), ["null instead of a packet"])
	says("nobody", func(): one._packets.send(frame, 0), ["Session.send_packet: the player is nobody", "Voice", "Session.players"])
	says("...said once in a while", func(): one._packets.send(frame, 0); one._packets.send(frame, null), ["null, which is no player"])
	check(not one._packets.send(frame, 0), "a send to nobody is false")
	says("no match", func(): one._packets.end(); one._packets.send(frame, &"everyone"); one._packets.begin(), ["in no match", "Session.connected"])
	var chain := Chain.new()
	chain.first = PacketsLink.new(1)
	chain.first.next = chain.first
	says("a chain with no end", func(): one._packets.send(chain, &"everyone"), ["nested more than 16 levels deep"])
	chain.first.next = null
	var listed := Listed.new()
	listed.items = [NAN]
	says("no number", func(): one._packets.send(listed, &"everyone"), ["NaN or infinite"])
	one._packets._kinds.clear()
	listed.items = [Slot.new()]
	says("an object nothing says the class of", func(): one._packets.send(listed, &"everyone"), ["doesn't say its class", "Array[Slot]"])
	one._packets._kinds.clear()
	var stray := Node.new()
	stray.name = "Stray"
	listed.items = [stray]
	says("a node outside the match", func(): one._packets.send(listed, &"everyone"), ["the node Stray, which isn't in the match"])
	one._packets._kinds.clear()
	stray.free()
	says("a freed node", func(): one._packets.send(listed, &"everyone"), ["a node that was freed"])
	says("no packet", func(): two._packets.subscribe(Plain, hear), ["extends MatchPacket", "Session.subscribe(VoiceFrame, _heard)"])
	says("a class said by nothing", func(): two._packets.subscribe(Unsaid, hear), ["Unsaid", ".slot", "Slot.new()"])
	says("a picture", func(): two._packets.subscribe(Pictured, hear), [".picture is a Texture2D", "resource_path"])
	says("a function", func(): two._packets.subscribe(Called, hear), [".what is a Callable"])
	says("a class that needs arguments", func(): two._packets.subscribe(Needing, hear), ["needs arguments", "default"])
	check(one._packets.send(Needing.new(3), &"everyone"), "...which can be sent, as one says where its class is")
	says("no function", func(): two._packets.subscribe(Voice, Callable()), ["can't call", "func _heard(sender: int"])
	two._packets.subscribe(Voice, hear)
	says("twice", func(): two._packets.subscribe(Voice, hear), ["already calls"])
	two._packets.unsubscribe(Voice, hear)
	says("one that wasn't", func(): two._packets.unsubscribe(Voice, hear), ["wasn't subscribed"])
	var thread := Thread.new()
	says("another thread", func():
		thread.start(func() -> bool: return one._packets.send(frame, &"everyone"))
		check(not thread.wait_to_finish(), "it isn't sent from one"), ["main thread", "call_deferred"])
	heard.said.clear()


# Bytes another player's changed game sends: read as nothing, with no error of Godot's
func _strangers() -> void:
	two._packets.subscribe(Everything, hear)
	two._packets.subscribe(Listed, hear)
	two._packets.frame()
	var listed := Listed.new()
	listed.items = [1, "two", [3.5, [4] as Array[int]], {"k": Vector3.ONE}, PackedVector2Array([Vector2.ONE])]
	check(sent(listed).size() == 1, "one as it was written is heard")
	var good := one.simulation.sent
	var listed_type := 0
	for type: int in two.simulation.names:
		if two.simulation.names[type][0].ends_with("Listed"):
			listed_type = type
	got = []
	for size in good.size():   # Cut short, and with more than there was
		two.simulation.came.append([1, listed_type, good.slice(0, size)])
	two.simulation.came.append([1, listed_type, good + PackedByteArray([0])])
	two.simulation.came.append([1, 12345, good])
	two._packets.frame()
	check(got.is_empty(), "a part of one is none")
	var random := RandomNumberGenerator.new()
	random.seed = 11
	for i in 6000:
		var bytes := good.duplicate()
		if i % 3 == 0:
			bytes.resize(random.randi_range(0, 60))
			for at in bytes.size():
				bytes[at] = random.randi() & 0xff if random.randf() < 0.5 else random.randi_range(0, 40)
		else:
			bytes[random.randi_range(0, bytes.size() - 1)] = random.randi() & 0xff
		two.simulation.came.append([1, two._packets._hears.keys()[i % two._packets._hears.size()], bytes])
	two._packets.frame()
	# (what isn't text is said by Godot itself, and nothing else is)
	heard.said = heard.said.filter(func(line: String) -> bool: return not line.to_lower().contains("unicode") and not line.contains("UTF-8"))
	check(heard.said.is_empty(), "random bytes said %s" % [heard.said.slice(0, 5)])
	heard.said.clear()
