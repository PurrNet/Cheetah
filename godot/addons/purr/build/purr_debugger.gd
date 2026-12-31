## The debugger's side of Purr: two tabs in each session, Purr (purr_profile_tab.gd), which
## hears the game's profiler, and Time Travel (purr_travel_tab.gd). A played game's host's
## edits (purr_edits.gd) come over it too, and so do the values changed in the Inspector (purr_remote_values.gd).
@tool
class_name PurrDebugger
extends EditorDebuggerPlugin

var _tabs := {}   # session id to its tab
var _travels := {}   # ...and to its Time Travel tab
var edits: RefCounted   # purr_edits.gd, whose games speak here too
var told := ""   # Whether the last Play's match went on from where Play was stopped, or why not (purr_resume.gd)
const Resume := preload("res://addons/purr/build/purr_resume.gd")
var values := preload("res://addons/purr/build/purr_remote_values.gd").new()   # The Inspector's plugin, which plugin.gd adds


func _init() -> void:
	values.debugger = self


func _has_capture(capture: String) -> bool:
	return capture == PurrProfile.NAME or capture == PurrTravel.NAME or capture == PurrConsensus.NAME or capture == PurrInspected.NAME or capture == Resume.NAME or (edits != null and capture == edits.CAPTURE)


func _capture(message: String, data: Array, session_id: int) -> bool:
	if edits != null and message.begins_with(edits.CAPTURE + ":"):
		edits.heard(message, data, session_id)
		return true
	if message == PurrConsensus.NAME + ":register" and data.size() == 3:
		_register(session_id, str(data[0]), str(data[1]), int(data[2]))
		return true
	if message.begins_with(PurrInspected.NAME + ":"):
		return values.heard(message, data, session_id)
	if message == Resume.NAME + ":told" and data.size() == 1:
		told = str(data[0])
		EditorInterface.get_editor_toaster().push_toast(told, EditorToaster.SEVERITY_INFO)
		return true
	if not _tabs.has(session_id):
		return false
	if message == PurrTravel.NAME + ":ready":
		_travels[session_id].started()
		return true
	if message == PurrTravel.NAME + ":state" and data.size() == 2:
		_travels[session_id].take(data[0], data[1])
		return true
	if message == PurrProfile.NAME + ":ready":   # the game's profiler is there: Record said to it now
		_tabs[session_id].started()
		return true
	if message != PurrProfile.NAME + ":profile" or data.is_empty():
		return false
	_tabs[session_id].take(data)
	return true


# A played game's Consensus room waits for its build to be registered (runtime/purr_consensus.gd): with the account
# signed in here, which the game never sees
func _register(session_id: int, project: String, build: String, players: int) -> void:
	var worker := Thread.new()
	var purr := PurrBuild.find_purr()   # The editor's settings are the main thread's
	worker.start(func() -> void:
		var why := str(PurrRegistration.register(purr, [build, "--players", str(players), "--project", project]).why)
		(func() -> void:
			worker.wait_to_finish()
			var session := get_session(session_id)
			if session and session.is_active():
				session.send_message(PurrConsensus.NAME + ":registered", [build, why])).call_deferred())


func _setup_session(session_id: int) -> void:
	var tab := PurrProfileTab.new()
	var session := get_session(session_id)
	tab.session = session
	session.add_session_tab(tab)
	_tabs[session_id] = tab
	var travel := PurrTravelTab.new()
	travel.session = session
	session.add_session_tab(travel)
	_travels[session_id] = travel
	values.follow(session_id, tab)
	session.stopped.connect(travel.stopped)
	session.stopped.connect(func() -> void:
		if edits != null:
			edits.gone(session_id))
