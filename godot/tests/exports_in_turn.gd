## An editor plugin of export_players.mjs's: exports presets one after another in one session of the editor, as a
## developer does. PURR_TEST_EXPORTS has each on a line, its preset and its file with a tab between, and each is
## answered with "#exported <preset>: <error>"
@tool
extends EditorPlugin


# What Godot gives a script its presets by
class Presets extends EditorExportPlugin:
	var seen := {}   # [platform, preset] by the preset's name

	func _get_name() -> String:
		return "ExportsInTurn"

	func _supports_platform(_platform: EditorExportPlatform) -> bool:
		return true

	func _get_export_options_overrides(platform: EditorExportPlatform) -> Dictionary:
		seen[get_export_preset().get_preset_name()] = [platform, get_export_preset()]
		return {}


var _presets := Presets.new()
var _left := OS.get_environment("PURR_TEST_EXPORTS").split("\n", false)
var _frames := 0


func _enter_tree() -> void:
	add_export_plugin(_presets)


func _exit_tree() -> void:
	remove_export_plugin(_presets)


func _process(_delta: float) -> void:
	_frames += 1
	if EditorInterface.get_resource_filesystem().is_scanning() or _frames < 240:
		return
	if _left.is_empty():
		set_process(false)
		get_tree().quit()
		return
	var preset := _left[0].get_slice("\t", 0)
	var file := _left[0].get_slice("\t", 1)
	_left.remove_at(0)
	if not _presets.seen.has(preset):
		print("#exported %s: there's no such preset" % preset)
		return
	var platform: EditorExportPlatform = _presets.seen[preset][0]
	print("#exported %s: %s" % [preset, error_string(platform.export_project(_presets.seen[preset][1], false, file))])
