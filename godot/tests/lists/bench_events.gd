## What handing the match's events to nodes costs: a thousand of each kind to one node, by the runner's own step, and
## that each was heard once, in order. No match: the events are given as the extension gives them.
extends SceneTree

const COUNT := 1000

var heard := []


class Hearer extends Node3D:
	signal scored(points: int)
	signal body_entered(body: Node)
	signal spawned


func _initialize() -> void:
	var runner := PurrRunner.new()
	var node := Hearer.new()
	var other := Node3D.new()
	runner._slot_node = [node, other]
	runner._slot_comp_nodes = [null, null]
	runner._by_entity = {"1:0": node, "2:0": other}
	node.scored.connect(func(points: int) -> void: heard.append(points))
	node.body_entered.connect(func(body: Node) -> void: heard.append(body))
	node.spawned.connect(func() -> void: heard.append("spawned"))
	node.set_meta(&"_purr_changed", [{"field": "hp", "verified": false, "fn": func(old: int, value: int) -> void: heard.append([old, value])}])
	runner._chains[node.get_script()] = ["Hearer"]
	var costs := []
	for kind: Array in [
			["Godot.Signals.scored", func(i: int) -> Dictionary: return {"points": i}, func(i: int) -> Variant: return i],
			["Changed<Hearer.hp>", func(i: int) -> Dictionary: return {"old": i, "value": i + 1}, func(i: int) -> Variant: return [i, i + 1]],
			["Box3D.Touched", func(_i: int) -> Dictionary: return {"other": {"birth": 2, "lineage": 0}}, func(_i: int) -> Variant: return other],
			["Spawned", func(_i: int) -> Dictionary: return {}, func(_i: int) -> Variant: return "spawned"]]:
		var events := []
		for i in COUNT:
			events.append_array([kind[0], PurrPacket.HEARD_PREDICTED, 0, 1, 0, 0, kind[1].call(i)])
		var least := 1 << 30
		for round in 7:
			heard.clear()
			var from := Time.get_ticks_usec()
			runner._raise_step(events)
			least = mini(least, Time.get_ticks_usec() - from)
			var good := heard.size() == COUNT
			for i in heard.size():
				good = good and typeof(heard[i]) == typeof(kind[2].call(i)) and heard[i] == kind[2].call(i)
			if not good:
				printerr("FAIL: %s was heard %d times of %d, or out of order: %s" % [kind[0], heard.size(), COUNT, heard.slice(0, 3)])
				quit(1)
				return
		costs.append("%s %d us" % [kind[0], least])
	print("[measured] a thousand events to a node: ", ", ".join(costs))
	runner._slot_node = []
	node.free()
	other.free()
	runner.free()
	quit(0)
