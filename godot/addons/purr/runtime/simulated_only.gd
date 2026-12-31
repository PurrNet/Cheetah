## What a function that only simulated code can call says when this machine's own code calls it: the build makes a call in
## simulated code the match's, so one that gets here did nothing. The same for each, with where to write it instead.
extends Object


static func say(what: String) -> void:
	push_error("Purr: %s only works in simulated code: a function with #@simulate, #@on(...) or #@command above it, or one those call." % what)


## What a command of a .purr file says when this machine's own code calls it, as `target.heal(20)`: nothing was sent
static func say_command(command: String, values: int) -> void:
	push_error("Purr: calling %s sends nothing. Send it with `Simulated.send_command(%s%s)`." % [command, "node" + command.substr(command.rfind(".")) \
		if command.count(".") > 1 else command, ", [...]" if values > 0 else ""])


## A simulated node's `entity` as it's made: empty until the match creates it. In a game with no Purr autoload nothing would
## run its code, which the first one in the tree says. (Once is kept by the main loop: a static var would tie this script to
## itself and leak it at exit)
static func entity_of(node: Node) -> Dictionary:
	var tree := Engine.get_main_loop() as SceneTree
	if tree != null and not tree.has_meta(&"_purr_looked") and not Engine.is_editor_hint() and OS.get_thread_caller_id() == OS.get_main_thread_id():
		if tree.root.has_node(^"Purr"):
			tree.set_meta(&"_purr_looked", true)
		else:
			node.tree_entered.connect(_look, CONNECT_ONE_SHOT | CONNECT_DEFERRED)   # (the autoloads are still being added)
	return {}


static func _look() -> void:
	var tree := Engine.get_main_loop() as SceneTree
	if tree == null or tree.has_meta(&"_purr_looked"):
		return
	tree.set_meta(&"_purr_looked", true)
	if not tree.root.has_node(^"Purr"):
		push_error("Purr: this game's simulated scripts don't run, as " + no_runner())


## Why the project has no Purr autoload, and what to do: said by everything that needs it
static func no_runner() -> String:
	var plugins: PackedStringArray = ProjectSettings.get_setting("editor_plugins/enabled", PackedStringArray())
	if not plugins.has("res://addons/purr/plugin.cfg"):
		return "the plugin is off. Turn on PurrNet Cheetah in Project > Project Settings > Plugins."
	return ("the project has no Purr autoload, which the plugin adds when the editor opens the project and a build adds " +
		"when it runs. Build the game (Project > Tools > Cheetah: Build, or `PurrBuild.new().run(true)` in a script), " +
		"or add `Purr=\"*res://addons/purr/runtime/purr_runner.gd\"` under [autoload] in project.godot.")
