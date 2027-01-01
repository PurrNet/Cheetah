extends SimulatedIdentity

# Test-only: what a `Simulated.view` block can have in it, in a script without a `class_name`: the lines any other code of its has.
# play.gd reads what each got

enum Mood { REST, CHASE = 4 }

var hp := 3
var full := 12
var tags: Array[int] = [3, 1, 2]
var seen: Dictionary[String, int] = {"ann": 2}
var clock := 0.0
var mood := Mood.REST
var ticks := 0
var _got := {}   # by block
var _wide := 2.5
var round: int:
	get: return hp * 2


class _Bit:
	var size := 2


func _twice(n: int) -> int:
	return n * 2


func _most(of: Array[int], by: Dictionary[String, int]) -> int:
	return of.max() + by.ann


func log(_n: float) -> String:
	return "not what `log(1.0)` calls"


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
		var of_full := hp as float / full
		_got.values = [left, whole, share / 2, wide, narrow / 2, _twice(left), of_full]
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
		match hp:
			0, 1:
				_got.bound = "few"
			var n when n > 9: _got.bound = "many"
			var n: _got.bound = _twice(n)
	)
	Simulated.view(func():
		var add := func(hp: int, more: int) -> int:
			var sum := hp + more
			return sum
		var size := func(hp): if hp > 2: return hp
		else: return -hp
		if hp > 9: size = func(hp): if hp > 2: return 1 else: return 0
		else: _got.small = hp
		_got.lambdas = [[1, 2].map(func(n): return n * hp), add.call(20, 1), size.call(9), size.call(1), hp]
	)
	Simulated.view(func():
		var all := []
		tags.map(func(hp):
			match hp:
				1, 2: all.append(hp)
				_: all.append(-hp)
		)
		var both := [func(hp):
			return hp, func(hp):
			return -hp]
		_got.parameters = [all, both.map(func(of): return of.call(8)), tags.map(func(a0): return a0 * hp)]
	)
	Simulated.view(func():
		var bit: _Bit = _Bit.new()
		bit.size += hp
		_got.size = bit.size
	)
	Simulated.view(func():
		var kept: Array[int] = tags
		kept.erase(3)
		_got.most = [_most(kept, seen), tags.size()]
	)
	Simulated.view(func(): _got.loud = [snappedf(db_to_linear(linear_to_db(0.25)), 0.01), log(1.0), [1.0].map(log), str(round)])
	Simulated.view(func():
		process_mode = PROCESS_MODE_ALWAYS
		_got.says = ["""two
	lines""", tags.map(str), $/root.name, process_mode]
	)
