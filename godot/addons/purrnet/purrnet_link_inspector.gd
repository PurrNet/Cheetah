## The project link at the top of a PurrRunner's inspector, as Unity shows it on PurrTransport's (PurrNetLinkRow).
@tool
extends EditorInspectorPlugin


func _can_handle(object: Object) -> bool:
	return PurrNetProjectLink.shows_on(object)


func _parse_begin(_object: Object) -> void:
	add_custom_control(PurrNetLinkRow.new())
