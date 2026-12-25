class_name BadPlayers
extends SimulatedIdentity

# Arithmetic, ordering, array indexing and sorting on players (including players carried in
# containers, locals and helper returns) are refused with actionable messages.

var scores: Dictionary[int, int] = {}
var seen: Array[int] = []
var teams: Dictionary[int, int] = {}
var nums: Array[int] = []
var total := 0


func _ready() -> void:
	Simulated.command(bad_ops).with_sender()


func leader() -> int:
	if seen.is_empty():
		return 0
	return seen[0]


func bad_ops(sender: int) -> void:
	scores[sender] = 1
	seen.append(sender)
	teams[1] = sender
	nums.append(10)
	var a := sender + 1
	var b := -sender
	var c := seen[0] * 2
	var d := teams[1] - 1
	var e := leader() % 2
	total += sender
	seen[0] += 1
	if sender < seen[0]:
		pass
	for p in scores:
		var x := p + 1
		if p > 0:
			pass
	var v := nums[sender]
	nums.insert(sender, 1)
	nums.remove_at(sender)
	seen.sort()
	var n := int(sender)
	var m := min(sender, seen[0])
