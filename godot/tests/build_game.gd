## Builds the project's game as the editor does before Play (PurrBuild), with the purr the PURR variable names, and
## says every problem and hint as the editor's Cheetah panel would. A warning fails it too.
extends SceneTree


func _initialize() -> void:
	var build := PurrBuild.new()
	var ok := build.run(true)
	for d in build.diagnostics + build.hints:
		(print if d.severity != "error" else printerr).call(PurrDock.line_of(d))
	if not ok:
		printerr("FAIL: the build failed; purr said:\n" + build.output)
		quit(1)
		return
	if not build.diagnostics.is_empty():
		printerr("FAIL: the demo builds with no warnings, and had %d (above): what the lowering writes is held to that too" % build.diagnostics.size())
		quit(1)
		return
	var nodes = JSON.parse_string(FileAccess.get_file_as_string(PurrBuild.OUT.path_join("godot.json")))
	print("built: %d simulated nodes of the main scene" % nodes.nodes.size())
	quit(0)
