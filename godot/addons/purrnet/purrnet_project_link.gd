## Links this Godot project to a free PurrNet project, as Unity's PurrTransport inspector does ("Sign in & link free
## project"): purrnet.dev makes a project named after this one, and its id, name and public key are kept in the
## project's settings, which an exported game carries (PurrRunner.project_key). Matches on PurrLay, PurrNet's relay,
## are then that project's: counted for it and shown on its dashboard. Without one they go on PurrLay's shared test
## relay.
@tool
class_name PurrNetProjectLink
extends Node

## The project settings PurrRunner reads (PurrRunner.PROJECT_KEY_SETTING and the two after it)
const KEY_SETTING := "purrnet/project/public_key"
const ID_SETTING := "purrnet/project/id"
const NAME_SETTING := "purrnet/project/name"

## Linked or unlinked, a sign-in or a link started or stopped
signal changed

## Why the last link didn't happen, "" when it did or nothing was tried
var problem := ""
## Whether a sign-in opens the browser (a test answers its page itself, at sign_in_url)
var open_browser := true
## The account's projects once asked for (list), for the one to link to be picked from
var projects: Array[Dictionary] = []
## The page the last sign-in opened
var sign_in_url := ""

var _auth := PurrNetAuth.new()
var _client := PurrNetClient.new()
var _busy := false
var _waiting := false   # for the browser's sign-in, to link after it
var _lists := false     # that sign-in is for list(): the account's projects come after it, and none is made

static var _shared: PurrNetProjectLink


## The editor's one link, which every place that shows it (the Cheetah panel, a PurrRunner's inspector) shares, so a
## link made in one is seen in the others
static func shared() -> PurrNetProjectLink:
	if not is_instance_valid(_shared):
		_shared = PurrNetProjectLink.new()
		(Engine.get_main_loop() as SceneTree).root.add_child.call_deferred(_shared)
	return _shared


func _ready() -> void:
	add_child(_auth)
	add_child(_client)
	_auth.changed.connect(_signed_in)


## The linked project's public key, "" when none is
static func key() -> String:
	return str(ProjectSettings.get_setting(KEY_SETTING, "")).strip_edges()


static func linked() -> bool:
	return key() != ""


## What the linked project is called on purrnet.dev (its id if it has no name), "" when none is linked
static func project_name() -> String:
	if not linked():
		return ""
	var name := str(ProjectSettings.get_setting(NAME_SETTING, "")).strip_edges()
	return name if name != "" else str(ProjectSettings.get_setting(ID_SETTING, ""))


## Whether the link shows on this object's inspector: a PurrRunner, or a script extending it
static func shows_on(object: Object) -> bool:
	var script := object.get_script() as Script if object else null
	while script:
		if script.get_global_name() == &"PurrRunner":
			return true
		script = script.get_base_script()
	return false


## What a project made here is called: this project's name, or its folder's
static func godot_project_name() -> String:
	var name := str(ProjectSettings.get_setting("application/config/name", "")).strip_edges()
	return name if name != "" else ProjectSettings.globalize_path("res://").trim_suffix("/").get_file()


## Keeps a project purrnet.dev made: {id, name, publicKey}. "" or why it couldn't be kept
static func keep(project: Dictionary) -> String:
	ProjectSettings.set_setting(KEY_SETTING, str(project.get("publicKey", "")))
	ProjectSettings.set_setting(ID_SETTING, str(project.get("id", "")))
	ProjectSettings.set_setting(NAME_SETTING, str(project.get("name", "")))
	var error := ProjectSettings.save()
	if error != OK:
		return "The project was created, but project.godot couldn't be saved (error %d). Check that it can be written and link again." % error
	return ""


## Forgets the linked project here; it stays on purrnet.dev. "" or why project.godot couldn't be saved
static func unlink() -> String:
	for setting in [KEY_SETTING, ID_SETTING, NAME_SETTING]:
		if ProjectSettings.has_setting(setting):
			ProjectSettings.set_setting(setting, null)
	var error := ProjectSettings.save()
	return "" if error == OK else "Couldn't save project.godot (error %d). Check that it can be written." % error


## What the link's button says now, as Unity's
func label() -> String:
	if _busy:
		return "Linking..."
	if _waiting:
		return "Waiting for sign-in..."
	return "Link Free Project" if PurrNetAuth.api_key() != "" else "Sign In & Link Free Project"


## Whether a sign-in or a link is under way
func busy() -> bool:
	return _busy or _waiting


## Whether a project's builds can't be registered from here yet, which its Consensus rooms need: linked, with nobody
## signed in
static func needs_sign_in() -> bool:
	return linked() and PurrNetAuth.api_key() == "" and int(ProjectSettings.get_setting("cheetah/hosting_mode", 1)) != 0


## Signs in first when nobody is (the browser, as Sign In does), then makes the project and keeps it. With a project
## linked it only signs in
func start() -> void:
	if busy():
		return
	problem = ""
	if PurrNetAuth.api_key() != "":
		if not linked():
			_link()
		return
	_sign_in(false)


func _sign_in(lists: bool) -> void:
	_waiting = true
	_lists = lists
	sign_in_url = _auth.sign_in(open_browser)
	if sign_in_url == "":
		_waiting = false
		problem = _auth.problem
	changed.emit()


func _signed_in() -> void:
	if not _waiting or _auth.signing_in():
		return
	_waiting = false
	if PurrNetAuth.api_key() != "":
		if linked():
			changed.emit()
		elif _lists:
			list()
		else:
			_link()
		return
	problem = _auth.problem if _auth.problem != "" else "The sign-in stopped. Link again to retry."
	changed.emit()


## Asks purrnet.dev for the account's projects, for one of them to be linked with `use`. Signs in first when nobody is
func list() -> void:
	if busy():
		return
	problem = ""
	if PurrNetAuth.api_key() == "":
		_sign_in(true)
		return
	_busy = true
	changed.emit()
	var got := await _client.fetch_projects()
	_busy = false
	projects.assign(got.projects)
	problem = got.error
	changed.emit()


## Links one of `projects`
func use(project: Dictionary) -> void:
	problem = keep(project)
	projects.clear()
	changed.emit()


func _link() -> void:
	_busy = true
	changed.emit()
	var made := await _client.create_project(godot_project_name())
	_busy = false
	problem = made.error if made.error != "" else keep(made.project)
	changed.emit()
