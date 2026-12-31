## A developer's Inspector on the nodes of the game their editor plays (Remote, in the Scene dock), with no window: clicks
## nodes in that tree, types a value in a row, and says what it shows.
@tool
extends RefCounted


func look(ids: Array) -> void:
	for tree in EditorInterface.get_base_control().find_children("*", "EditorDebuggerTree", true, false):
		tree.emit_signal(&"objects_selected", ids.map(func(id: Variant) -> int: return int(id)), 0)


## `part` of the value is what was typed ("x"), "" for all of it. False where the row isn't there, or can't be typed in
func type(property: String, value: Variant, part := &"") -> bool:
	for row: EditorProperty in _rows():
		if _name(row) == property and not row.read_only:
			row.emit_changed(row.get_edited_property(), value, part)
			return true
	return false


func says() -> Dictionary:
	var out := {"path": "", "rows": {}, "fixed": [], "note": ""}
	var object := EditorInterface.get_inspector().get_edited_object()
	if object == null or object.get_class() != "EditorDebuggerRemoteObjects":
		return out
	out.path = str(object.get(&"Node/path"))
	for row: EditorProperty in _rows():
		out.rows[_name(row)] = var_to_str(object.get(row.get_edited_property()))
		if row.read_only:
			out.fixed.append(_name(row))
	for label: Label in EditorInterface.get_inspector().find_children("*", "Label", true, false):
		if label.visible and label.text.begins_with("These values"):
			out.note = label.text
	return out


func _rows() -> Array:
	return EditorInterface.get_inspector().find_children("*", "EditorProperty", true, false)


func _name(row: EditorProperty) -> String:
	return String(row.get_edited_property()).trim_prefix("Members/")
