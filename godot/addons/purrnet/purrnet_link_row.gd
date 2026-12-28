## The PurrNet project's link, as Unity shows it on PurrTransport's inspector: the linked project and Unlink, or a
## warning and "Sign In & Link Free Project" (PurrNetProjectLink). At the top of the Cheetah panel, which every project
## with the Cheetah addon has, and of a PurrRunner's inspector.
@tool
class_name PurrNetLinkRow
extends VBoxContainer

## The link shown; the editor's shared one when none is given
var link: PurrNetProjectLink


func _enter_tree() -> void:
	if link == null:
		link = PurrNetProjectLink.shared()
	if not link.changed.is_connected(_fill):
		link.changed.connect(_fill)
	_fill()


func _exit_tree() -> void:
	if link.changed.is_connected(_fill):
		link.changed.disconnect(_fill)


func _fill() -> void:
	for child in get_children():
		remove_child(child)
		child.queue_free()
	if PurrNetProjectLink.linked():
		var line := HBoxContainer.new()
		var name := Label.new()
		name.text = "Project: %s  (Editor & builds)" % PurrNetProjectLink.project_name()
		name.tooltip_text = "Matches on PurrLay, PurrNet's relay, belong to this project and show on its dashboard."
		name.mouse_filter = Control.MOUSE_FILTER_PASS
		name.size_flags_horizontal = Control.SIZE_EXPAND_FILL
		name.clip_text = true
		line.add_child(name)
		var unlink := Button.new()
		unlink.text = "Unlink"
		unlink.tooltip_text = "Unlinks the project here. It stays on purrnet.dev."
		unlink.pressed.connect(func() -> void:
			link.problem = PurrNetProjectLink.unlink()
			link.changed.emit())
		line.add_child(unlink)
		add_child(line)
		if PurrNetProjectLink.needs_sign_in():
			var ask := _warning("Sign in to PurrNet as a member of this project. A Consensus room takes only registered builds, and this editor registers them with your account.")
			var sign_in := Button.new()
			sign_in.text = link.label() if link.busy() else "Sign In"
			sign_in.disabled = link.busy()
			sign_in.pressed.connect(link.start)
			ask.add_child(sign_in)
			add_child(ask)
	else:
		var line: HBoxContainer
		match int(ProjectSettings.get_setting("cheetah/hosting_mode", 1)):   # PurrRunner.HostingMode, less one
			0:
				line = _warning("No PurrNet project linked. Matches use PurrLay's shared test relay, which isn't for production. Link a free project before you ship.")
			1:
				line = _warning("No PurrNet project linked. Rooms work while you play from the editor, but not in exports: Session.open() and Session.join() are refused there until you link a free project.")
			_:
				line = _warning("No PurrNet project linked. This project's Hosting Mode doesn't need one.")
				line.get_child(0).remove_theme_color_override("font_color")
		var button := Button.new()
		button.text = link.label()
		button.disabled = link.busy()
		button.pressed.connect(link.start)
		line.add_child(button)
		if link.projects.size() > 0:
			var picks := OptionButton.new()
			picks.add_item("Your projects...")
			for project in link.projects:
				picks.add_item(str(project.get("name", "")) + (" (member)" if project.get("role") == "member" else ""))
			picks.item_selected.connect(func(index: int) -> void:
				if index > 0:
					link.use(link.projects[index - 1]))
			line.add_child(picks)
		else:
			var existing := Button.new()
			existing.text = "Use Existing..."
			existing.tooltip_text = "Link one of your projects on purrnet.dev. Signs in first if you aren't."
			existing.disabled = link.busy()
			existing.pressed.connect(link.list)
			line.add_child(existing)
		add_child(line)
	if link.problem != "":
		var problem := Label.new()
		problem.text = link.problem
		problem.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		problem.add_theme_color_override("font_color", _color("error_color"))
		add_child(problem)


func _warning(text: String) -> HBoxContainer:
	var line := HBoxContainer.new()
	var warning := Label.new()
	warning.text = text
	warning.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	warning.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	warning.add_theme_color_override("font_color", _color("warning_color"))
	line.add_child(warning)
	return line


func _color(name: String) -> Color:
	return EditorInterface.get_editor_theme().get_color(name, "Editor") if Engine.is_editor_hint() else Color.WHITE
