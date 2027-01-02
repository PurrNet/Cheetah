## What simulated code and this machine's code call of the match. What runs a function is said in a comment on the line
## above it, in a simulated script:
##   #@simulate                                           # runs every tick (add @after(_aim) / @before(_aim) for an order)
##   #@on(damaged)                                        # handles a signal in the match
##   #@on(damaged) @local                                 # handles it on this machine, as predicted
##   #@on(damaged) @local @verified                       # handles it on this machine, once the server confirms it
##   #@on_changed(hp)                                     # runs when a field changes (with @local and @verified too)
##   #@command @with_ownership                            # a command its owner sends (@sender: anyone, and it is told who)
##   #@should_predict                                     # says whether the machine of the player it's given predicts this node
## These are calls, in any script:
##   Simulated.send_command(arena.rename, [3])            # sends a command from this machine
##   Simulated.local(player.damaged, _flash)              # hears a node's signal from a script that isn't simulated
##   Simulated.verified(player.damaged, _score)           # ...once the server confirms it
##   Simulated.view(func(): ...)                          # runs once on this machine after the tick
##   Simulated.view_verified(func(): ...)                 # runs once the server confirms the tick
##   Simulated.native(Terrain.scale, heights)            # synchronous, without a running match
##   var made = await Simulated.worker(build, seed)       # runs a function on a worker thread of this machine
##   var task := Simulated.start_worker(build, seed)      # ...by a handle: task.priority, task.cancel(), task.done
##   Simulated.worker_priority(build, Simulated.URGENT)   # the priority of every start of a worker
##   for enemy: Enemy in Simulated.find_all(Enemy):       # every node of a simulated class
##   for scene: PackedScene in Simulated.scenes(Item):    # every scene of the project with one at its root
class_name Simulated
extends Object

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")


## Orders a handler: the result of `Simulated.on(...)`.
## @deprecated: Write `@after(...)` or `@before(...)` after the function's `#@simulate`.
class _Order:
	extends RefCounted

	func after(_target) -> _Order:
		return self

	func before(_target) -> _Order:
		return self


## Says who may send a command: the result of `Simulated.command(...)`.
class _Command:
	extends RefCounted

	var fn: Callable
	var development := false
	var networked := false

	## Anyone sends the command, and its first parameter is who did. `#@command @sender` in a simulated script.
	func with_sender() -> _Command:
		networked = true
		return self

	## Keeps the command to development builds: a release export has none of it.
	func dev() -> _Command:
		development = true
		return self

	## Only the node's owner sends the command. `#@command @with_ownership` in a simulated script.
	func with_ownership() -> _Command:
		networked = true
		return self

	## Keeps the command on the server. No other player gets what it was called with, even one who sees its node.
	## They get its results, of what they can see. In a game that hides nothing it changes nothing.
	func secret() -> _Command:
		networked = true
		return self

	## Lets this machine's console call the method, on this machine alone. Call it last, after `dev()`.
	func local() -> void:
		if Engine.is_editor_hint() or not OS.is_debug_build():
			return
		if not development or networked or not fn.is_valid():
			push_error("Use Simulated.command(fn).dev().local() without a sender, ownership or .secret().")
			return
		var loop := Engine.get_main_loop()
		var commands: Array = loop.get_meta(&"_purr_local_commands", [])
		for i in range(commands.size() - 1, -1, -1):
			if not commands[i].is_valid():
				commands.remove_at(i)
		if not commands.has(fn):
			commands.append(fn)
		loop.set_meta(&"_purr_local_commands", commands)
		loop.set_meta(&"_purr_local_revision", int(loop.get_meta(&"_purr_local_revision", 0)) + 1)


static func _forget_command(fn: Callable) -> void:
	var loop := Engine.get_main_loop()
	var commands: Array = loop.get_meta(&"_purr_local_commands", [])
	commands.erase(fn)
	loop.set_meta(&"_purr_local_commands", commands)
	loop.set_meta(&"_purr_local_revision", int(loop.get_meta(&"_purr_local_revision", 0)) + 1)


## The tick, for `Simulated.on(Simulated.tick, fn)` in a `SimulatedSystem` script.
## @deprecated: Write `#@simulate` on the line above the function.
static var tick: Signal:
	get:
		return Signal(_World.hub(), &"tick")
## Emitted when a player joins or leaves. Write `#@on(Simulated.player_joined)` above a function that handles it in the
## match, and `#@on(Simulated.player_joined) @local` above one for this machine. A handler of a join takes the player, and
## may take whether they were in this match before: `func _join(player: int, rejoined: bool)`.
static var player_joined: Signal:
	get:
		return Signal(_World.hub(), &"player_joined")
## Emitted when a player leaves. Handle it like `player_joined`.
static var player_left: Signal:
	get:
		return Signal(_World.hub(), &"player_left")


## Smooths prediction corrections of a float or vector field in views.
## @deprecated: Write `#@position` on the line above the field.
static func position(_field: Variant) -> void:
	pass


## In a script that extends SimulatedInput: while another player's input is late and guessed, the guess keeps this field
## as it was last, however long it goes on. For where something is or which one (an aim, a weapon chosen).
## @deprecated: Write `#@absolute` on the line above the field.
static func absolute(_field: Variant) -> void:
	pass


## In a script that extends SimulatedInput: while another player's input is late and guessed, the guess has this field at
## its default from the first tick, so a jump isn't held down for others.
## @deprecated: Write `#@dont_extrapolate` on the line above the field.
static func dont_extrapolate(_field: Variant) -> void:
	pass


## In a script that extends SimulatedInput: this field adds up. What each `Purr.set_input` gives of it is added until a
## tick takes it all, and the tick after it starts from 0 again. For how far something moved since the last frame, like
## recoil or the steps of the mouse wheel: `aim.steps += 1` as it happens. A bool is true in the next tick if it was true
## in any, and false in the one after it. `Purr.set_input(aim)` puts the field of `aim` back to 0, or to false.
## @deprecated: Write `#@accumulate` on the line above the field.
static func accumulate(_field: Variant) -> void:
	pass


## In a script that extends SimulatedInput: how fine a TrackedTransform is sent, in metres, from 0.0001 (a tenth of a
## millimetre, which it is without this) to 0.1. Its rotation is coarser with it, down to about a third of a degree.
## @deprecated: Write `#@precision(0.01)` on the line above the field.
static func precision(_field: TrackedTransform, _metres: float) -> void:
	pass


## Smooths corrections of a Quaternion or an angle in radians along the shortest turn.
## @deprecated: Write `#@rotation` on the line above the field.
static func rotation(_field: Variant) -> void:
	pass


## What the match came to: static variables of one script of the game, which simulated code sets in any tick. A finished
## match's result is what they were when it ended, `{"winner": ..., "scores": {...}}`, and a replay reads the same one back.
## @deprecated: Write `#@match_result` on the line above each static variable.
static func match_result(_value: Variant, ..._more: Array) -> void:
	pass


## Skips smoothing for an entity or a field on this tick, for example after a teleport. Simulated code only:
## `Simulated.snap(self)`, `Simulated.snap(other)` or `Simulated.snap(field)`.
static func snap(_target: Variant) -> void:
	_Only.say("Simulated.snap")


## Runs a function in the match when a simulated field changes.
## The function takes `()`, `(new_value)` or `(old_value, new_value)`.
## @deprecated: Write `#@on_changed(heat)` on the line above the function.
static func changed(_field: Variant, _fn: Callable) -> _Order:
	return _Order.new()


## Runs a function on this machine when a simulated field changes, as predicted.
## @deprecated: Write `#@on_changed(heat) @local` on the line above the function.
static func changed_local(field_name: String, fn: Callable) -> void:
	_register_changed(field_name, fn, false)


## Runs a function on this machine when a simulated field changes, once the server confirms it.
## @deprecated: Write `#@on_changed(heat) @local @verified` on the line above the function.
static func changed_verified(field_name: String, fn: Callable) -> void:
	_register_changed(field_name, fn, true)


static func _register_changed(field_name: String, fn: Callable, want_verified: bool) -> void:
	var owner := fn.get_object()
	if field_name == "" or owner == null or not fn.is_valid():
		push_error("Purr: Simulated.changed_%s needs a field name and a function: `Simulated.changed_%s(\"heat\", _on_heat)`." % [
			"verified" if want_verified else "local", "verified" if want_verified else "local"])
		return
	var handlers: Array = owner.get_meta(&"_purr_changed") if owner.has_meta(&"_purr_changed") else []
	for h in handlers:
		if h.field == field_name and h.fn == fn and h.verified == want_verified:
			return
	handlers.append({"field": field_name, "fn": fn, "verified": want_verified})
	owner.set_meta(&"_purr_changed", handlers)
	if want_verified:
		_World.waits()


## Runs a function in the match, every tick or when a signal is emitted.
## @deprecated: Write `#@simulate` (for `tick`) or `#@on(damaged)` on the line above the function.
static func on(_sig: Variant, _fn: Callable) -> _Order:
	return _Order.new()


## Runs a function on this machine when a match signal is emitted, as predicted: for a script that isn't simulated, like a
## HUD that hears a player's signal. In a simulated script, write `#@on(damaged) @local` on the line above the function.
static func local(source: Variant, fn: Callable) -> void:
	if source is Callable:
		return # Static selectors are bound by the runner.
	if not source is Signal:
		push_error("Purr: pass a signal to Simulated.local, e.g. `Simulated.local(damaged, _flash)`.")
		return
	var sig: Signal = source
	if sig.get_object() == null or sig.get_name() == &"":
		push_error("Purr: Simulated.local needs a signal and a function: `Simulated.local(damaged, _flash)`.")
		return
	_hear(sig, fn, false)


# Connects a function to a match signal, or to the copy of it that is emitted once the server confirms it: what was
# connected
static func _hear(sig: Signal, fn: Callable, confirmed: bool) -> Array:
	var on := Signal(_World.verified_of(sig.get_object(), sig.get_name()), sig.get_name()) if confirmed else sig
	fn = _fitted(sig, fn)
	if not on.is_connected(fn):
		on.connect(fn)
	return [on, fn]


# A handler of player_joined that takes the player alone is called with that alone
static func _fitted(sig: Signal, fn: Callable) -> Callable:
	return fn.unbind(1) if sig.get_name() == &"player_joined" and sig.get_object() == _World.hub() and fn.get_argument_count() == 1 else fn


## Runs a function on this machine when a match signal is emitted, once the server confirms it: for a script that isn't
## simulated. In a simulated script, write `#@on(damaged) @local @verified` on the line above the function.
static func verified(source: Variant, fn: Callable) -> void:
	if source is Callable:
		return # Static selectors are bound by the runner.
	if not source is Signal:
		push_error("Purr: pass a signal to Simulated.verified, e.g. `Simulated.verified(damaged, _flash)`.")
		return
	var sig: Signal = source
	if sig.get_object() == null or sig.get_name() == &"":
		push_error("Purr: Simulated.verified needs a signal and a function: `Simulated.verified(damaged, _score)`.")
		return
	_hear(sig, fn, true)


## `Simulated.command(fn).dev().local()` lets this machine's console call a typed method of a script that isn't simulated.
## In a simulated script, write `#@command @with_ownership`, `#@command @sender` or `#@command @dev @local` on the line
## above the function.
static func command(fn: Callable) -> _Command:
	var entry := _Command.new()
	entry.fn = fn
	return entry


## Sends a command to a node, with its values in order:
##   Simulated.send_command(arena.rename, [3])
##   Simulated.send_command(arena.restart)
## A command of a .purr file that no node is sent is of its namespace: `Simulated.send_command(Duel.restart, [3])`.
static func send_command(fn: Callable, values: Array = []) -> bool:
	var space := fn.get_object() as GDScript
	if not fn.is_valid() or not (fn.get_object() is Node or space != null):
		push_error("Purr: Simulated.send_command needs a node's command method: `Simulated.send_command(arena.rename, [3])`.")
		return false
	var tree := Engine.get_main_loop() as SceneTree
	var runner := tree.root.get_node_or_null("Purr") if tree else null
	if runner == null:
		push_error("Purr: Simulated.send_command can't send, as " + _Only.no_runner())
		return false
	if space != null:
		return runner.shared_command(space, fn.get_method(), values)
	return runner.command(fn.get_object() as Node, fn.get_method(), values)


## Runs a function of a simulated script on one of the game's worker threads, and gives what it returns when it is
## done, while this machine's frames go on. Await it in this machine's code (`_process`, a local handler, a plain
## script), never in simulated code:
##   var heights: PackedFloat32Array = await Simulated.worker(build_heights, seed, 32)
##   var names: Array[String] = await Simulated.worker(Terrain.biome_names, seed)   # a `static func`, from any script
## The function has only what it is passed, up to eight values, and returns one.
## Without a match it uses an independent queue. Missing compiled code reports an error and returns null.
static func worker(fn: Callable, ...values: Array) -> Variant:
	var task := SimulatedTask.new()
	task._begin(fn, _passed(values, "worker"), "worker", false)
	if task._state == SimulatedTask._PENDING:
		await task._known
	return task._made


## Starts a worker as `Simulated.worker` does, and gives its task at once: to hurry it, stop it, or await it later.
##   var task := Simulated.start_worker(build_heights, seed, 32)
##   task.priority = Simulated.URGENT      # this start; also moves work that still waits for a thread
##   task.cancel()                         # one that waits never starts; one that runs stops soon
##   _heights = await task.done            # a later frame, with what the function returned
## `done` is never emitted in the frame that started the worker, so a later line that awaits it hears it; `task.finished`
## and `task.value` say the same to code that didn't await. What awaits a cancelled task never goes on.
static func start_worker(fn: Callable, ...values: Array) -> SimulatedTask:
	var task := SimulatedTask.new()
	task._begin(fn, _passed(values, "start_worker"), "start_worker", true)
	return task


## A worker's priority, for `Simulated.worker_priority` and a task's `priority`: urgent work starts before normal work,
## and background work last.
const NORMAL := 0
## A worker that starts before the ones with normal priority.
const URGENT := 1
## A worker that starts once nothing more urgent waits.
const BACKGROUND := 2


## The priority of every later start of a worker, unless a start says its own (`task.priority`). It is this machine's:
## call it in `_ready`, or in any of this machine's code, never in simulated code.
##   Simulated.worker_priority(build_heights, Simulated.BACKGROUND)
##   Simulated.worker_priority(Terrain.biome_names, Simulated.URGENT)   # a `static func`, from any script
## A node's class's own is used first, then that of each class it extends.
static func worker_priority(fn: Callable, level: int) -> void:
	var target := fn.get_object()
	if target == null or fn.is_custom():
		push_error("Purr: Simulated.worker_priority needs a function of a simulated script by its name, and its priority: `Simulated.worker_priority(build_heights, Simulated.BACKGROUND)`, or `Simulated.worker_priority(Terrain.build_heights, Simulated.BACKGROUND)` for a `static func` of another script.")
		return
	if not _is_priority(level, "`Simulated.worker_priority`"):
		return
	var home := (target if target is Script else target.get_script()) as Script
	var levels: Dictionary = _state().priorities.get(fn.get_method(), {})
	levels[home] = level
	_state().priorities[fn.get_method()] = levels


# Whether `level` is one of the three priorities: said, as `said` was given it, where it isn't
static func _is_priority(level: int, said: String) -> bool:
	if level == NORMAL or level == URGENT or level == BACKGROUND:
		return true
	push_error("Purr: %s was given %d, and a worker's priority is one of three: Simulated.NORMAL, Simulated.URGENT or Simulated.BACKGROUND. Use one of them." % [said, level])
	return false


# The priority of a start that says none, of `method` as `script`'s code names it: what `worker_priority` set for the
# script, or for the nearest it extends. Else what a node of another class set for the same worker of the game
# (`worker_name`: a function a child class doesn't write again is its parent's worker), and normal
static func _priority_of(script: Script, method: StringName, runner: Object, worker_name: String) -> int:
	var levels: Dictionary = _state().priorities.get(method, {})
	if levels.is_empty():
		return NORMAL
	var at := script
	while at != null:
		if levels.has(at):
			return levels[at]
		at = at.get_base_script()
	if runner != null and worker_name != "":
		for other: Script in levels:
			for candidate: String in _plan(other, method)[0]:
				if runner.has_worker(candidate):
					if candidate == worker_name:
						return levels[other]
					break
	return NORMAL


# The autoload, where its game runs
static func _runner() -> Node:
	var tree := Engine.get_main_loop() as SceneTree
	var runner := tree.root.get_node_or_null("Purr") if tree else null
	if runner == null or runner.simulation == null or not runner.simulation.is_running():
		return null
	return runner


# No scene or autoload is needed. Retain the queue on the main loop, separately from any match.
static func _worker_host() -> Object:
	var runner := _runner()
	if runner:
		return runner
	var state := _state()
	if state.has("queue"):
		return state.queue
	if not OS.has_feature("web") and not ClassDB.class_exists(&"PurrSimulation"):
		return null
	# A managed wrapper may outlive the main loop. Keep the native resource with the loop itself.
	var library := _NativeLibrary.new()
	if not library.bridge.open_workers(PurrRunner.default_game_folder(), library.path):
		return null
	var queue := PurrRunner.WorkerQueue.new()
	queue.independent = true
	queue.simulation = library.bridge
	state.worker_library = library
	state.queue = queue
	return queue


# What a parameter of `worker` holds when nothing was passed for it


# The values a call was passed, up to eight (a worker's function has only what it is passed).
# A variadic list rather than eight defaults: a default would be an object kept in a static var, which Godot never frees
static func _passed(given: Array, starter: String) -> Array:
	if given.size() > 8:
		push_error("Purr: Simulated.%s passes a worker at most eight values, and this call passes %d. Put the rest in an Array or a Dictionary and pass that." % [starter, given.size()])
		given.resize(8)
	return given


# The scripts were built again while the game runs: their functions may return other types
static func _forget_workers() -> void:
	_state().workers.clear()
	_state().said.clear()
	_state().erase("data")


# The scripts' data classes, which a worker may take and return: read from the built game when first asked for, since a
# worker needs no match
static func _data() -> PurrData:
	var state := _state()
	if not state.has("data"):
		var made := PurrData.new()
		var path := PurrRunner.map_file(PurrRunner.default_game_folder())
		var built: Variant = JSON.parse_string(FileAccess.get_file_as_string(path)) if FileAccess.file_exists(path) else null
		if built is Dictionary:
			made.read(built.get("data", {}))
		state.data = made
	return state.data


# `_worker_plan` of a script's function, worked out once until the scripts are built again
static func _plan(script: Script, method: StringName) -> Array:
	var known: Dictionary = _state().workers.get(script, {})
	var plan: Array = known.get(method, [])
	if plan.is_empty():
		plan = _worker_plan(script, method)
		known[method] = plan
		_state().workers[script] = known
	return plan


# For a script's function: the names its worker may have in the game (`<Class>_<function>`, for the script and each
# script it extends, as the build names a class), and what the function says it returns
static func _worker_plan(script: Script, method: StringName) -> Array:
	var names := PackedStringArray()
	var returns := {}
	var at := script
	while at != null:
		var cname := PurrSchema.class_of(at)
		names.append("%s_%s" % [cname, method])
		if returns.is_empty():
			for m in at.get_script_method_list():
				if m.name == method:
					returns = m.get("return", {})
					break
		at = at.get_base_script()
	if names.is_empty():
		names.append(String(method))
	return [names, returns]


const _VALUE_TYPES := {"bool": TYPE_BOOL, "int": TYPE_INT, "float": TYPE_FLOAT, "String": TYPE_STRING,
	"Vector2": TYPE_VECTOR2, "Vector2i": TYPE_VECTOR2I, "Vector3": TYPE_VECTOR3, "Vector3i": TYPE_VECTOR3I,
	"Vector4": TYPE_VECTOR4, "Quaternion": TYPE_QUATERNION, "Color": TYPE_COLOR, "Rect2": TYPE_RECT2,
	"Rect2i": TYPE_RECT2I, "AABB": TYPE_AABB}


# What the game is to hand a list back as (PurrRunner.work_start), by the type the worker's function says it returns:
# packed (-1), an Array (0), or an Array of a type
static func _lists_as(returns: Dictionary) -> int:
	var type: int = returns.get("type", TYPE_NIL)
	if type != TYPE_NIL and type != TYPE_ARRAY:
		return -1
	return _VALUE_TYPES.get(returns.get("hint_string", ""), 0) if returns.get("hint", PROPERTY_HINT_NONE) == PROPERTY_HINT_ARRAY_TYPE else 0


# What a worker returned, as the type its function says it returns: a list of text or structs comes as an Array of any,
# and a map as a Dictionary of any, which a typed variable (`Array[String]`, `Dictionary[int, float]`) doesn't take
static func _made(value: Variant, returns: Dictionary) -> Variant:
	var type: int = returns.get("type", TYPE_NIL)
	var hint: int = returns.get("hint", PROPERTY_HINT_NONE)
	var of: String = returns.get("hint_string", "")
	if type == TYPE_NIL:
		return value
	if type == TYPE_ARRAY and value is Array:
		if hint == PROPERTY_HINT_ARRAY_TYPE and _VALUE_TYPES.has(of) and value.get_typed_builtin() != _VALUE_TYPES[of]:
			return Array(value, _VALUE_TYPES[of], &"", null)
		return value
	if type == TYPE_DICTIONARY and value is Dictionary:
		var key := of.get_slice(";", 0)
		var held := of.get_slice(";", 1)
		if hint == PROPERTY_HINT_DICTIONARY_TYPE and _VALUE_TYPES.has(key) and _VALUE_TYPES.has(held):
			return Dictionary(value, _VALUE_TYPES[key], &"", null, _VALUE_TYPES[held], &"", null)
		return value
	if typeof(value) == type:
		return value
	return type_convert(value, type)


## Runs a lambda once on this machine after the tick. Simulated code only.
static func view(_fn: Callable) -> void:
	_Only.say("Simulated.view")


## Runs a lambda once on this machine after the server confirms the tick. Simulated code only.
static func view_verified(_fn: Callable) -> void:
	_Only.say("Simulated.view_verified")


## Declares a view call: a local function (`_play_hit`) that simulated code calls. The call is sent with the tick, and each
## machine runs the function once after it, with the values it was handed.
## @deprecated: Write `#@view_call` on the line above the function.
static func view_call(_fn: Callable) -> void:
	pass


## A view call that waits until the server confirms the tick.
## @deprecated: Write `#@view_call @verified` on the line above the function.
static func view_call_verified(_fn: Callable) -> void:
	pass


# What the runner emits events of the whole match on, and each object's verified copies of its signals
class _World:
	# Made when first asked for, and kept by the main loop: a static var holding it would tie this script to an object of
	# its own and leak both at exit
	static func hub() -> _Hub:
		var loop := Engine.get_main_loop()
		var made: _Hub = loop.get_meta(&"_purr_hub") if loop.has_meta(&"_purr_hub") else null
		if made == null:
			made = _Hub.new()
			loop.set_meta(&"_purr_hub", made)
		return made

	class _Hub:
		extends RefCounted
		@warning_ignore("unused_signal")
		signal tick(delta: float)
		@warning_ignore("unused_signal")
		signal player_joined(player: int, rejoined: bool)
		@warning_ignore("unused_signal")
		signal player_left(player: int)

	# Something on this machine waits for the server to confirm what it hears, which the runner tells the match. C#'s
	# bridge says it here too
	static func waits() -> void:
		Engine.get_main_loop().set_meta(WAITS, true)

	const WAITS := &"_purr_waits"

	# The object, kept in its owner's meta so it goes with it, whose user signals are the owner's verified copies
	static func verified_of(owner: Object, sig: StringName) -> Object:
		waits()
		var copies: Object = owner.get_meta(&"_purr_verified") if owner.has_meta(&"_purr_verified") else null
		if copies == null:
			copies = RefCounted.new()
			owner.set_meta(&"_purr_verified", copies)
		if not copies.has_user_signal(sig):
			var args := []
			for s in owner.get_signal_list():
				if s.name == sig:
					args = s.args
			copies.add_user_signal(sig, args)
		return copies

	# The verified copies of an owner's signals, null where none was asked for
	static func verified_if_any(owner: Object) -> Object:
		return owner.get_meta(&"_purr_verified") if owner.has_meta(&"_purr_verified") else null


## Every node of a simulated class in the match.
static func find_all(type: Script) -> Array:
	var runner := _runner()
	if runner != null and type is GDScript and _is_simulated(type):
		var known = runner._nodes_of(type)
		if known != null:
			return known
	var out := []
	var tree := Engine.get_main_loop() as SceneTree
	if tree and tree.current_scene:
		# Pick once for the requested script. Standard Godot has no CSharpScript type to reference directly.
		var alive := &"Alive" if type and type.is_class(&"CSharpScript") else &"alive"
		_find(tree.current_scene, type, alive, out)
		# A node kept across scene changes (reparent(get_tree().root)) is the match's beside the current scene
		for top in tree.root.get_children():
			if top != tree.current_scene and (top.get(&"alive") != null or top.has_method(&"_PurrSetEntity")):
				_find(top, type, alive, out)
	return out


## Every scene of the project whose root is of a simulated class, or of one that extends it, by their paths' order. The build
## finds them where simulated code calls this, or loads a scene by a path worked out as the game runs.
static func scenes(type: Script) -> Array[PackedScene]:
	var runner := _runner()
	if runner == null or type == null:
		return []
	return runner._scenes_of(PurrSchema.class_of(type))


static func _find(node: Node, type: Script, alive: StringName, out: Array) -> void:
	if node.get(alive) and _is_a(node.get_script() as Script, type):
		out.append(node)
	for child in node.get_children():
		_find(child, type, alive, out)


# Whether a class is one of the match's: it extends one of the addon's bases
static func _is_simulated(script: Script) -> bool:
	while script:
		if script.resource_path.begins_with("res://addons/purr/runtime/simulated_"):
			return true
		script = script.get_base_script()
	return false


# Whether a script is `type` or extends it (a Boss is found among the Enemies, as simulated code finds it)
static func _is_a(script: Script, type: Script) -> bool:
	while script:
		if script == type:
			return true
		script = script.get_base_script()
	return false


## The 3D physics world as the owning player saw it, for lag-compensated hits. Simulated code only:
## `var space := Simulated.rewind_3d()`. Returns null when `cheetah/max_rewind` is 0 or that time isn't kept.
static func rewind_3d() -> PhysicsDirectSpaceState3D:
	_Only.say("Simulated.rewind_3d")
	return null


## The 2D physics world as the owning player saw it, for lag-compensated hits. Simulated code only:
## `var space := Simulated.rewind_2d()`. Returns null when `cheetah/max_rewind` is 0 or that time isn't kept.
static func rewind_2d() -> PhysicsDirectSpaceState2D:
	_Only.say("Simulated.rewind_2d")
	return null

# What the workers keep between calls: what each script's functions start, what was said, the priorities set, and
# the tasks start_worker gave (each kept until said or let go). Kept by the main loop: a static var read here would
# tie this script to itself and leak it at exit, as _look's once is
static func _state() -> Dictionary:
	var loop := Engine.get_main_loop()
	if loop == null:
		return {"workers": {}, "said": {}, "priorities": {}, "tasks": {}}
	if not loop.has_meta(&"_purr_workers"):
		loop.set_meta(&"_purr_workers", {"workers": {}, "said": {}, "priorities": {}, "tasks": {}})
	return loop.get_meta(&"_purr_workers")


# PurrSimulation derives from Object. Tie its lifetime to this main loop's cache.
class _NativeLibrary extends RefCounted:
	var bridge: Object = PurrWebSimulation.new() if OS.has_feature("web") else ClassDB.instantiate(&"PurrSimulation")
	var path: String = "" if OS.has_feature("web") else Simulated._native_library()

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE and is_instance_valid(bridge):
			if bridge.is_running():
				bridge.close()
			bridge.free()


## Runs compiled code synchronously. A packed array belongs to the caller, including every write.
static func native(fn: Callable, ...values: Array) -> Variant:
	var script := fn.get_object() as Script
	if script == null or fn.is_custom() or not fn.is_valid():
		push_error("Simulated.native needs a static function, e.g. Simulated.native(Terrain.scale, heights).")
		return null
	var plan := _plan(script, fn.get_method())
	var state := _state()
	if not state.has("native"):
		if not OS.has_feature("web") and not ClassDB.class_exists(&"PurrSimulation"):
			push_error("Install the Cheetah GDExtension and rebuild the game before calling Simulated.native.")
			return null
		state.native = _NativeLibrary.new()
	if plan.size() < 3:
		var id := 2166136261
		for byte in plan[0][0].to_utf8_buffer():
			id = ((id ^ byte) * 16777619) & 0xffffffff
		plan.append(id)
	var result: Array = state.native.bridge.native_call(state.native.path, plan[2], plan[1].get("type", TYPE_NIL), values)
	if result.is_empty():
		state.erase("native")
		push_error("Simulated.native could not call %s. Check argument types and rebuild Cheetah before running the game." % plan[0][0])
		return null
	return result[0]


static func _native_library() -> String:
	var suffix := ".dll" if OS.has_feature("windows") else (".dylib" if OS.has_feature("macos") else ".so")
	if OS.has_feature("editor"):
		var folder := ProjectSettings.globalize_path("res://.godot/purr")
		var newest := -1
		if DirAccess.dir_exists_absolute(folder):
			for file in DirAccess.get_files_at(folder):
				if file.begins_with("game-") and file.ends_with(suffix):
					var number := file.get_basename().trim_prefix("game-")
					if number.is_valid_int():
						newest = maxi(newest, int(number))
		return folder.path_join("game-%d%s" % [newest, suffix]) if newest >= 0 else ""
	if OS.has_feature("android"):
		return "libpurr_game.so"
	var beside := OS.get_executable_path().get_base_dir()
	if OS.has_feature("macos"):
		beside = beside.get_base_dir().path_join("Resources")
	return beside.path_join("purr/game" + suffix)
