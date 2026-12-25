## Builds the project's game as build_game.gd does, and passes when the build is refused with an error that says the
## words the EXPECT variable lists, separated by "|": a mistake the developer makes is said before Play, never a game
## that runs with it.
extends SceneTree


func _initialize() -> void:
	var build := PurrBuild.new()
	var ok := build.run(true)
	var said := ""
	for d in build.diagnostics:
		if d.severity == "error":
			said += PurrDock.line_of(d) + "\n"
	var missing := Array(OS.get_environment("EXPECT").split("|", false)).filter(func(w: String) -> bool: return not w in said)
	if ok or said == "":
		printerr("FAIL: the build went through, and should have been refused with an error naming %s" % OS.get_environment("EXPECT"))
		quit(1)
	elif not missing.is_empty():
		printerr("FAIL: the build was refused, and its errors don't say %s:\n%s" % [str(missing), said])
		quit(1)
	else:
		print("ok: refused: " + said)
		quit(0)
