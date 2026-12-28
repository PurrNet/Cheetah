class_name NobodySeats
extends SimulatedIdentity

# Nobody written as -1 in each place, as a constant too, which this machine's code compares it with as well

const NOBODY := -1

static var last := NOBODY

var seeker := NOBODY
var seats: Array[int] = [-1, NOBODY]
var after: Dictionary[int, int] = {}
var turns := 0


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _joined)
	Simulated.on(tick, _step)


func _joined(player: int) -> void:
	if seeker == NOBODY:
		seeker = player
	after[player] = NOBODY


func _step(_delta: float) -> void:
	last = seeker if turns > 3 else -1
	if seeker in [NOBODY, last] or -1 in seats:
		seats[0] = seeker
	match first_of(seats):
		-1: turns += 1
		1: turns = 0
	if after.get(seeker, -1) != -1:
		seats.append(-1)
	var had := seats.pop_back()
	Simulated.view(func(): print(had == -1, seeker == NOBODY, seats[0] != -1))


func first_of(those: Array[int]) -> int:
	for one in those:
		if one != -1:
			return one
	return NOBODY


func _process(_delta: float) -> void:
	if seeker == -1 or last == NOBODY or seats[0] == -1 or after.get(1) == -1:
		return
