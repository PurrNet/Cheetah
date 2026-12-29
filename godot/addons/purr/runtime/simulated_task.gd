## One start of a worker, which `Simulated.start_worker` gives: what to await, and how to
## hurry or stop the work.
##   var task := Simulated.start_worker(build_heights, world_seed, 32)
##   task.priority = Simulated.URGENT      # this start; also moves work that still waits for a thread
##   task.cancel()                         # one that waits never starts; one that runs stops soon
##   _heights = await task.done            # a later frame, with what the function returned
class_name SimulatedTask
extends RefCounted

## Emitted once with what the function returned, as the type it returns, on a later frame than the one that started
## the worker: code that starts one and awaits it on a later line always hears it. Never emitted after `cancel()`, nor
## where the game stopped.
signal done(made: Variant)

## `Simulated.NORMAL`, `Simulated.URGENT` or `Simulated.BACKGROUND`: its worker's own (`Simulated.worker_priority`)
## until it is set. Setting it also moves work that still waits for a thread.
var priority: int:
	get:
		return maxi(_priority, _sim().NORMAL)
	set(level):
		if not _sim()._is_priority(level, "`task.priority`"):
			return
		_priority = level
		if _work != 0:
			var runner = _owner
			if is_instance_valid(runner):
				runner.work_priority(_work, level)

## True from when `done` is emitted. For code that didn't await it in time: `if not task.finished: await task.done`.
var finished: bool:
	get:
		return _state == _SAID

## What the function returned, once `finished`: what `done` was emitted with. `null` before.
var value: Variant:
	get:
		return _made if _state == _SAID else null

## True once `cancel()` stopped it.
var cancelled: bool:
	get:
		return _cancelled

const _PENDING := 0   # its work isn't done
const _KNOWN := 1     # what it made is known (_made): `Simulated.worker` goes on with it, a handle says it on a later frame
const _SAID := 2      # `done` was emitted
const _ENDED := 3     # cancelled, or its game stopped: what awaits it never goes on

# What `Simulated.worker` waits on where the work isn't done at the call
signal _known

var _fn: Callable             # the function, as it was named
var _given: Array = []        # the values it is passed
var _starter := "worker"      # the call that made it, for what is said: `Simulated.<_starter>`
var _handle := false          # `Simulated.start_worker` gave it: `done` is emitted, on a later frame
var _priority := -1           # -1: not known yet, its worker's own
var _owner: Object
var _work := 0                # the runner's number of its work while that is pending
var _returns := {}            # what its function says it returns (Simulated._worker_plan)
var _returns_data := ""       # ...where that holds a data class, its type (PurrData.returned_by)
var _state := _PENDING
var _made: Variant
var _cancelled := false
var _from := 0                # Engine.get_process_frames() when it was started
var _framed := false          # it waits for a later frame to say what it made (_on_frame)


## Stops it: work that waits for a thread never starts, work that runs stops soon, and `done` is never emitted, so
## what awaits it never goes on. Nothing happens to one that finished, was cancelled, or whose game stopped.
func cancel() -> void:
	if _state == _SAID or _state == _ENDED:
		return
	_cancelled = true
	if _work != 0:
		var runner = _owner
		if is_instance_valid(runner):
			runner.work_end(_work)
		_work = 0
	_end()


# Simulated.worker waits directly. Simulated.start_worker gives a handle first.
func _begin(fn: Callable, given: Array, starter: String, handle: bool) -> void:
	_fn = fn
	_given = given
	_starter = starter
	_handle = handle
	_from = Engine.get_process_frames()
	if handle:
		_sim()._state().tasks[self] = true   # kept until it is said or let go: a signal's connections don't keep it
	_start()


# Starts only compiled work.
func _start() -> void:
	var target := _fn.get_object()
	# (not `is_valid`: Godot doesn't say so of a `static func` named through its class)
	if target == null or _fn.is_custom():
		push_error("Purr: Simulated.%s needs a function of a simulated script by its name: `Simulated.%s(build_heights, seed)`, or `Simulated.%s(Terrain.build_heights, seed)` for a `static func` of another script." % [_starter, _starter, _starter])
		_know(null)
		return
	var method := _fn.get_method()
	var home := (target if target is Script else target.get_script()) as Script
	_owner = _sim()._worker_host()
	var runner = _owner
	if runner == null:
		push_error("Purr: can't start compiled worker %s. Install the Cheetah addon and rebuild the game. Web builds need threads and cross-origin isolation." % method)
		_know(null)
		return
	var plan = _sim()._plan(home, method)
	# The nearest class's that the game has: a child that writes the function again has its own worker
	var worker_name := ""
	for candidate: String in plan[0]:
		if runner.has_worker(candidate):
			worker_name = candidate
			break
	if _priority < 0:
		_priority = _sim()._priority_of(home, method, runner, worker_name)
	if worker_name == "":
		push_error("Purr: no compiled worker for %s. Build the game again." % method)
		_know(null)
		return
	_returns = plan[1]
	_returns_data = _sim()._data().returned_by(worker_name)
	_work = runner.work_start(worker_name, _priority, _sim()._data().given(worker_name, _given), _hear, _sim()._lists_as(_returns))
	if _work == 0:
		_know(null)


# The runner says once what became of its work: 2 with what the worker returned, 3 with why the game refused it, 4 where
# the game stopped, which the runner said. A game built again meanwhile has started it again.
func _hear(became: int, made: Variant) -> void:
	_work = 0
	if _state != _PENDING:
		return
	if became == 2:
		_know(_sim()._data().made(_returns_data, made) if _returns_data != "" else _sim()._made(made, _returns))
	elif became == 3:
		push_error("Purr: `%s` has no result: %s" % [_fn.get_method(), made])
		_know(null)
	else:
		_end()


# What it made is known
func _know(made: Variant) -> void:
	_made = made
	_state = _KNOWN
	_known.emit()
	if not _handle:
		return
	# `done` is never emitted inside the call that started it, nor in that frame: what awaits it later would miss it
	var tree := Engine.get_main_loop() as SceneTree
	if Engine.get_process_frames() > _from:
		_say()
	elif tree == null:
		_say.call_deferred()
	else:
		_framed = true
		tree.process_frame.connect(_on_frame)


# Each frame, until one later than its start
func _on_frame() -> void:
	if Engine.get_process_frames() <= _from:
		return
	_unframe()
	_say()


func _unframe() -> void:
	if not _framed:
		return
	_framed = false
	var tree := Engine.get_main_loop() as SceneTree
	if tree != null and tree.process_frame.is_connected(_on_frame):
		tree.process_frame.disconnect(_on_frame)


func _say() -> void:
	if _state != _KNOWN:
		return   # cancelled since
	_state = _SAID
	done.emit(_made)
	_sim()._state().tasks.erase(self)


# Let go: what awaits it never goes on, and nothing keeps it
func _end() -> void:
	_state = _ENDED
	_unframe()
	for waiting in _known.get_connections():
		_known.disconnect(waiting.callable)
	for waiting in done.get_connections():
		done.disconnect(waiting.callable)
	_sim()._state().tasks.erase(self)


## Simulated, reached through its loaded script: Simulated names this class, and two scripts that name each other
## are both leaked at exit
static func _sim() -> Script:
	return load("res://addons/purr/runtime/simulated.gd")
