class_name Mill
extends SimulatedIdentity

# Each worker here is refused, with what to write in its place (PGD0109), and so is each way simulated code reaches
# for one, and each first argument of `Simulated.worker` that isn't a simulated script's function (PGD0110)

signal ground(amount: int)

var grain := 0


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.command(reset).with_sender()


# Simulated code can't start a worker, nor call one
func _step(_delta: float) -> void:
	var flour: int = await Simulated.worker(weigh, 3)
	grain = weigh(flour)


func reset(_sender: int, to: int) -> void:
	grain = to


func _process(_delta: float) -> void:
	await Simulated.worker(weigh, 1)
	await Simulated.worker(nothing, 1)
	await Simulated.worker(_hidden, 1)
	await Simulated.worker(reset, 1)
	await Simulated.worker(node_of, 1)
	await Simulated.worker(of_node, self)
	await Simulated.worker(padded)
	await Simulated.worker(crowded, 1, 2, 3, 4, 5, 6, 7, 8)
	await Simulated.worker(slow, 1)
	await Simulated.worker(peek, 1)
	await Simulated.worker(roll, 1)
	await Simulated.worker(both, 1)
	await Simulated.worker(nested, 1)
	await Simulated.worker(shout, 1)
	await Simulated.worker(func(): return 1)
	await Simulated.worker(missing, 1)
	var other := self
	await Simulated.worker(other.weigh, 1)


# The one worker here that is one
func weigh(n: int) -> int:
	return n * 2


# It returns nothing
func nothing(n: int) -> void:
	print(n)


# The build doesn't read a function named with `_`
func _hidden(n: int) -> int:
	return n


# A node isn't a value a worker returns, or takes
func node_of(n: int) -> Node3D:
	return null


func of_node(n: Node3D) -> int:
	return 1


# Every value is passed
func padded(n: int = 2) -> int:
	return n


# Eight values at most
func crowded(a: int, b: int, c: int, d: int, e: int, f: int, g: int, h: int, i: int) -> int:
	return a


# It runs to its end
func slow(n: int) -> int:
	await get_tree().physics_frame
	return n


# It has only what it is passed: not its script's fields, not the match's random numbers
func peek(n: int) -> int:
	return n + grain


func roll(n: int) -> int:
	return n + randi()


# A worker is only awaited, and not by a worker
func both(n: int) -> int:
	return weigh(n)


func nested(n: int) -> int:
	var m: int = await Simulated.worker(weigh, n)
	return m


# A signal is the match's
func shout(n: int) -> int:
	ground.emit(n)
	return n
