## The signals of a .purr namespace's events, as `Duel.hit`. A class has no signals of its own, so each namespace that some
## script uses has an object with them, which the runner emits them on. (The main loop keeps them: a static var would tie
## the namespace's script to itself and leak it at exit)
extends Object


## The object of the namespace `name`, made of its class `events`
static func of(name: String, events: GDScript) -> Object:
	var loop := Engine.get_main_loop()
	if not loop.has_meta(&"_purr_events"):
		loop.set_meta(&"_purr_events", {})
	var all: Dictionary = loop.get_meta(&"_purr_events")
	if not all.has(name):
		all[name] = events.new()
		var runner: Node = loop.root.get_node_or_null("Purr") if loop is SceneTree else null
		if runner != null and runner.has_method(&"_hear_shared"):
			runner._hear_shared(name, all[name])
	return all[name]


## Those of every namespace that some script used, by its name
static func made() -> Dictionary:
	return Engine.get_main_loop().get_meta(&"_purr_events", {}).duplicate()
