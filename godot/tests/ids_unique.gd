## After a build: every node of godot.json has its own id, as GodotSource names a node by it. Two node paths whose
## hashes are the same (the rig's Enemy5vck4m and Enemyuvyah9) are still two nodes.
extends SceneTree


func _initialize() -> void:
	var nodes: Array = JSON.parse_string(FileAccess.get_file_as_string(PurrBuild.OUT.path_join("godot.json"))).nodes
	var of := {}
	var failures := PackedStringArray()
	for n: Dictionary in nodes:
		if of.has(n.id):
			failures.append("%s and %s have the same id %d: the match shows one node's entity on the other" % [of[n.id], n.path, n.id])
		of[n.id] = n.path
	for name in ["Enemy5vck4m", "Enemyuvyah9"]:
		if not of.values().has(name):
			failures.append("%s isn't among godot.json's nodes" % name)
	for f in failures:
		printerr("FAIL: " + f)
	if failures.is_empty():
		print("ok: %d nodes, each with its own id" % nodes.size())
	quit(1 if failures else 0)
