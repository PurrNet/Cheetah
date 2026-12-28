class_name NoPlayerProblems
extends SimulatedIdentity

var seeker := 0
var holder := -1
var marks := 0


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _joined)
	Simulated.on(tick, _tick)


func _joined(player: PlayerID) -> void:
	if seeker == 0:
		seeker = player
	if holder == -1:   # (one number for no one, whichever it is)
		holder = player


func _tick(_delta: float) -> void:
	if seeker == -1:   # 0 and -1 are one in the match
		marks += 1
	if holder == -1:
		marks += 1
