## PurrNet in Godot's editor, where Godot puts a plugin's commands: Project > Tools > PurrNet > PurrNet Packages
## (Ctrl+Shift+Alt+P), the window that installs the PurrNet Cheetah and PurrNet's other Godot packages from
## purrnet.dev, signed in with the same account as Unity's; Paste API Key; and PurrNet for Studios.
@tool
extends EditorPlugin

const PURRNET := "PurrNet"
const EXTENSIONS := "res://.godot/extension_list.cfg"
const STUDIOS_URL := "https://purrnet.dev/studios"
enum Item { PACKAGES, STUDIOS, PASTE_KEY }

var _window: PurrNetPackagesWindow
var _purrnet: PopupMenu         # Project > Tools > PurrNet
var _inspector: EditorInspectorPlugin   # Sign In & Link Free Project, on a PurrRunner's inspector (and the Cheetah panel)


func _enter_tree() -> void:
	# What an earlier install or removal set aside while Godot held it open
	PurrNetCatalog.clean_old()
	_add_menu()
	_inspector = preload("purrnet_link_inspector.gd").new()
	add_inspector_plugin(_inspector)


func _exit_tree() -> void:
	remove_inspector_plugin(_inspector)
	_inspector = null
	_remove_menu()
	if _window:
		_window.queue_free()
		_window = null


# --- Project > Tools > PurrNet: Unity's Tools/PurrNet items that Godot has (Addon Library isn't here: no Asset Store)

func _add_menu() -> void:
	_purrnet = PopupMenu.new()
	_purrnet.add_item("Paste API Key", Item.PASTE_KEY)
	_purrnet.add_item("PurrNet Packages", Item.PACKAGES)
	_purrnet.set_item_accelerator(_purrnet.get_item_index(Item.PACKAGES), KEY_MASK_CTRL | KEY_MASK_SHIFT | KEY_MASK_ALT | KEY_P)
	_purrnet.add_separator()
	_purrnet.add_item("PurrNet for Studios", Item.STUDIOS)
	_purrnet.id_pressed.connect(_on_item)
	add_tool_submenu_item(PURRNET, _purrnet)


func _remove_menu() -> void:
	if _purrnet == null:
		return
	remove_tool_menu_item(PURRNET)
	if is_instance_valid(_purrnet):   # where Godot didn't free the submenu with its item
		_purrnet.queue_free()
	_purrnet = null


func _on_item(id: int) -> void:
	match id:
		Item.PACKAGES: open()
		Item.STUDIOS: OS.shell_open(STUDIOS_URL)
		Item.PASTE_KEY:
			open()
			_window.ask_key()


func _shortcut_input(event: InputEvent) -> void:
	var key := event as InputEventKey
	if key and key.pressed and not key.echo and key.keycode == KEY_P and key.ctrl_pressed and key.shift_pressed and key.alt_pressed:
		open()
		get_viewport().set_input_as_handled()


func open() -> void:
	if _window == null:
		_window = PurrNetPackagesWindow.new()
		_window.editor = self
		EditorInterface.get_base_control().add_child(_window)
	var scale := EditorInterface.get_editor_scale()
	_window.popup_centered(Vector2i(int(900 * scale), int(560 * scale)))
	_window.refresh()


# --- What the window asks of the editor

func base_color() -> Color:
	return EditorInterface.get_editor_settings().get_setting("interface/theme/base_color")


func restart() -> void:
	EditorInterface.restart_editor(true)


func rescan() -> void:
	EditorInterface.get_resource_filesystem().scan()


## Turns an addon's plugin on or off. One with a GDExtension is loaded when Godot starts: it's turned on in the
## project's settings and listed as an extension, for the restart the window offers, rather than now, when its classes
## aren't there yet.
func plugin(addon: String, on: bool) -> void:
	var cfg := "res://addons/%s/plugin.cfg" % addon
	var extensions := _extensions_of(addon)
	if not on:
		if EditorInterface.is_plugin_enabled(addon):
			EditorInterface.set_plugin_enabled(addon, false)
		_list_extensions(extensions, false)
		return
	if not FileAccess.file_exists(cfg):
		return
	if extensions.is_empty():
		EditorInterface.get_resource_filesystem().filesystem_changed.connect(
			func() -> void: EditorInterface.set_plugin_enabled(addon, true), CONNECT_ONE_SHOT)
		return
	var enabled: PackedStringArray = ProjectSettings.get_setting("editor_plugins/enabled", PackedStringArray())
	if not enabled.has(cfg):
		enabled.append(cfg)
		ProjectSettings.set_setting("editor_plugins/enabled", enabled)
		ProjectSettings.save()
	_list_extensions(extensions, true)


func _extensions_of(addon: String) -> PackedStringArray:
	var found := PackedStringArray()
	var folder := "res://addons/" + addon
	if DirAccess.dir_exists_absolute(folder):
		for name in DirAccess.get_files_at(folder):
			if name.ends_with(".gdextension"):
				found.append(folder.path_join(name))
	return found


# Godot's own list of the project's extensions, which it reads as it starts (written as Godot writes it, a path a
# line), with these added or taken out
func _list_extensions(paths: PackedStringArray, on: bool) -> void:
	if paths.is_empty() and on:
		return
	var lines := PackedStringArray()
	if FileAccess.file_exists(EXTENSIONS):
		for line in FileAccess.get_file_as_string(EXTENSIONS).split("\n", false):
			if line.strip_edges() != "":
				lines.append(line.strip_edges())
	for path in paths:
		if on and not lines.has(path):
			lines.append(path)
		elif not on and lines.has(path):
			lines.remove_at(lines.find(path))
	var file := FileAccess.open(EXTENSIONS, FileAccess.WRITE)
	if file:
		file.store_string("\n".join(lines) + ("\n" if lines.size() > 0 else ""))
