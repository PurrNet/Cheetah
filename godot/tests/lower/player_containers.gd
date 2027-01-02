class_name Board
extends SimulatedIdentity

# Int containers (typed and untyped), statics, locals, helper parameters/returns and signals
# given a player hold players (Purr's PlayerID), with every Godot container operation working.

signal awarded(who: int, points: int)

var scores: Dictionary[int, int] = {}
var seen: Array[int] = []
var teams: Dictionary[int, int] = {}
var rivals: Dictionary[int, int] = {}
var ready_set: Dictionary[int, bool] = {}
var raw_seen: Array = []
var raw_scores: Dictionary = {}
var inferred_seen := []
var inferred_scores := {}
var group: VisibilityGroup
var total := 0

static var global_scores: Dictionary[int, int] = {}
static var leader := 0


#@on(spawned)
func _open() -> void:
	group = Visibility.create_group(Audience.none)


func award(who: int, pts: int) -> void:
	scores[who] = scores.get(who, 0) + pts
	global_scores[who] = global_scores.get(who, 0) + pts


func first_seen(list: Array[int]) -> int:
	if list.is_empty():
		return 0
	return list[0]


func score_of(table: Dictionary[int, int], who: int) -> int:
	return table.get(who, 0)


func collect(into: Array[int], who: int) -> void:
	into.append(who)


#@on(awarded)
func _on_awarded(who: int, points: int) -> void:
	if who != 0:
		scores[who] = scores.get(who, 0) + points


#@command @sender
func score(sender: int) -> void:
	scores[sender] = scores.get(sender, 0) + 1
	seen.append(sender)
	if not seen.has(sender):
		seen.push_front(sender)
	if sender in seen and sender in scores:
		pass
	if 0 in seen or scores.has(0):
		pass
	var idx := seen.find(sender)
	if idx >= 0:
		seen[idx] = sender
	teams[1] = sender
	rivals[sender] = sender
	ready_set[sender] = true
	raw_seen.append(sender)
	raw_scores[sender] = raw_scores.get(sender, 0) + 1
	inferred_seen.append(sender)
	inferred_scores[sender] = inferred_scores.get(sender, 0) + 1
	leader = sender
	award(sender, 2)
	awarded.emit(sender, 1)
	var cur := 0
	cur = sender
	var tmp_list: Array[int] = []
	tmp_list.append(cur)
	var tmp_map: Dictionary[int, int] = {}
	tmp_map[cur] = 1
	var tmp_raw := []
	tmp_raw.append(cur)
	var tmp_raw_map := {}
	tmp_raw_map[cur] = 1
	var lit_arr := [sender, 0]
	var lit_dict := {sender: 1}
	var ks: Array[int] = scores.keys()
	var vs: Array[int] = teams.values()
	var first_p: int = first_seen(seen)
	var top_p: int = teams.get(1, 0)
	var picked := sender if seen.size() > 0 else 0
	if first_p == top_p and picked != 0 and lit_arr.size() > 0 and lit_dict.has(sender):
		total += score_of(scores, sender)
	for p in scores:
		print(scores[p])
	for p in ks:
		if p == sender:
			total += 1
	for p in vs:
		if p != 0:
			total += 1
	var handed: Array[int] = []   # (of players as the function it goes to puts them there)
	collect(handed, sender)
	var taken: Array[int] = []
	taken.assign(seen)
	var none: Array[int] = []
	seen.append_array(none)
	total += handed.size() + taken.size()
	Visibility.update_group(group, Audience.from(seen))


#@command @sender
func leave(sender: int) -> void:
	seen.erase(sender)
	scores.erase(sender)
	ready_set.erase(sender)
	if not seen.is_empty():
		var last: int = seen.pop_back()
		if last == sender:
			seen.reverse()
