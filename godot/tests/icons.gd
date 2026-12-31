## Every node of the addon's that a developer adds or extends has a picture of its own in the editor, in GDScript and in
## C#.
extends SceneTree

const ICONS := "res://addons/purr/icons/"
const OWN := ["PurrConsensus", "PurrInspected", "PurrTravel"]   # the runner's own, which nobody adds


func _init() -> void:
	var wrong: Array[String] = []
	var seen := 0
	for c in ProjectSettings.get_global_class_list():
		if not str(c.path).begins_with("res://addons/purr/runtime/") or c["class"] in OWN:
			continue
		var script: Script = load(c.path)
		if not ClassDB.is_parent_class(script.get_instance_base_type(), "Node"):
			continue
		seen += 1
		if c.icon != ICONS + c["class"] + ".svg":
			wrong.append("%s needs @icon(\"%s%s.svg\") on its first line, and has \"%s\"" % [c.path, ICONS, c["class"], c.icon])
	for file in DirAccess.get_files_at(ICONS):
		if not file.ends_with(".svg"):
			continue
		var picture := load(ICONS + file) as Texture2D
		if picture == null or picture.get_size() != Vector2(16, 16):
			wrong.append("%s isn't a picture of 16 pixels: run node tools/icons/render.mjs" % [ICONS + file])
		var code := "res://addons/purr/csharp/Api/" + file.get_basename() + ".cs"
		if FileAccess.file_exists(code) and not FileAccess.get_file_as_string(code).contains("[Icon(\"" + ICONS + file + "\")]"):
			wrong.append("%s needs [Icon(\"%s%s\")] on its class" % [code, ICONS, file])
	if seen == 0:
		wrong.append("no node of the addon's is among the project's classes: import the project first")
	for line in wrong:
		printerr("FAIL: ", line)
	print("icons: %d nodes, %d wrong" % [seen, wrong.size()])
	quit(1 if wrong else 0)
