class_name Duel
extends SimulatedIdentity

var stats: Combat.Stats
var stance: Combat.Stance
var turn: int = 0
var mark: Combat.Rules.Mark
var reach: int = 0
var latest: int = 0


func _ready() -> void:
	Simulated.on(tick, Tick)


func Tick(_delta: float) -> void:
	turn += 1
	stance = Combat.Stance.Strike
	if turn % 4 == 0:
		stance = Combat.Stance.Guard
	stats = Combat.advance(stats, stance, turn)
	latest = stats.hits.size() * 100 + stats.hits[stats.hits.size() - 1]
	if turn == 1:
		mark = Combat.Rules.start()
	mark = Combat.Rules.place(mark, Vector2i(turn, 1), turn)
	reach = mark.cell.x + mark.cell.y * 10 + int(mark.weights.w * 4.0)
	if mark.zone == Combat.Rules.Zone.Near:
		reach += 10000
