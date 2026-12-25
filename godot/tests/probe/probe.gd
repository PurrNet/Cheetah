class_name Probe
extends SimulatedIdentity

# Test-only: purr_godot_demo adds a node with this script to its copy of the arena (run.cmake), and play.gd sends it
# a command with a parameter of each kind, then reads what the match kept.

var dev_bonus := 0
var total := 0
var aim := Vector3.ZERO
var turned := Quaternion.IDENTITY
var flagged := false
var picked: Target
var seen_hp := -1
const TOP := 2
var rank := TOP + 5

signal poked(by: int)              # sent by `add`; this machine's code hears it as predicted and as verified
var system_poked := 0
var _poked := 0                    # this machine's: what `poked` said, as each copy was heard
var _poked_verified := 0
var _joined := []                  # the players Simulated.player_joined named
var _rejoined := []                # ...and of each, whether they were in the match before
@export var blip: PackedScene      # tests/probe/blip.tscn: one is spawned, and frees itself
var blipped := false
var picked_at := Vector3.ZERO      # where the picked target is, read as another node's place
var rung := 0                     # what ProbeEvents.rang, sent to the whole match, brought each Probe
var picked_swayed := 0.0           # what the picked target's helper `swayed()` returned, called from here
var order_trace := 0               # written by ProbeSystems across Stages.TICK and Stages.PHYSICS (1 -> 12 -> 123)
var tag_len := 0
var tag_matched := false
var score_sum := 0
var _viewed := 0
var _viewed_verified := 0
var _called := 0                   # what its view calls were handed: _show_tag(length, bonus), once
var _called_verified := 0
static var _called_static := 0
static var victor := 0             # what the match came to, which match_over.gd reads once it's over
static var points: Dictionary[int, int] = {}
static var words := ""


func _ready() -> void:
	Simulated.match_result(victor, points, words)
	Simulated.view_call(_show_tag)
	Simulated.view_call(_show_sum)
	Simulated.view_call_verified(_show_confirmed)
	Simulated.on(tick, _step)
	Simulated.on(ProbeEvents.rang, _rang)
	Simulated.command(add).with_sender()
	Simulated.command(tag).with_sender()
	Simulated.command(finish_match).with_sender()
	Simulated.command(give_bonus).with_sender().dev()
	Simulated.command(set_fov).dev().local()
	Simulated.local(poked, _heard_poke)
	Simulated.verified(poked, _heard_poke_verified)
	Simulated.local(Simulated.player_joined, _heard_join)


func set_fov(degrees: float) -> String:
	set_meta("test_fov", degrees)
	return str(degrees)


func _heard_poke(by: int) -> void:
	_poked += by


func _heard_poke_verified(by: int) -> void:
	_poked_verified += by


func _heard_join(player: int, rejoined: bool) -> void:
	_joined.append(player)
	_rejoined.append(rejoined)


# Another node's fields, read and written from simulated code: the target the command picked; a `match` on what it
# read, with a constant
func _step(_delta: float) -> void:
	if not blipped:
		blipped = true
		var b := blip.instantiate() as Blip
		b.position = Vector3(0, 20, 30)
		add_sibling(b)
	if picked != null:
		seen_hp = picked.hp
		picked.sway = 3.0
		picked_at = picked.global_position
		picked_swayed = picked.swayed()
	match seen_hp:
		3, 2:
			rank = TOP
		1 when total > 0:
			rank = 1
		_:
			rank = 0


# A helper ProbeChild calls (inherited)
func nudge() -> void:
	aim.y += 1.0


func add(_sender: int, amount: int, toward: Vector3, by: float, flag: bool, turn: Quaternion, pick: Target) -> void:
	total += amount
	aim = toward * by
	flagged = flag
	turned = turn
	picked = pick
	poked.emit(amount)
	ProbeEvents.rang.emit(amount)


func tag(_sender: int, label: String, scores: Array[int]) -> void:
	tag_len = label.length()
	tag_matched = label == "elite"
	for s in scores:
		score_sum += s
	Simulated.view(func(): _viewed += tag_len)
	Simulated.view_verified(func(): _viewed_verified += score_sum)
	_show_tag(tag_len)
	_show_sum(score_sum)
	_show_confirmed(score_sum, label)


# View calls: this machine's, which tag calls. The match sends each call, and the runner plays it once
func _show_tag(length: int, bonus := 100) -> void:
	_called += length + bonus


static func _show_sum(sum: int) -> void:
	_called_static += sum


func _show_confirmed(sum: int, label: String) -> void:
	_called_verified += sum + label.length()


# An event of the whole match (tests/probe/probe_events.gd): every Probe, ProbeChild too, hears it
func _rang(by: int) -> void:
	rung += by


# The match's last tick: what it changes after the line that finishes it is in the result
func finish_match(sender: int, score: int) -> void:
	points[sender] = score
	Match.finish()
	victor = sender
	words = "won with %d" % score


func give_bonus(_sender: int, amount: int) -> void:
	dev_bonus = amount
