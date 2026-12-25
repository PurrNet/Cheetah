## An autoload the authenticator asks, as a store's is (Steam's): beside a dedicated server it's there too
extends Node


func later() -> void:
	await get_tree().create_timer(0.1).timeout


func word() -> String:
	var rules: Dictionary = JSON.parse_string(FileAccess.get_file_as_string("res://tests/auth/door.json"))
	return rules.word
