class_name DataNobody
extends SimulatedIdentity

# Test-only: players this machine's code tells from nobody by the number the script has for it, -1 here and 0 in `holder`.
# play.gd reads them off the node, and what `_said` was handed

signal passed(to: int, had: int)

const NOBODY := -1

static var last := NOBODY

var someone := -1
var seeker := -1
var holder := 0
var seats: Array[int] = [-1, -1]
var after: Dictionary[int, int] = {}
var wrote := ""
var asked := -1
var told := 0
var ticks := 0
var _asked := 0
var _said := {}   # what each kind of this machine's code was handed, by its name


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _joined)
	Simulated.on(tick, _step)
	Simulated.command(ask).with_sender()
	Simulated.changed_local("seeker", _on_seeker)
	Simulated.local(passed, _on_passed)
	Simulated.view_call(_play)


func _joined(player: int) -> void:
	someone = player
	holder = player


func ask(_sender: int, whom: int) -> void:
	asked = whom
	told += 1


# Someone for ten ticks, then nobody
func _step(_delta: float) -> void:
	ticks += 1
	if ticks % 10 != 0 or someone == -1:
		return
	var had := seeker
	seeker = someone if seeker == -1 else -1
	holder = 0
	seats[1] = seeker
	after[seeker] = had
	last = seeker
	wrote = str(seeker) + " %d" % someone
	passed.emit(seeker, had)
	_play(seeker)
	Simulated.view(func(): _said.view = [seeker, had, seats, seeker == -1])


func _play(whom: int) -> void:
	_said.call = [whom, whom == -1]


func _on_seeker(was: int, now: int) -> void:
	_said.changed = [was, now, now == -1]


func _on_passed(to: int, had: int) -> void:
	_said.passed = [to, had, to == -1]


func _process(_delta: float) -> void:
	if _asked == 0 and seeker == -1 and ticks > 20:   # nobody, passed on to the match and to a worker
		_asked = 1
		Simulated.send_command(ask, [seeker])
		_said.worker = await Simulated.worker(next_of, seeker, someone)


func next_of(whom: int, other: int) -> int:
	return other if whom == -1 else -1
