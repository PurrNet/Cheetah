## What a broadcast costs with a thousand C# nodes that hear it, and that each hears what was sent. No match: the nodes
## are shown as the runner shows them, and the event is handed to the bridge as the runner hands it.
extends SceneTree

const COUNT := 1000
const TIMES := 60

var nodes: Array[Node] = []
var bridge: Object


func _initialize() -> void:
	var runner := root.get_node_or_null("Purr")
	if runner:
		root.remove_child(runner)
		runner.free()
	bridge = load(PurrRunner.CSHARP_GLOBALS).new()
	var script := load("res://tests/listeners/Listener.cs")
	for i in COUNT:
		var made := Node3D.new()
		var id := made.get_instance_id()
		made.set_script(script)
		var node := instance_from_id(id) as Node   # Godot's C# gives the object another reference
		root.add_child(node)
		node.call("_PurrSetEntity", i + 1, 0, true, 0, false)
		nodes.append(node)


# The tree has the nodes from the first frame on
func _process(_delta: float) -> bool:
	var fields := {"Count": 2, "Loudness": 1.5, "From": Vector3(4, 0, 0)}
	var spent := PackedInt64Array()
	for i in TIMES:
		var from := Time.get_ticks_usec()
		bridge.call("_PurrDispatchGlobalEvent", "Rung", fields, true, i % 2 == 0)
		spent.append(Time.get_ticks_usec() - from)
	spent.sort()
	bridge.call("_PurrDispatchGlobalEvent", "Listed", {"Numbers": [7, 8]}, true, false)
	print("[measured] a broadcast to %d C# nodes, three handlers each: %d us (median of %d)" % [COUNT, spent[TIMES / 2], TIMES])
	if nodes.size() != COUNT:
		printerr("FAIL: %d listeners were made" % nodes.size())
		quit(1)
		return true
	for node in nodes:
		node.call("_PurrDispatchEvent", "Called", {"Count": 3}, true, false)
		var got := [node.call("GetHeard"), node.call("GetHeardVerified"), node.call("GetBare"), node.call("GetLoudest"), node.call("GetLength"), node.call("GetWent")]
		if got != [TIMES * 2, TIMES, TIMES, 5.5, 3, 3]:
			printerr("FAIL: a listener heard ", got)
			quit(1)
			return true
	# Subscribed in code: the same event again, and then a thousand handlers of it beside the nodes'
	var alone := _least(fields)
	nodes[0].call("Tell", COUNT)
	var told := _least(fields)
	print("[measured] %d subscribed handlers more: %d us" % [COUNT, told - alone])
	bridge.call("_PurrDispatchGlobalEvent", "Listed", {"Numbers": [7, 8]}, true, false)
	if nodes[0].call("GetTold") != COUNT * 2 * 20 or nodes[0].call("GetToldLists") != 33:
		printerr("FAIL: the subscribed handlers heard %s, %s" % [nodes[0].call("GetTold"), nodes[0].call("GetToldLists")])
		quit(1)
		return true
	# ...and each node's own subscriptions, an event to each node
	for node in nodes:
		node.call("TellOwn")
	var began := Time.get_ticks_usec()
	for node in nodes:
		node.call("_PurrDispatchEvent", "Rung", fields, true, true)
	print("[measured] an event to each of %d nodes, three subscribed handlers each: %d us" % [COUNT, Time.get_ticks_usec() - began])
	nodes[7].call("_PurrDispatchEvent", "Rung", fields, true, false)
	for i in COUNT:
		var got := [nodes[i].call("GetOwn"), nodes[i].call("GetOrder")]
		if got != ([4002, 12] if i == 7 else [2002, 12]):
			printerr("FAIL: node %d's own handlers heard %s" % [i, got])
			quit(1)
			return true
	for node in nodes:
		node.free()
	print("ok: every listener heard each broadcast")
	quit(0)
	return true


func _least(fields: Dictionary) -> int:
	var least := 1 << 30
	for i in 20:
		var from := Time.get_ticks_usec()
		bridge.call("_PurrDispatchGlobalEvent", "Rung", fields, true, false)
		least = mini(least, Time.get_ticks_usec() - from)
	return least
