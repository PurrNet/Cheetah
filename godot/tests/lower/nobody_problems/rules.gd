class_name NobodyRules
extends SimulatedIdentity

# Each place that holds a player has one number for nobody, and every line that compares it asks for that one

const NOBODY := -1

signal passed(to: int)

static var last := 0

var holder := 0
var seeker := NOBODY
var bare: int
var seats: Array[int] = [-1, -1]
var _label: Label


func _ready() -> void:
	Simulated.on(Simulated.player_joined, _joined)
	Simulated.on(tick, _step)
	Simulated.changed_local("holder", _on_holder)
	Simulated.local(passed, _on_passed)
	Simulated.view_call(_play)


func _joined(player: int) -> void:
	holder = player
	seeker = player
	bare = player
	last = player
	seats[0] = player


func _step(_delta: float) -> void:
	if seeker == 0:   # -1 is this one's
		seeker = NOBODY
	seats[1] = 0
	seeker = holder   # the one's 0 would be the other's too
	var top := seeker
	match holder:
		-1: last = 0
	passed.emit(holder)
	_play(holder)
	Simulated.view(func():
		if holder == -1 or top == 0 or seeker == NOBODY:
			_label.text = "nobody")


func _play(whom: int) -> void:
	if whom == -1:
		_label.hide()


func _on_holder(_was: int, now: int) -> void:
	if now < 0:
		_label.hide()


func _on_passed(to: int) -> void:
	if -1 != to:
		_label.show()


func _process(_delta: float) -> void:
	if holder == -1 or last == NOBODY or seeker == 0:
		_label.text = "nobody"
	if seeker == -1 and holder == 0 and bare == 0 and holder - 1 == -1:   # as each has it
		return
	if bare >= 0:
		_label.text = "someone"
	match self.holder:
		1, -1:
			_label.text = "one"
		_:
			_label.text = ""
	var whom := holder
	for seat in seats:
		if seat == 0 or seats[0] == 0 or whom != -1:
			return
	if owner_id == -1:
		return
