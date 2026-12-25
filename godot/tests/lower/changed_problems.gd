class_name BadChanged
extends SimulatedIdentity

var heat := 0.0
var label := ""
var _local_only := 0.0


func _ready() -> void:
	Simulated.changed("missing", _on_missing)
	Simulated.changed("_local_only", _on_local)
	Simulated.changed("label", _on_label)
	Simulated.changed_local(heat, _on_unquoted)
	Simulated.changed("heat", _on_wrong_type)
	Simulated.changed("heat", _on_too_many)


func _on_missing() -> void:
	pass


func _on_local() -> void:
	pass


func _on_label() -> void:
	pass


func _on_unquoted(_v: float) -> void:
	pass


func _on_wrong_type(_v: int) -> void:
	pass


func _on_too_many(_a: float, _b: float, _c: float) -> void:
	pass
