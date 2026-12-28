## **Make Simulated...** in the menu of a right-click on scripts and folders: the FileSystem dock's and the script list's
@tool
extends EditorContextMenuPlugin

var ask: Callable   # given the paths


func _popup_menu(paths: PackedStringArray) -> void:
	var ours := PackedStringArray()
	for path in paths:
		if path.get_extension() in ["gd", "cs"] or DirAccess.dir_exists_absolute(path):
			ours.append(path)
	if not ours.is_empty():
		add_context_menu_item("Make Simulated...", func(_given: Variant) -> void: ask.call(ours))
