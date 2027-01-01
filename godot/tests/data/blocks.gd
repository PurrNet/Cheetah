extends SimulatedIdentity

# Test-only: what a `Simulated.view` block can have in it, in a script without a `class_name`: the lines any other code of its has.
# play.gd reads what each got

enum Mood { REST, CHASE = 4 }

var hp := 3
var clock := 0.0
var mood := Mood.REST
var ticks := 0
var _got := {}   # by block
var _wide := 2.5


class _Bit:
	var size := 2


func _twice(n: int) -> int:
	return n * 2


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	clock += delta
	if ticks != 10:
		return
	mood = Mood.CHASE
	var half := 0.5
	Simulated.view(func():
		$Label.text = "%d left" % hp
		$"Deep down/Mark".visible = false
		%Badge.visible = false
		_got.nodes = [$Label.text, $"Deep down/Mark".visible, %Badge.visible]
	)
	Simulated.view(func():
		var tween := create_tween()
		tween.tween_property($Label, "position", Vector3.UP, 0.05)
		tween.tween_callback(func(): _got.tween = $Label.position)
	)
	Simulated.view(func():
		var left := hp
		left -= 1
		var whole: int = hp
		var share := half   # a float, which a whole number given to it stays
		share = 1
		var wide := _wide * hp
		var narrow := _wide
		narrow = 1
		_got.values = [left, whole, share / 2, wide, narrow / 2, _twice(left)]
	)
	Simulated.view(func():
		var was := Mood.REST
		var now: Mood = mood
		match mood:
			Mood.REST:
				_got.mood = "rest"
			_:
				_got.mood = "%s, was %s" % [Mood.find_key(now), Mood.keys()[was]]
	)
	Simulated.view(func():
		var add := func(hp: int, more: int) -> int:
			var sum := hp + more
			return sum
		_got.lambdas = [[1, 2].map(func(n): return n * hp), add.call(20, 1), hp]
	)
	Simulated.view(func():
		var bit: _Bit = _Bit.new()
		bit.size += hp
		_got.size = bit.size
	)
	Simulated.view(func(): _got.loud = snappedf(db_to_linear(linear_to_db(0.25)), 0.01))
