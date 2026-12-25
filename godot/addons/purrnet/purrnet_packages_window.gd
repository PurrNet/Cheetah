## PurrNet Packages, as Unity's window of that name: the Godot packages purrnet.dev has, by category, searched; one
## picked shows its versions, what this project has, Install/Update/Remove and its release notes. A package with a
## GDExtension is loaded when Godot starts, so an install, update or removal of one offers a restart.
@tool
class_name PurrNetPackagesWindow
extends Window

## Does what only the editor can: `restart()`, `plugin(name, on)`, `rescan()` (plugin.gd's; a test's stands in)
var editor: Object
var addons := PurrNetCatalog.ADDONS

## The purrnet.dev sign-in (the same accounts and key as Unity's window)
var auth := PurrNetAuth.new()

var _client := PurrNetClient.new()
var _user := {}             # /api/me's answer while signed in
var _packages: Array[Dictionary] = []
var _error := ""
var _loading := false
var _busy := ""             # the package being installed or removed, "" when none
var _selected := -1
var _dark := true

var _tree: Tree
var _search: LineEdit
var _detail: VBoxContainer
var _update_all: Button
var _refresh: Button
var _account: HBoxContainer
var _status: Label

const _WEBSITE := "https://purrnet.dev/packages/"
const _PROFILE := "https://purrnet.dev/profile"


func _init() -> void:
	title = "PurrNet Packages"
	min_size = Vector2i(520, 350)
	wrap_controls = true
	transient = true
	exclusive = false
	close_requested.connect(hide)
	add_child(_client)
	add_child(auth)
	auth.changed.connect(_on_auth_changed)


func _ready() -> void:
	_dark = _is_dark()
	_build()
	refresh()


## Lists the packages again from purrnet.dev
func refresh() -> void:
	if _loading or _busy != "":
		return
	_loading = true
	_show_list()
	if PurrNetAuth.api_key() != "" and _user.is_empty():
		var me := await _client.fetch_me()
		_user = me.user
		_show_account()
	var got := await _client.fetch_catalog()
	_loading = false
	_error = got.error
	_packages.assign(got.packages)
	if _selected >= _packages.size():
		_selected = -1
	_show_list()


# --- Look: Unity's window's colors, dark and light

func _c(dark: Color, light: Color) -> Color:
	return dark if _dark else light

func _header_bg() -> Color: return _c(Color(0.17, 0.17, 0.17), Color(0.8, 0.8, 0.8))
func _accent() -> Color: return _c(Color(0.4, 0.7, 1), Color(0.05, 0.32, 0.6))
func _installed() -> Color: return _c(Color(0.4, 0.8, 0.4), Color(0.15, 0.4, 0.18))
func _update() -> Color: return _c(Color(1, 0.76, 0.28), Color(0.5, 0.32, 0.02))
func _list_bg() -> Color: return _c(Color(0.2, 0.2, 0.2), Color(0.84, 0.84, 0.84))
func _category_bg() -> Color: return _c(Color(0.16, 0.16, 0.16), Color(0.76, 0.76, 0.76))
func _muted() -> Color: return _c(Color(0.7, 0.7, 0.7), Color(0.3, 0.3, 0.3))
func _selected_bg() -> Color: return _c(Color(0.17, 0.36, 0.53), Color(0.66, 0.79, 0.9))


func _is_dark() -> bool:
	if editor != null and editor.has_method("base_color"):
		return editor.base_color().get_luminance() < 0.5
	return true


func _panel(color: Color) -> StyleBoxFlat:
	var box := StyleBoxFlat.new()
	box.bg_color = color
	return box


func _build() -> void:
	var root := VBoxContainer.new()
	root.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	root.add_theme_constant_override("separation", 0)
	add_child(root)

	# Header: the logo, the title, Update All and Refresh
	var header := PanelContainer.new()
	header.custom_minimum_size.y = 42
	header.add_theme_stylebox_override("panel", _panel(_header_bg()))
	root.add_child(header)
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 8)
	header.add_child(row)
	row.add_child(_gap(2))
	var logo := TextureRect.new()
	logo.texture = load("res://addons/purrnet/icons/purricon.png") if ResourceLoader.exists("res://addons/purrnet/icons/purricon.png") else null
	logo.custom_minimum_size = Vector2(28, 28)
	logo.expand_mode = TextureRect.EXPAND_IGNORE_SIZE
	logo.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	logo.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	row.add_child(logo)
	var name_label := Label.new()
	name_label.text = "PurrNet Packages"
	name_label.add_theme_font_size_override("font_size", 16)
	name_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	row.add_child(name_label)
	_account = HBoxContainer.new()
	_account.add_theme_constant_override("separation", 6)
	_account.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	row.add_child(_account)
	_update_all = Button.new()
	_update_all.custom_minimum_size = Vector2(100, 22)
	_update_all.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	_update_all.modulate = _update()
	_update_all.pressed.connect(_on_update_all)
	row.add_child(_update_all)
	_refresh = Button.new()
	_refresh.text = "Refresh"
	_refresh.custom_minimum_size = Vector2(68, 22)
	_refresh.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	_refresh.pressed.connect(refresh)
	row.add_child(_refresh)
	row.add_child(_gap(2))

	# The list on the left, the picked package on the right
	var split := HSplitContainer.new()
	split.size_flags_vertical = Control.SIZE_EXPAND_FILL
	split.split_offset = 240
	root.add_child(split)
	var left := VBoxContainer.new()
	left.custom_minimum_size.x = 180
	left.add_theme_constant_override("separation", 0)
	split.add_child(left)
	var search_row := PanelContainer.new()
	search_row.add_theme_stylebox_override("panel", _panel(_list_bg()))
	left.add_child(search_row)
	_search = LineEdit.new()
	_search.placeholder_text = "Search"
	_search.clear_button_enabled = true
	_search.text_changed.connect(func(_t: String) -> void: _show_list())
	search_row.add_child(_search)
	_tree = Tree.new()
	_tree.hide_root = true
	_tree.columns = 2
	_tree.set_column_expand(1, false)
	_tree.set_column_custom_minimum_width(1, 72)
	_tree.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_tree.add_theme_stylebox_override("panel", _panel(_list_bg()))
	_tree.item_selected.connect(_on_item_selected)
	left.add_child(_tree)

	var scroll := ScrollContainer.new()
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	split.add_child(scroll)
	var margin := MarginContainer.new()
	margin.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	for side in ["left", "right", "top", "bottom"]:
		margin.add_theme_constant_override("margin_" + side, 12)
	scroll.add_child(margin)
	_detail = VBoxContainer.new()
	_detail.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_detail.add_theme_constant_override("separation", 8)
	margin.add_child(_detail)

	_status = Label.new()
	_status.add_theme_color_override("font_color", _muted())
	_status.visible = false
	root.add_child(_status)
	_show_account()


func _gap(width: int) -> Control:
	var gap := Control.new()
	gap.custom_minimum_size.x = width
	return gap


# --- The account: Sign In and Paste API Key, or who is signed in and Sign Out, as Unity's window

func _show_account() -> void:
	if _account == null:
		return
	for child in _account.get_children():
		child.queue_free()
	if auth.signing_in():
		_account.add_child(_small_label("Finish signing in in your browser..."))
		_account.add_child(_small_button("Cancel", func() -> void: auth.cancel(); _show_account()))
	elif PurrNetAuth.api_key() != "":
		if not _user.is_empty():
			_account.add_child(_small_label(str(_user.get("username", ""))))
		_account.add_child(_small_button("Sign Out", sign_out))
	else:
		_account.add_child(_small_button("Sign In", func() -> void: auth.sign_in()))
		_account.add_child(_small_button("Paste API Key", ask_key))


func _small_label(text: String) -> Label:
	var label := Label.new()
	label.text = text
	label.add_theme_color_override("font_color", _muted())
	return label


func _small_button(text: String, pressed: Callable) -> Button:
	var button := Button.new()
	button.text = text
	button.custom_minimum_size.y = 22
	button.pressed.connect(pressed)
	return button


func _on_auth_changed() -> void:
	_show_account()
	if auth.problem != "":
		_say("Not signed in", auth.problem)
	elif PurrNetAuth.api_key() != "" and not auth.signing_in():
		_user = {}
		refresh()


## Who is signed in ("" when nobody): the test's look
func account() -> String:
	return str(_user.get("username", ""))


## Forgets the key; the list is asked for again as nobody
func sign_out() -> void:
	auth.cancel()
	PurrNetAuth.clear()
	_user = {}
	_show_account()
	refresh()


## Opens a field for an API key from the purrnet.dev profile, as Unity's Paste API Key does
func ask_key() -> void:
	var dialog := ConfirmationDialog.new()
	dialog.title = "PurrNet API Key"
	dialog.ok_button_text = "Sign In"
	var box := VBoxContainer.new()
	var help := _text("Paste the API key from your purrnet.dev profile, then press Sign In.")
	box.add_child(help)
	var field := LineEdit.new()
	field.secret = true
	field.placeholder_text = "API key"
	field.custom_minimum_size.x = 360
	box.add_child(field)
	var link := LinkButton.new()
	link.text = "Get the API key on purrnet.dev"
	link.uri = _PROFILE
	box.add_child(link)
	dialog.add_child(box)
	dialog.register_text_enter(field)
	dialog.confirmed.connect(func() -> void:
		var why: String = await paste_key(field.text)
		if why != "":
			_say("Not signed in", why))
	dialog.visibility_changed.connect(func() -> void:
		if not dialog.visible:
			dialog.queue_free())
	add_child(dialog)
	dialog.popup_centered()
	field.grab_focus()


## Signs in with a pasted key, once purrnet.dev says it is good. "" or why not
func paste_key(key: String) -> String:
	key = key.strip_edges()
	if key == "":
		return "Paste an API key first. Copy it from %s." % _PROFILE
	var why := PurrNetAuth.keep(key)
	if why != "":
		return why
	var me := await _client.fetch_me()
	if me.get("refused", false):
		PurrNetAuth.clear()
		return "This API key isn't valid. Copy it again from %s." % _PROFILE
	auth.cancel()
	_user = me.user
	_show_account()
	refresh()
	if me.error != "":
		return "The key was saved, but the account couldn't be checked. " + me.error
	return ""


# --- The list

func _show_list() -> void:
	if _tree == null:
		return
	_refresh.disabled = _loading or _busy != ""
	var updates := _packages.filter(func(p) -> bool: return not PurrNetCatalog.update_of(p, addons).is_empty())
	_update_all.visible = updates.size() > 0 or _busy == "*"
	_update_all.text = "Updating..." if _busy == "*" else "Update All (%d)" % updates.size()
	_update_all.disabled = _busy != "" or _loading
	_tree.clear()
	var root := _tree.create_item()
	var needle := _search.text.strip_edges().to_lower()
	var category: TreeItem = null
	var category_name := "\n"   # none yet
	for i in _packages.size():
		var p: Dictionary = _packages[i]
		if needle != "" and not (needle in str(p.get("display_name", "")).to_lower() or needle in str(p.get("description", "")).to_lower()):
			continue
		var cat := str(p.get("category")) if p.get("category") != null else "Other"
		if cat != category_name:
			category_name = cat
			category = _tree.create_item(root)
			category.set_text(0, cat.to_upper())
			category.set_selectable(0, false)
			category.set_selectable(1, false)
			category.set_custom_bg_color(0, _category_bg())
			category.set_custom_bg_color(1, _category_bg())
			category.set_custom_color(0, _muted())
		var item := _tree.create_item(category)
		item.set_text(0, str(p.get("display_name", p.addon)))
		item.set_metadata(0, i)
		item.set_text_alignment(1, HORIZONTAL_ALIGNMENT_RIGHT)
		var have := PurrNetCatalog.installed_version(p.addon, addons)
		if _busy == p.addon:
			item.set_text(1, "...")
		elif not PurrNetCatalog.update_of(p, addons).is_empty():
			item.set_text(1, "UPDATE")
			item.set_custom_color(1, _update())
		elif have != "":
			item.set_text(1, "v" + have)
			item.set_custom_color(1, _installed())
		elif p.get("is_early_access", false):
			item.set_text(1, "EARLY")
			item.set_custom_color(1, _update())
		if i == _selected:
			item.select(0)
	_show_detail()


func _on_item_selected() -> void:
	var item := _tree.get_selected()
	if item != null and item.get_metadata(0) != null:
		_selected = int(item.get_metadata(0))
		_show_detail()


## How many packages the list shows (the test's look)
func shown() -> int:
	var count := 0
	var category := _tree.get_root().get_first_child() if _tree.get_root() else null
	while category:
		count += category.get_child_count()
		category = category.get_next()
	return count


## Picks a package as a click on it does (the test's)
func pick(index: int) -> void:
	_selected = index
	_show_list()


# --- The picked package

func _show_detail() -> void:
	for child in _detail.get_children():
		child.queue_free()
	if _loading:
		_detail.add_child(_centered("Loading packages..."))
		return
	if _error != "":
		_detail.add_child(_text(_error, _update()))
		var retry := Button.new()
		retry.text = "Retry"
		retry.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
		retry.pressed.connect(refresh)
		_detail.add_child(retry)
		return
	if _packages.is_empty():
		_detail.add_child(_centered("No packages available."))
		return
	if _selected < 0 or _selected >= _packages.size():
		_detail.add_child(_centered("Select a package to view details."))
		return
	var p: Dictionary = _packages[_selected]
	var have := PurrNetCatalog.installed_version(p.addon, addons)
	var update := PurrNetCatalog.update_of(p, addons)
	var release := PurrNetCatalog.newest(p, "release")
	var dev := PurrNetCatalog.newest(p, "dev")

	# Title and badges
	var title_row := HBoxContainer.new()
	var title_label := Label.new()
	title_label.text = str(p.get("display_name", p.addon))
	title_label.add_theme_font_size_override("font_size", 18)
	title_label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	title_row.add_child(title_label)
	if p.get("is_early_access", false):
		title_row.add_child(_badge("EARLY ACCESS", _update()))
	if not update.is_empty():
		title_row.add_child(_badge("UPDATE", _update()))
	if have != "":
		title_row.add_child(_badge("v" + have, _installed()))
	elif str(p.get("latest_version", "")) != "" and p.get("latest_version") != null:
		title_row.add_child(_badge("v" + str(p.latest_version), _accent()))
	_detail.add_child(title_row)

	if str(p.get("description", "")) != "" and p.get("description") != null:
		_detail.add_child(_text(str(p.description)))

	var info := VBoxContainer.new()
	info.add_theme_constant_override("separation", 2)
	if str(p.get("slug", "")) != "":
		var link := LinkButton.new()
		link.text = _WEBSITE + str(p.slug)
		link.uri = link.text
		info.add_child(link)
	info.add_child(_text("Folder: res://addons/%s" % p.addon, _muted()))
	if have != "":
		info.add_child(_text("Installed: v" + have, _muted()))
	if str(p.get("latest_version", "")) != "" and p.get("latest_version") != null:
		info.add_child(_text("Latest: v" + str(p.latest_version), _muted()))
	_detail.add_child(info)

	var deps := _dependencies(p)
	if not deps.is_empty():
		var names := deps.map(func(d) -> String:
			var state := "installed" if PurrNetCatalog.installed_version(d.addon, addons) != "" else "installed with it"
			return "%s (%s)" % [d.get("display_name", d.addon), state])
		_detail.add_child(_text("Needs: " + ", ".join(names), _muted()))

	if p.get("has_access", true) == false:
		var tier := str(p.get("required_tier", "")).capitalize()
		var page := _WEBSITE + str(p.get("slug", ""))
		_detail.add_child(_text(("This package needs the %s membership, which your account doesn't have. See %s." if PurrNetAuth.api_key() != ""
			else "This package needs the %s membership. Sign in with an account that has it, or see %s.") % [tier, page], _update()))
	else:
		_detail.add_child(HSeparator.new())
		if release.is_empty() and dev.is_empty():
			_detail.add_child(_text("This package has no released version yet.", _muted()))
		for channel in ["release", "dev"]:
			var versions := PurrNetCatalog.channel_versions(p, channel)
			if versions.is_empty():
				continue
			_detail.add_child(_channel_row(p, channel, versions, have))
		if have != "":
			var remove := Button.new()
			remove.text = "Removing..." if _busy == p.addon else "Remove Package"
			remove.disabled = _busy != ""
			remove.size_flags_horizontal = Control.SIZE_SHRINK_BEGIN
			remove.pressed.connect(_on_remove.bind(p))
			_detail.add_child(remove)

	# Release notes of the newest version
	var notes_of: Dictionary = update if not update.is_empty() else (release if not release.is_empty() else dev)
	if not notes_of.is_empty() and str(notes_of.get("release_notes", "")) != "" and notes_of.get("release_notes") != null:
		_detail.add_child(HSeparator.new())
		var heading := Label.new()
		heading.text = "Release Notes (v%s)" % notes_of.version
		heading.add_theme_font_size_override("font_size", 14)
		_detail.add_child(heading)
		var notes := RichTextLabel.new()
		notes.bbcode_enabled = true
		notes.fit_content = true
		notes.selection_enabled = true
		notes.text = markdown(str(notes_of.release_notes))
		notes.meta_clicked.connect(func(meta) -> void: OS.shell_open(str(meta)))
		_detail.add_child(notes)


# One channel's install row: Install/Update to its newest, and a list to pick another of its versions
func _channel_row(p: Dictionary, channel: String, versions: Array, have: String) -> Control:
	var row := HBoxContainer.new()
	var pick := OptionButton.new()
	for v in versions:
		pick.add_item("v" + str(v.version))
	pick.custom_minimum_size.x = 110
	var at := versions.find_custom(func(v) -> bool: return str(v.version) == have)
	pick.select(at if at >= 0 else 0)
	var button := Button.new()
	button.custom_minimum_size = Vector2(190, 26)
	button.modulate = _installed() if channel == "release" else _accent()
	var label := channel.capitalize()
	var update := func(index: int) -> void:
		var v: Dictionary = versions[index]
		var c := PurrNetCatalog.Semver.compare(str(v.version), have) if have != "" else 1
		if _busy == p.addon:
			button.text = "Installing..."
		elif have == "":
			button.text = "Install %s v%s" % [label, v.version]
		elif c == 0:
			button.text = "Installed"
		elif c > 0:
			button.text = "Update to %s v%s" % [label, v.version]
		else:
			button.text = "Switch to %s v%s" % [label, v.version]
		button.disabled = _busy != "" or c == 0
	update.call(pick.selected)
	pick.item_selected.connect(update)
	button.pressed.connect(func() -> void: _on_install(p, versions[pick.selected]))
	row.add_child(button)
	row.add_child(pick)
	return row


func _dependencies(p: Dictionary) -> Array:
	var ids: Array = p.get("dependency_ids", []) if p.get("dependency_ids") != null else []
	return _packages.filter(func(other) -> bool: return other.get("id") in ids)


func _badge(text: String, color: Color) -> Control:
	var panel := PanelContainer.new()
	var box := StyleBoxFlat.new()
	box.bg_color = Color(color, 0.18)
	box.border_color = color
	box.set_border_width_all(1)
	box.set_corner_radius_all(3)
	box.content_margin_left = 6
	box.content_margin_right = 6
	panel.add_theme_stylebox_override("panel", box)
	var label := Label.new()
	label.text = text
	label.add_theme_color_override("font_color", color)
	label.add_theme_font_size_override("font_size", 11)
	panel.add_child(label)
	panel.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	return panel


func _text(text: String, color := Color(0, 0, 0, 0)) -> Label:
	var label := Label.new()
	label.text = text
	label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	label.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	if color.a > 0:
		label.add_theme_color_override("font_color", color)
	return label


func _centered(text: String) -> Label:
	var label := _text(text, _muted())
	label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	label.custom_minimum_size.y = 80
	label.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	return label


## Release notes as GitHub's semantic-release writes them, in BBCode: headings, bullets, links, bold
static func markdown(text: String) -> String:
	var lines := PackedStringArray()
	var link := RegEx.create_from_string("\\[([^\\]]+)\\]\\(([^)]+)\\)")
	var bold := RegEx.create_from_string("\\*\\*([^*]+)\\*\\*")
	for line in text.replace("\r", "").split("\n"):
		line = line.replace("[", "[lb]").replace("]", "[rb]") if not "](" in line else line
		var heading := line.begins_with("#")
		line = line.lstrip("#").strip_edges() if heading else line
		if line.begins_with("* ") or line.begins_with("- "):
			line = "  •  " + line.substr(2)
		line = link.sub(line, "[url=$2]$1[/url]", true)
		line = bold.sub(line, "[b]$1[/b]", true)
		lines.append("[b]%s[/b]" % line if heading else line)
	var out := "\n".join(lines).strip_edges()
	while "\n\n\n" in out:
		out = out.replace("\n\n\n", "\n\n")
	return out


# --- Install, update, remove

func _on_install(p: Dictionary, version: Dictionary) -> void:
	if _busy != "":
		return
	_busy = p.addon
	_show_list()
	var why := ""
	var did: Array[Dictionary] = []
	for d in _dependencies(p):
		if PurrNetCatalog.installed_version(d.addon, addons) == "":
			var dv := PurrNetCatalog.newest(d, "release")
			if dv.is_empty():
				dv = PurrNetCatalog.newest(d, "dev")
			why = await _client.install(d, dv, addons) if not dv.is_empty() else "%s has no released version, and %s needs it." % [d.get("display_name", d.addon), p.get("display_name", p.addon)]
			if why != "":
				break
			did.append(d)
	if why == "":
		why = await _client.install(p, version, addons)
		if why == "":
			did.append(p)
	_busy = ""
	_finish(did, why, "installed")


func _on_remove(p: Dictionary) -> void:
	if _busy != "":
		return
	_busy = p.addon
	_show_list()
	var why := PurrNetCatalog.kept_by_git(p.addon, addons)
	if why == "":
		if editor:
			editor.plugin(p.addon, false)
		why = PurrNetCatalog.remove(p.addon, addons)
	_busy = ""
	_finish([p] if why == "" else [], why, "removed")


func _on_update_all() -> void:
	if _busy != "":
		return
	_busy = "*"
	_show_list()
	var did: Array[Dictionary] = []
	var why := ""
	for p in _packages:
		var target := PurrNetCatalog.update_of(p, addons)
		if target.is_empty():
			continue
		why = await _client.install(p, target, addons)
		if why != "":
			break
		did.append(p)
	_busy = ""
	_finish(did, why, "updated")


# After an install, update or removal: the editor told, a restart offered where a library is loaded at start, and a
# failure said
func _finish(did: Array, why: String, what: String) -> void:
	_show_list()
	if editor:
		editor.rescan()
		for p in did:
			if what != "removed":
				editor.plugin(p.addon, true)
	if why != "":
		_say("Not done", why)
		return
	_status.visible = false
	var needs_restart := did.any(func(p) -> bool:
		return what == "removed" or not _extensions_of(p.addon).is_empty())
	if needs_restart and editor and editor.has_method("restart"):
		var names := ", ".join(did.map(func(p) -> String: return str(p.get("display_name", p.addon))))
		var ask := ConfirmationDialog.new()
		ask.title = "Restart Godot"
		ask.dialog_text = "%s %s. Restart Godot now to finish?" % [names, "is " + what if did.size() == 1 else "are " + what]
		ask.ok_button_text = "Restart"
		ask.cancel_button_text = "Later"
		ask.confirmed.connect(func() -> void: editor.restart())
		add_child(ask)
		ask.popup_centered()


func _extensions_of(addon: String) -> PackedStringArray:
	var found := PackedStringArray()
	var folder := addons.path_join(addon)
	if DirAccess.dir_exists_absolute(folder):
		for name in DirAccess.get_files_at(folder):
			if name.ends_with(".gdextension"):
				found.append(folder.path_join(name))
	return found


func _say(heading: String, text: String) -> void:
	_status.text = text
	_status.visible = true
	if editor == null:
		return
	var dialog := AcceptDialog.new()
	dialog.title = heading
	dialog.dialog_text = text
	dialog.dialog_autowrap = true
	dialog.min_size = Vector2i(420, 0)
	add_child(dialog)
	dialog.popup_centered()


## What the last install, update or removal said went wrong ("" when nothing): the test's look
func last_problem() -> String:
	return _status.text if _status.visible else ""
