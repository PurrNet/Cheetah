## Builds the dedicated server that the editor's Play runs for a game whose Hosting Mode is Dedicated Server, as plugin.gd
## does once the game is built.
extends SceneTree

const LocalServer := preload("res://addons/purr/build/purr_local_server.gd")


func _initialize() -> void:
	print("The last server is of this game: %s" % LocalServer.is_current())
	var program := LocalServer.next()
	var build := PurrBuild.new()
	var ok := build.run(true, false, program)
	for d in build.diagnostics:
		printerr(PurrDock.line_of(d))
	if ok:
		LocalServer.made(program)
	quit(0 if ok and LocalServer.is_current() else 1)
