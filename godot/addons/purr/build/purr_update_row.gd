## The Cheetah panel's Update button, as Unity's toolbar has one: shown while a newer release is out, it puts the
## release's addons/purr and addons/purrnet in place of the project's, and then offers the restart that loads them. The
## packages window's own installer does it (PurrNetCatalog.install_zip), so a zip is put in place whole or not at all.
## An addon kept by Git, or one of no release (a checkout's 0.0.0), was chosen, and is told nothing. Where the release
## can't be looked up nothing is said: it is looked for again later.
@tool
extends HBoxContainer

const RELEASES := "https://github.com/PurrNet/Cheetah/releases"
const CATALOG := "res://addons/purrnet/purrnet_catalog.gd"
const DOWNLOADS := "user://purrnet-packages"
const AGAIN := 4 * 60 * 60.0   # Seconds: an editor may stay open for days
const LOOK_SECONDS := 15.0
const DOWNLOAD_SECONDS := 600.0
# The one whose version says what the project has goes last: an update that stopped between them is offered again
const ADDONS: Array[String] = ["purrnet", "purr"]

var releases := RELEASES         # (Set by a test too, as the next two are)
var addons := "res://addons"
var restart := func() -> void: EditorInterface.restart_editor(true)
## The newest release where it is newer than the project's addon, "" otherwise
var newer := ""
## What the row says and offers
var text := Label.new()
var button := Button.new()

var _busy := false
var _installed := false


func _init() -> void:
	visible = false
	text.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	text.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	add_child(text)
	button.size_flags_vertical = Control.SIZE_SHRINK_CENTER
	button.pressed.connect(press)
	add_child(button)


## Looks now, and again every few hours
func watch() -> void:
	var timer := Timer.new()
	timer.wait_time = AGAIN
	timer.timeout.connect(look)
	add_child(timer)
	timer.start()
	look()


## Looks for a newer release, and shows the row where there is one
func look() -> void:
	if _busy or _installed:
		return
	if not ResourceLoader.exists(CATALOG):
		return   # The panel says how to get addons/purrnet (PurrDock.NO_LINK)
	var has := _version()
	if has == "0.0.0" or ADDONS.any(func(a: String) -> bool: return _catalog().kept_by_git(a, addons) != ""):
		return
	_busy = true
	var got := await _ask(releases + "/latest", LOOK_SECONDS)
	_busy = false
	var found := _tag_of(got.location)
	if found == "":
		return   # What was found before stands
	newer = found if _catalog().Semver.compare(found, has) > 0 else ""
	visible = newer != ""
	if visible:
		_show("Cheetah %s is out. This project has %s." % [newer, has], "Update")


## The button: the update, or the restart that ends it
func press() -> void:
	if _installed:
		restart.call()
		return
	if _busy or newer == "":
		return
	# What was found may be hours old
	await look()
	if newer == "":
		return
	_busy = true
	button.disabled = true
	_show("Updating Cheetah to %s..." % newer, "Update")
	var why := await _update(newer)
	button.disabled = false
	_busy = false
	if why != "":
		_show("Cheetah wasn't updated to %s. %s" % [newer, why], "Update")
		return
	_installed = true
	_show("Cheetah %s is installed. Restart Godot to use it." % newer, "Restart")


# Both zips come before either is put in place. "" or why it failed
func _update(version: String) -> String:
	DirAccess.make_dir_recursive_absolute(DOWNLOADS)
	var files := {}
	var why := ""
	for addon in ADDONS:
		var zip := "%s-godot-addon.zip" % addon
		files[addon] = DOWNLOADS.path_join("%s-%s.zip" % [addon, version])
		var got := await _ask("%s/download/v%s/%s" % [releases, version, zip], DOWNLOAD_SECONDS, files[addon])
		if got.result != HTTPRequest.RESULT_SUCCESS:
			why = "%s couldn't be downloaded (HTTPRequest result %d). Check your connection and the free disk space, and press Update again." % [zip, got.result]
		elif got.code != 200:
			why = "%s couldn't be downloaded (HTTP %d). Try again later, or get it from %s." % [zip, got.code, releases]
		if why != "":
			break
	if why == "":
		for addon in ADDONS:
			why = _catalog().install_zip(files[addon], addon, addons)
			if why != "":
				break
	for file: String in files.values():
		DirAccess.remove_absolute(file)
	return why


# {result, code, location}. A page is asked for where it sends on to, and a file is followed there
func _ask(url: String, seconds: float, to_file := "") -> Dictionary:
	var request := HTTPRequest.new()
	request.timeout = seconds
	request.max_redirects = 8 if to_file != "" else 0
	request.download_file = to_file
	add_child(request)
	if request.request(url, ["User-Agent: PurrNet-Godot"]) != OK:
		request.queue_free()
		return {"result": HTTPRequest.RESULT_CANT_CONNECT, "code": 0, "location": ""}
	var answer: Array = await request.request_completed
	request.queue_free()
	var location := ""
	for header: String in answer[2]:
		if header.to_lower().begins_with("location:"):
			location = header.substr(9).strip_edges()
	return {"result": answer[0], "code": answer[1], "location": location}


# "0.57.0" of ".../releases/tag/v0.57.0", "" of anything else
func _tag_of(location: String) -> String:
	var tag := location.get_slice("/tag/v", 1) if "/tag/v" in location else ""
	var parts: Array = _catalog().Semver.parse(tag)
	return tag if not parts.is_empty() and parts[3].is_empty() else ""


func _version() -> String:
	return _catalog().installed_version("purr", addons)


# Loaded as it's needed: a project may have addons/purr alone
func _catalog() -> GDScript:
	return load(CATALOG)


func _show(says: String, does: String) -> void:
	text.text = says
	button.text = does
