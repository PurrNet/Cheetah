## A simulated script that holds the components of .purr files: read, changed, handed to their functions, looked for, kept
## in a list and handed on in a signal.
class_name PlacedKnight extends SimulatedIdentity

@export var foe: Duel.Player
@export var mate: DuelPlayer
@export var tank: PlacedTank
@export var bullet: PackedScene
var ticks := 0
var armor := 0.0
var living := false
var healed := 0
var count := 0
var all: Array[DuelPlayer] = []
var by_team: Dictionary[int, Duel.Player] = {}
var facing: Duel.Player

signal struck(by: Duel.Player, now: Duel.Stats, them: Array[Duel.Player])

var rounds := 0
var _heard := []      # what this machine's handlers were given
var _turned := []
var _over := []


#@simulate
func _tick(_delta: float) -> void:
	ticks += 1
	var other: Node = foe
	living = Duel.alive(other as Duel.Player) and foe is Duel.Player
	Duel.harden(foe, 0.25)
	foe.stats.armor += 0.25
	armor = foe.stats.armor
	healed = Duel.heal(mate, 1, Duel.Team.Red)
	count = Simulated.find_all(Duel.Player).size()
	all.clear()
	all.append(foe)
	all.append(mate)
	by_team[4] = mate
	facing = mate if ticks % 2 == 0 else foe
	if ticks == 3:
		var made := bullet.instantiate() as PlacedBullet
		add_child(made)
		made.shield.left += 4.0   # (from the 900 its scene has)
		var shield := made.shield
		shield.left += 6.0
	struck.emit(foe, foe.stats, all)
	if ticks == 4:
		tank.hit.emit(-5, foe, foe.stats)
		Duel.round_over.emit(8, [1, 2])



#@on(Duel.round_over)
func _on_over(number: int, scores: Array[int]) -> void:
	rounds += number * scores.size()



#@on(Duel.round_over) @local @verified
func _on_shown_over(number: int, scores: Array[int]) -> void:
	_over.append([number, scores])


#@on(struck) @local
func _on_struck(by: Duel.Player, now: Duel.Stats, them: Array[Duel.Player]) -> void:
	_heard = [by, now, them]


#@on_changed(facing) @local
func _on_turned(old: Duel.Player, now: Duel.Player) -> void:
	_turned = [old, now]
