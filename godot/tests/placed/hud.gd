## A script that isn't simulated: it shows a component, hears the match's events and sends its commands
extends Label

@export var target: Duel.Player
var blow := []     # the target's last: its values
var others := []   # everyone's last, by what it did
var over := []     # each round, once the server confirmed it
var sent := []     # whether each command went


func _ready() -> void:
	Simulated.local(target.hit, _flash)
	Simulated.local(Duel.hit, _count)
	Simulated.verified(Duel.round_over, _banner)


func _process(_delta: float) -> void:
	text = "%d" % target.health
	if sent.is_empty() and target.health < 1000:
		var said := Duel.Stats.new()
		said.armor = 5.0
		sent = [Simulated.send_command(target.mend, [3]), Simulated.send_command(target.mend, [1, 0]), Simulated.send_command(Duel.ring, [7, said])]


func _flash(damage: int, by: Node, worn: Duel.Stats) -> void:
	blow = [damage, by, worn]


func _count(damage: int, _by: Node, _worn: Duel.Stats) -> void:
	others = (others + [damage]).slice(-3)


func _banner(number: int, scores: Array[int]) -> void:
	over.append([number, scores])
