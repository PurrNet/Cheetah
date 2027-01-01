## The editor's side of Purr: builds the game before Play (a problem stops Play, and is listed at its script's line),
## checks the match as a simulated script or a scene is saved, and runs the game through an autoload, PurrRunner, so a
## scene needs nothing added.
@tool
extends EditorPlugin

const SETTING := "cheetah/purr_path"
const CS_SETTING := "cheetah/purr_cs_path"
const PortWindow = preload("res://addons/purr/build/purr_port_window.gd")
const PortMenu = preload("res://addons/purr/build/purr_port_menu.gd")
const OLDEST := 0x040500   # The Godot the addon needs, as purr.gdextension's compatibility_minimum

var _dock: PurrDock
var _schedule: PurrScheduleWindow
var _port: PortWindow
var _port_menus: Array[EditorContextMenuPlugin] = []
var _tints := PurrLineTints.new()
var _marks := PurrMarkHelp.new()
var _checking := false
var _edits: RefCounted   # the host's edits in every editor of its match


func _enter_tree() -> void:
	if Engine.get_version_info().hex < OLDEST:   # Most of the addon's scripts don't compile there
		push_error("Purr: Cheetah needs Godot 4.5 or newer, and this is Godot %s. Open the project in a newer Godot." % Engine.get_version_info().string)
		return
	var copies: String = load(PurrBuild.RUNNER).other_copies()
	if copies != "":
		push_error(copies)
	var settings := EditorInterface.get_editor_settings()
	if not settings.has_setting(SETTING):
		settings.set_setting(SETTING, "")
	settings.set_initial_value(SETTING, "", false)
	settings.add_property_info({"name": SETTING, "type": TYPE_STRING, "hint": PROPERTY_HINT_GLOBAL_FILE,
		"hint_string": "*.exe" if OS.get_name() == "Windows" else ""})
	if not settings.has_setting(CS_SETTING):
		settings.set_setting(CS_SETTING, "")
	settings.set_initial_value(CS_SETTING, "", false)
	settings.add_property_info({"name": CS_SETTING, "type": TYPE_STRING, "hint": PROPERTY_HINT_GLOBAL_FILE,
		"hint_string": "*.exe,*.dll" if OS.get_name() == "Windows" else ""})
	# Off unless the game turns it on: a game that keeps visibility or storage can't change hands, and says so when built
	if not ProjectSettings.has_setting(PurrBuild.HOST_MIGRATION):
		ProjectSettings.set_setting(PurrBuild.HOST_MIGRATION, false)
	ProjectSettings.set_initial_value(PurrBuild.HOST_MIGRATION, false)
	ProjectSettings.set_as_basic(PurrBuild.HOST_MIGRATION, true)
	ProjectSettings.add_property_info({"name": PurrBuild.HOST_MIGRATION, "type": TYPE_BOOL})
	if not ProjectSettings.has_setting(PurrBuild.PROPAGATE_OWNERSHIP):
		ProjectSettings.set_setting(PurrBuild.PROPAGATE_OWNERSHIP, true)
	ProjectSettings.set_initial_value(PurrBuild.PROPAGATE_OWNERSHIP, true)
	ProjectSettings.set_as_basic(PurrBuild.PROPAGATE_OWNERSHIP, true)
	ProjectSettings.add_property_info({"name": PurrBuild.PROPAGATE_OWNERSHIP, "type": TYPE_BOOL})
	# Who may join: none named, and anyone may
	if not ProjectSettings.has_setting(PurrAuthentication.SETTING):
		ProjectSettings.set_setting(PurrAuthentication.SETTING, "")
	ProjectSettings.set_initial_value(PurrAuthentication.SETTING, "")
	ProjectSettings.set_as_basic(PurrAuthentication.SETTING, true)
	ProjectSettings.add_property_info({"name": PurrAuthentication.SETTING, "type": TYPE_STRING, "hint": PROPERTY_HINT_FILE, "hint_string": "*.gd"})
	if not ProjectSettings.has_setting(PurrBuild.MAX_PLAYERS):
		ProjectSettings.set_setting(PurrBuild.MAX_PLAYERS, PurrLower.DEFAULT_MAX_PLAYERS)
	ProjectSettings.set_initial_value(PurrBuild.MAX_PLAYERS, PurrLower.DEFAULT_MAX_PLAYERS)
	ProjectSettings.set_as_basic(PurrBuild.MAX_PLAYERS, true)
	ProjectSettings.add_property_info({"name": PurrBuild.MAX_PLAYERS, "type": TYPE_INT, "hint": PROPERTY_HINT_RANGE, "hint_string": "1,256,1,or_greater"})
	if not ProjectSettings.has_setting(PurrBuild.TIMEOUT):
		ProjectSettings.set_setting(PurrBuild.TIMEOUT, PurrLower.DEFAULT_TIMEOUT)
	ProjectSettings.set_initial_value(PurrBuild.TIMEOUT, PurrLower.DEFAULT_TIMEOUT)
	ProjectSettings.set_as_basic(PurrBuild.TIMEOUT, true)
	ProjectSettings.add_property_info({"name": PurrBuild.TIMEOUT, "type": TYPE_INT, "hint": PROPERTY_HINT_RANGE, "hint_string": "2,3600,1,suffix:s"})
	if not ProjectSettings.has_setting(PurrBuild.LATE_JOINERS):
		ProjectSettings.set_setting(PurrBuild.LATE_JOINERS, 0)
	ProjectSettings.set_initial_value(PurrBuild.LATE_JOINERS, 0)
	ProjectSettings.set_as_basic(PurrBuild.LATE_JOINERS, true)
	ProjectSettings.add_property_info({"name": PurrBuild.LATE_JOINERS, "type": TYPE_INT, "hint": PROPERTY_HINT_ENUM, "hint_string": ",".join(PurrLower.LATE_JOINERS.map(func(one: String) -> String: return one.capitalize()))})
	if not ProjectSettings.has_setting(PurrBuild.LATE_JOIN_LIMIT):
		ProjectSettings.set_setting(PurrBuild.LATE_JOIN_LIMIT, PurrLower.DEFAULT_LATE_JOIN_LIMIT)
	ProjectSettings.set_initial_value(PurrBuild.LATE_JOIN_LIMIT, PurrLower.DEFAULT_LATE_JOIN_LIMIT)
	ProjectSettings.set_as_basic(PurrBuild.LATE_JOIN_LIMIT, true)
	ProjectSettings.add_property_info({"name": PurrBuild.LATE_JOIN_LIMIT, "type": TYPE_INT, "hint": PROPERTY_HINT_RANGE, "hint_string": "1,3600,1,suffix:s"})
	_show_late_join_limit()
	# Consensus unless one was picked (hosting_of reads the same where nothing is saved)
	if not ProjectSettings.has_setting(PurrRunner.HOSTING_SETTING):
		ProjectSettings.set_setting(PurrRunner.HOSTING_SETTING, PurrRunner.HOSTING_DEFAULT)
	ProjectSettings.set_initial_value(PurrRunner.HOSTING_SETTING, PurrRunner.HOSTING_DEFAULT)
	ProjectSettings.set_as_basic(PurrRunner.HOSTING_SETTING, true)
	ProjectSettings.add_property_info({"name": PurrRunner.HOSTING_SETTING, "type": TYPE_INT, "hint": PROPERTY_HINT_ENUM, "hint_string": PurrRunner.HOSTING_HINT})
	if not ProjectSettings.has_setting(PurrRunner.REGION_SETTING):
		ProjectSettings.set_setting(PurrRunner.REGION_SETTING, "")
	ProjectSettings.set_initial_value(PurrRunner.REGION_SETTING, "")
	ProjectSettings.set_as_basic(PurrRunner.REGION_SETTING, true)
	ProjectSettings.add_property_info({"name": PurrRunner.REGION_SETTING, "type": TYPE_STRING, "hint": PROPERTY_HINT_PLACEHOLDER_TEXT, "hint_string": "the region that answers first"})
	if not ProjectSettings.has_setting(PurrBuild.MAX_REWIND):
		ProjectSettings.set_setting(PurrBuild.MAX_REWIND, 0.0)
	ProjectSettings.set_initial_value(PurrBuild.MAX_REWIND, 0.0)
	ProjectSettings.set_as_basic(PurrBuild.MAX_REWIND, true)
	ProjectSettings.add_property_info({"name": PurrBuild.MAX_REWIND, "type": TYPE_FLOAT, "hint": PROPERTY_HINT_RANGE, "hint_string": "0.0,2.0,0.01,or_greater"})
	if not ProjectSettings.has_setting(PurrBuild.PREDICTION):
		ProjectSettings.set_setting(PurrBuild.PREDICTION, 0)
	ProjectSettings.set_initial_value(PurrBuild.PREDICTION, 0)
	ProjectSettings.set_as_basic(PurrBuild.PREDICTION, true)
	ProjectSettings.add_property_info({"name": PurrBuild.PREDICTION, "type": TYPE_INT, "hint": PROPERTY_HINT_ENUM, "hint_string": ",".join(PurrLower.PREDICTIONS)})
	if not ProjectSettings.has_setting(PurrBuild.PREDICTION_RANGE):
		ProjectSettings.set_setting(PurrBuild.PREDICTION_RANGE, 0.0)
	ProjectSettings.set_initial_value(PurrBuild.PREDICTION_RANGE, 0.0)
	ProjectSettings.set_as_basic(PurrBuild.PREDICTION_RANGE, true)
	ProjectSettings.add_property_info({"name": PurrBuild.PREDICTION_RANGE, "type": TYPE_FLOAT, "hint": PROPERTY_HINT_RANGE, "hint_string": "0.0,1000.0,0.1,or_greater"})
	_show_prediction_range()
	if not ProjectSettings.has_setting(PurrBuild.EARLY_INPUTS):
		ProjectSettings.set_setting(PurrBuild.EARLY_INPUTS, true)
	ProjectSettings.set_initial_value(PurrBuild.EARLY_INPUTS, true)
	ProjectSettings.set_as_basic(PurrBuild.EARLY_INPUTS, true)
	ProjectSettings.add_property_info({"name": PurrBuild.EARLY_INPUTS, "type": TYPE_BOOL})
	if not ProjectSettings.has_setting(PurrRunner.CORRECTION_SMOOTHING_SETTING):
		ProjectSettings.set_setting(PurrRunner.CORRECTION_SMOOTHING_SETTING, 1.0)
	ProjectSettings.set_initial_value(PurrRunner.CORRECTION_SMOOTHING_SETTING, 1.0)
	ProjectSettings.set_as_basic(PurrRunner.CORRECTION_SMOOTHING_SETTING, true)
	ProjectSettings.add_property_info({"name": PurrRunner.CORRECTION_SMOOTHING_SETTING, "type": TYPE_FLOAT, "hint": PROPERTY_HINT_RANGE, "hint_string": "0.0,4.0,0.05,or_greater"})
	if not ProjectSettings.has_setting(PurrRunner.SEPARATE_THREAD_SETTING):
		ProjectSettings.set_setting(PurrRunner.SEPARATE_THREAD_SETTING, false)
	ProjectSettings.set_initial_value(PurrRunner.SEPARATE_THREAD_SETTING, false)
	ProjectSettings.set_as_basic(PurrRunner.SEPARATE_THREAD_SETTING, true)
	ProjectSettings.add_property_info({"name": PurrRunner.SEPARATE_THREAD_SETTING, "type": TYPE_BOOL})
	# The games that start a match by themselves: with none ticked, one starts once the game calls Session
	for flags: Array in [[PurrStarts.SERVER_SETTING, PurrStarts.SERVER_DEFAULT], [PurrStarts.CLIENT_SETTING, PurrStarts.CLIENT_DEFAULT]]:
		if not ProjectSettings.has_setting(flags[0]):
			ProjectSettings.set_setting(flags[0], flags[1])
		ProjectSettings.set_initial_value(flags[0], flags[1])
		ProjectSettings.set_as_basic(flags[0], true)
		ProjectSettings.add_property_info({"name": flags[0], "type": TYPE_INT, "hint": PROPERTY_HINT_FLAGS, "hint_string": PurrStarts.HINT})
	# ...and the server a Dedicated Server game joins by itself
	if not ProjectSettings.has_setting(PurrStarts.ADDRESS_SETTING):
		ProjectSettings.set_setting(PurrStarts.ADDRESS_SETTING, PurrStarts.ADDRESS_DEFAULT)
	ProjectSettings.set_initial_value(PurrStarts.ADDRESS_SETTING, PurrStarts.ADDRESS_DEFAULT)
	ProjectSettings.set_as_basic(PurrStarts.ADDRESS_SETTING, true)
	ProjectSettings.add_property_info({"name": PurrStarts.ADDRESS_SETTING, "type": TYPE_STRING})
	if not ProjectSettings.has_setting(PurrStarts.PORT_SETTING):
		ProjectSettings.set_setting(PurrStarts.PORT_SETTING, PurrStarts.PORT_DEFAULT)
	ProjectSettings.set_initial_value(PurrStarts.PORT_SETTING, PurrStarts.PORT_DEFAULT)
	ProjectSettings.set_as_basic(PurrStarts.PORT_SETTING, true)
	ProjectSettings.add_property_info({"name": PurrStarts.PORT_SETTING, "type": TYPE_INT, "hint": PROPERTY_HINT_RANGE, "hint_string": "1,65535,1"})
	# Off unless turned on: each tick runs twice while it's on
	if not ProjectSettings.has_setting(PurrRunner.DESYNC_CHECK_SETTING):
		ProjectSettings.set_setting(PurrRunner.DESYNC_CHECK_SETTING, false)
	ProjectSettings.set_initial_value(PurrRunner.DESYNC_CHECK_SETTING, false)
	ProjectSettings.add_property_info({"name": PurrRunner.DESYNC_CHECK_SETTING, "type": TYPE_BOOL})
	if not ProjectSettings.has_setting(PurrRunner.CONSOLE_KEY_SETTING):
		ProjectSettings.set_setting(PurrRunner.CONSOLE_KEY_SETTING, PurrRunner.CONSOLE_KEY_DEFAULT)
	ProjectSettings.set_initial_value(PurrRunner.CONSOLE_KEY_SETTING, PurrRunner.CONSOLE_KEY_DEFAULT)
	ProjectSettings.set_as_basic(PurrRunner.CONSOLE_KEY_SETTING, true)
	ProjectSettings.add_property_info({"name": PurrRunner.CONSOLE_KEY_SETTING, "type": TYPE_INT, "hint": PROPERTY_HINT_ENUM, "hint_string": _console_keys()})
	if not ProjectSettings.has_setting(Resume.SETTING):
		ProjectSettings.set_setting(Resume.SETTING, false)
	ProjectSettings.set_initial_value(Resume.SETTING, false)
	ProjectSettings.set_as_basic(Resume.SETTING, true)
	ProjectSettings.add_property_info({"name": Resume.SETTING, "type": TYPE_BOOL})
	if not ProjectSettings.has_setting(PurrRunner.Telemetry.SETTING):
		ProjectSettings.set_setting(PurrRunner.Telemetry.SETTING, true)
	ProjectSettings.set_initial_value(PurrRunner.Telemetry.SETTING, true)
	ProjectSettings.set_as_basic(PurrRunner.Telemetry.SETTING, true)
	ProjectSettings.add_property_info({"name": PurrRunner.Telemetry.SETTING, "type": TYPE_BOOL})
	if not ProjectSettings.has_setting("autoload/" + PurrBuild.AUTOLOAD):
		add_autoload_singleton(PurrBuild.AUTOLOAD, PurrBuild.RUNNER)   # which saves the settings
		PurrBuild.allow_signals()
	_dock = PurrDock.new()
	_dock.name = "Cheetah"
	add_control_to_bottom_panel(_dock, "Cheetah")
	add_tool_menu_item("Cheetah: Build", _build_now)
	add_tool_menu_item("Cheetah: Check", _check_now)
	add_tool_menu_item("Cheetah: Update Scripts", _update_scripts)
	add_tool_menu_item("Cheetah: Build Dedicated Server...", _build_server)
	add_tool_menu_item("Cheetah: Discard Saved Match", _discard_saved_match)
	_schedule = PurrScheduleWindow.new()
	EditorInterface.get_base_control().add_child(_schedule)
	add_tool_menu_item("Cheetah: Schedule...", _schedule.open)
	_port = PortWindow.new()
	_port.written.connect(_ported)
	EditorInterface.get_base_control().add_child(_port)
	add_tool_menu_item("Cheetah: Make Simulated...", _make_selected_simulated)
	for slot: EditorContextMenuPlugin.ContextMenuSlot in [EditorContextMenuPlugin.CONTEXT_SLOT_FILESYSTEM, EditorContextMenuPlugin.CONTEXT_SLOT_SCRIPT_EDITOR]:
		var menu := PortMenu.new()
		menu.ask = _make_simulated
		_port_menus.append(menu)
		add_context_menu_plugin(slot, menu)
	resource_saved.connect(_saved)
	scene_saved.connect(_scene_saved)
	_actions = _input_map()
	ProjectSettings.settings_changed.connect(_settings_changed)
	EditorInterface.get_script_editor().editor_script_changed.connect(_script_opened)
	_marks.refresh()
	_export = PurrExport.new()
	_export.before = _export_begins
	_export.after = _export_ends
	add_export_plugin(_export)
	_debugger = PurrDebugger.new()
	_edits = preload("res://addons/purr/build/purr_edits.gd").new(_debugger, _dock.show_note)
	_debugger.edits = _edits
	add_debugger_plugin(_debugger)   # the debugger's Cheetah tab: where the match's time goes
	add_inspector_plugin(_debugger.values)
	var libraries := PurrBuild.new()
	if not libraries.import_libraries():
		_present_result(libraries, false, false)
	_libraries = libraries.shared.watch
	set_process(true)


var _export: PurrExport
var _debugger: PurrDebugger
var _play_when_fetched := false
var _last_waiting := false
var _watching := false   # a fetch of the addon's purr seen going on, whose end is answered
var _fetching_shown := -1.0
enum SavePhase { LIBRARIES, CSHARP, BAKE, BUILD, SERVER }
var _phase := SavePhase.LIBRARIES
var _bg_thread: Thread = null
var _bg_build: PurrBuild = null
var _bg_plan: Dictionary = {}
var _bg_full := false
var _bg_queued := false
var _bg_queued_full := false
var _libraries: PurrBuild.Shared._Watch
# A project opened for the first time has its scripts compiled again once Godot has found them all, the addon's too.
# One of them running on another thread then crashes the editor, so nothing is started on one before that is over.
const SETTLED_MS := 1000
const SETTLED_FRAMES := 10
var _settled := false
var _quiet_since := -1
var _quiet_frames := 0
var _check_libraries_at := 0
var _scan_task := -1
var _scanning: PurrBuild.Shared._Watch


# The addon's own purr on its way, and any background save/hot-reload build: polled without blocking the editor thread
func _process(_delta: float) -> void:
	if _edits == null:   # A Godot too old
		set_process(false)
		return
	_edits.poll()
	if not _settled and not _settle():
		return
	PurrBuild.EditorThread.serve()
	if _bg_thread != null and not _bg_thread.is_alive():
		var result: Variant = _bg_thread.wait_to_finish()
		_bg_thread = null
		_checking = true
		_advance(result)
		_checking = false
	if _scan_task >= 0 and WorkerThreadPool.is_task_completed(_scan_task):
		WorkerThreadPool.wait_for_task_completion(_scan_task)
		_scan_task = -1
		if _scanning == _libraries and _scanning.dirty:
			_run_async(EditorInterface.is_playing_scene())
		_scanning = null
	if _libraries != null and _scan_task < 0 and not _libraries.dirty and Time.get_ticks_msec() >= _check_libraries_at:
		_check_libraries_at = Time.get_ticks_msec() + 200
		_scanning = _libraries
		_scan_task = WorkerThreadPool.add_task(_scanning.scan)
	var own: PurrToolchain = PurrToolchain.the()
	var phase := own.phase
	match phase:
		PurrToolchain.Phase.FETCHING:
			_watching = true
			var now := snappedf(own.progress(), 0.01)
			if now != _fetching_shown and _dock:
				_fetching_shown = now
				_dock.show_note("Purr: downloading purr %s, which builds the game (%d%%)%s" % [own.version, int(now * 100.0),
					". Play starts when it's done" if _play_when_fetched else ""])
		PurrToolchain.Phase.READY, PurrToolchain.Phase.FAILED:
			if not _watching:
				return
			_watching = false
			_fetching_shown = -1.0
			_dock.show_note("")
			if phase == PurrToolchain.Phase.FAILED:
				_play_when_fetched = false
				_run(false)   # says the fetch's failure, in the panel and as a toast
			elif _play_when_fetched:
				_play_when_fetched = false
				if _run(true):
					EditorInterface.play_main_scene()
			else:
				_run(false)


# Whether Godot is done with the project's first scan, for a moment by now. Then a released addon's own purr is fetched,
# the first time it's needed on this machine, without asking. Whoever named a purr of their own needs no other.
func _settle() -> bool:
	if EditorInterface.get_resource_filesystem().is_scanning():
		_quiet_since = -1
		return false
	if _quiet_since < 0:
		_quiet_since = Time.get_ticks_msec()
		_quiet_frames = 0
	_quiet_frames += 1
	if _quiet_frames < SETTLED_FRAMES or Time.get_ticks_msec() - _quiet_since < SETTLED_MS:
		return false
	_settled = true
	_run_queued()   # what was saved meanwhile
	_dock.add_project_link()
	_say_started()
	if PurrBuild.named_purr()[0] == "":
		var own: PurrToolchain = PurrToolchain.the()
		own.begin()
		_watching = own.phase == PurrToolchain.Phase.FAILED # At once: the extension isn't there to fetch it
	return true


# Once for each time the editor is opened, the plugin turned off and on again or not
func _say_started() -> void:
	const TOLD := "cheetah/telemetry_notice"
	if Engine.has_meta(&"purr_telemetry_started") or not PurrRunner.Telemetry.on():
		return
	Engine.set_meta(&"purr_telemetry_started", true)
	var settings := EditorInterface.get_editor_settings()
	if not settings.has_setting(TOLD):
		settings.set_setting(TOLD, true)
		print("PurrNet Cheetah sends anonymous usage data, such as its version and how many players a match has. "
			+ "Turn it off in Project Settings > Cheetah > Privacy. What is sent: https://purrnet.dev/docs/cheetah/telemetry")
	PurrRunner.Telemetry.started(self)


func _exit_tree() -> void:
	if _edits == null:   # A Godot too old
		return
	if _scan_task >= 0:
		WorkerThreadPool.wait_for_task_completion(_scan_task)
		_scan_task = -1
	_join_bg()
	PurrToolchain.the().stop()
	resource_saved.disconnect(_saved)
	scene_saved.disconnect(_scene_saved)
	ProjectSettings.settings_changed.disconnect(_settings_changed)
	EditorInterface.get_script_editor().editor_script_changed.disconnect(_script_opened)
	_tints.clear()
	_marks.clear()
	if _export:
		remove_export_plugin(_export)
		_export = null
	_edits.stop()
	if _debugger:
		remove_debugger_plugin(_debugger)
		remove_inspector_plugin(_debugger.values)
		_debugger.edits = null
		_debugger.values.debugger = null
		_debugger = null
	remove_tool_menu_item("Cheetah: Build")
	remove_tool_menu_item("Cheetah: Check")
	remove_tool_menu_item("Cheetah: Update Scripts")
	remove_tool_menu_item("Cheetah: Build Dedicated Server...")
	remove_tool_menu_item("Cheetah: Discard Saved Match")
	remove_tool_menu_item("Cheetah: Schedule...")
	remove_tool_menu_item("Cheetah: Make Simulated...")
	for menu in _port_menus:
		remove_context_menu_plugin(menu)
	_port_menus.clear()
	if _port:
		_port.queue_free()
		_port = null
	if _schedule:
		_schedule.queue_free()
		_schedule = null
	if _dock:
		remove_control_from_bottom_panel(_dock)
		_dock.queue_free()
		_dock = null


func _disable_plugin() -> void:
	if ProjectSettings.has_setting("autoload/" + PurrBuild.AUTOLOAD):
		remove_autoload_singleton(PurrBuild.AUTOLOAD)


## Before Play: the game is built, or Play doesn't start and the dock says why
func _build() -> bool:
	if _edits == null:   # A Godot too old
		return false
	# `godot --headless --build-solutions`: no panel to show a problem in and no Play to start later, so the build
	# waits for the addon's purr where it's on its way and says each problem on the console, or Godot says only that
	# "an EditorPlugin build callback failed"
	if DisplayServer.get_name() == "headless":
		_join_bg()
		var build := PurrBuild.new()
		build.waits = true
		var built := build.run(true)
		for line in PurrDock._headless_lines(built, build.diagnostics, build.output):
			printerr(line)
		for hint in build.hints:
			print(PurrDock.line_of(hint))
		_libraries = build.shared.watch
		if built:
			_built(build)   # a headless editor's Play too: its games take the host's edits
		built = built and _build_local_server()
		if built:
			Resume.before_play()
		return built
	_play_when_fetched = false
	var ok := _run(true) and _build_local_server()
	# The addon's own purr on its way: no error; the main scene plays when it's here (Godot doesn't say
	# which Play was pressed)
	_play_when_fetched = not ok and _last_waiting
	if ok:
		Resume.before_play()
	return ok


# Project > Tools > Cheetah: Discard Saved Match: the next Play starts from the beginning (purr_resume.gd)
func _discard_saved_match() -> void:
	Resume.forget()


# The dedicated server Play runs on this computer (purr_local_server.gd), of the game as it was just built. True where the
# project has none
func _build_local_server() -> bool:
	if not _needs_server():
		return true
	var program := LocalServer.next()
	if not _run(true, program, false, "", false):
		return false
	LocalServer.made(program)
	return true


func _runs_server() -> bool:
	return not PurrExport.runners(&"godot_network", false) and PurrStarts.runs_server(PurrExport.runners_mode())


# Whether it's to be built: the last one is of another game, or has an authenticator beside it, which is no part of the game
func _needs_server() -> bool:
	return _runs_server() and (not LocalServer.is_current() or LocalServer.has_check() or PurrAuthentication.named() != "" or PurrServerAuth.in_csharp())


const Resume := preload("res://addons/purr/build/purr_resume.gd")
const LocalServer := preload("res://addons/purr/build/purr_local_server.gd")
var _server_program := ""   # The one a save builds while the game plays


# Project > Tools > Cheetah: Build, pressed: its answer is a line (a Play's build says nothing when it works). A game that
# plays goes on with the new build, and waits for its server
func _build_now() -> void:
	if _run(true) and (not EditorInterface.is_playing_scene() or _build_local_server()):
		print("Purr: built the game")


func _check_now() -> void:
	_run(false)


# Project > Tools > Cheetah: Update Scripts: the old calls (`Simulated.on(tick, _move)`) of every script as attributes
# (`#@simulate`). A script that's open is changed in the script editor, with what isn't saved of it, and Undo takes it back
func _update_scripts() -> void:
	var codes := PurrLineTints.open_codes()
	var open := {}
	for path: String in codes:
		open[path] = codes[path].text
	var build := PurrBuild.new()
	var changed := build.update_scripts(open)
	for said in build.diagnostics:
		push_error(said.message)
	var unsaved := PackedStringArray()
	for path: String in changed:
		if codes.has(path):
			_rewrite(codes[path], changed[path])
			unsaved.append(path)
		elif ResourceLoader.has_cached(path):   # or the script editor opens it as it was
			(load(path) as GDScript).source_code = changed[path]
		EditorInterface.get_resource_filesystem().update_file(path)
	if changed.is_empty():
		print("Purr: no script has an old call to update")
	else:
		print("Purr: updated %d script%s: %s%s" % [changed.size(), "" if changed.size() == 1 else "s", ", ".join(changed.keys()),
			"" if unsaved.is_empty() else ". Save those open in the script editor: " + ", ".join(unsaved)])
	if unsaved.is_empty():
		_run(false)   # what is left, like a script that can't be read


# All of an open script's text, as one step of its Undo, with the caret and the lines shown where they were
static func _rewrite(code: CodeEdit, text: String) -> void:
	var at := [code.get_caret_line(), code.get_caret_column(), code.scroll_vertical]
	code.begin_complex_operation()
	code.remove_secondary_carets()
	code.select_all()
	code.insert_text_at_caret(text)
	code.end_complex_operation()
	code.set_caret_line(mini(at[0], code.get_line_count() - 1))
	code.set_caret_column(mini(at[1], code.get_line(code.get_caret_line()).length()))
	code.scroll_vertical = at[2]


# Project > Tools > Cheetah: Make Simulated...: the scripts and folders selected in the FileSystem dock, or the open script
func _make_selected_simulated() -> void:
	var paths := PackedStringArray()
	for path in EditorInterface.get_selected_paths():
		if path.get_extension() in ["gd", "cs"]:
			paths.append(path)
	var open := EditorInterface.get_script_editor().get_current_script()
	if paths.is_empty() and open != null:
		paths.append(open.resource_path)
	_make_simulated(paths)


func _make_simulated(paths: PackedStringArray) -> void:
	var unsaved := _tints.unsaved()
	if not unsaved.is_empty():   # What is on the disk is what is ported and written
		EditorInterface.get_editor_toaster().push_toast("Save your scripts first (File > Save All in the script editor): %s" % ", ".join(unsaved),
			EditorToaster.SEVERITY_WARNING)
		return
	_port.open(paths)


# Make Simulated wrote these: the editor goes on with them as they are now, and they're checked as saved scripts are
func _ported(paths: PackedStringArray) -> void:
	for path in paths:
		var script := load(path) as GDScript
		if script != null:
			script.source_code = FileAccess.get_file_as_string(path)
	for path in paths:
		_tints.reread(path)
		EditorInterface.get_resource_filesystem().update_file(path)
	for path in paths:
		var script := load(path) as GDScript
		if script != null:
			script.reload(true)
	_run_async(false)


# A dedicated server of the match, built by purr alone, where the developer picks
func _build_server() -> void:
	var dialog := EditorFileDialog.new()
	dialog.file_mode = EditorFileDialog.FILE_MODE_SAVE_FILE
	dialog.access = EditorFileDialog.ACCESS_FILESYSTEM
	dialog.title = "Build Dedicated Server"
	var name := String(ProjectSettings.get_setting("application/config/name", "game")).validate_filename().replace(" ", "_")
	dialog.current_file = (name if name != "" else "game") + "-server" + (".exe" if OS.get_name() == "Windows" else "")
	# A server is joined by games built as it is: an export's release build, or the editor's Play (DEBUG)
	dialog.add_option("Joined by", PackedStringArray(["Exported games (release)", "The editor's Play (debug)"]), 0)
	# Linux's server is built on every system
	if OS.get_name() != "Linux":
		dialog.add_option("Runs on", PackedStringArray([OS.get_name(), "Linux (x86_64)"]), 0)
	dialog.file_selected.connect(func(path: String) -> void:
		var release: bool = dialog.get_selected_options().get("Joined by", 0) == 0
		var linux: bool = dialog.get_selected_options().get("Runs on", 0) == 1
		dialog.queue_free()
		var program := path.get_basename() if path.get_extension() == "exe" else path
		if _run(true, program, release, "linux" if linux else ""):
			EditorInterface.get_editor_toaster().push_toast(
				"Purr: the dedicated server is %s%s" % [program if linux else path, ". On the Linux machine, run chmod +x on it" if linux and OS.get_name() == "Windows" else ""]))
	dialog.canceled.connect(dialog.queue_free)
	EditorInterface.get_base_control().add_child(dialog)
	dialog.popup_file_dialog()


# A saved simulated script is checked (purr schedule: no native build), and the dock shows what's wrong at once; while
# the game plays it's built, and the running game swaps the new build in (hot reload).
func _saved(resource: Resource) -> void:
	if _checking:
		return
	if resource is GDScript:
		var source: String = (resource as GDScript).source_code
		if not PurrBuild.is_simulated_base(PurrGDParser.read_header(source).extends) and not PurrBuild.is_simulated(resource as GDScript):
			return
	elif not (resource is Script and resource.resource_path.ends_with(".cs")):
		return
	_run_async(EditorInterface.is_playing_scene())


# A saved scene is checked too: the match is baked from the main scene and those code instantiates, and any of them may
# connect a signal to the match's code. Godot says a scene is saved here, and never as a resource (_saved)
func _scene_saved(_path: String) -> void:
	if not _checking:
		_run_async(EditorInterface.is_playing_scene())


# The InputMap changed (Project Settings > Input Map): the actions the match reads are written from it, so check again
# Late Join Limit is Checked's: with another it does nothing, and isn't shown
func _show_late_join_limit() -> void:
	ProjectSettings.set_as_internal(PurrBuild.LATE_JOIN_LIMIT, int(ProjectSettings.get_setting(PurrBuild.LATE_JOINERS, 0)) != 0)


# Prediction Range is Rollback's: with another it does nothing, and isn't shown
func _show_prediction_range() -> void:
	ProjectSettings.set_as_internal(PurrBuild.PREDICTION_RANGE, int(ProjectSettings.get_setting(PurrBuild.PREDICTION, 0)) != 0)


# What Console Key can be: each key the match's devices have, under the name they have for it
static func _console_keys() -> String:
	var out := PackedStringArray(["None:0"])
	var keys: Dictionary = PurrLowerInputs.table().key
	for key: int in keys:
		var name: String = keys[key][0]
		if keys[key].size() == 2:   # One of two, which are one key to Godot
			name = name.trim_prefix("left")
		out.append("%s:%d" % [name.capitalize().replace("F ", "F"), key])   # (Godot's capitalize makes "F 10" of f10)
	return ",".join(out)


func _settings_changed() -> void:
	_show_late_join_limit()
	_show_prediction_range()
	var actions := _input_map()
	if actions == _actions or _checking:
		return
	_actions = actions
	_run_async(false)


func _script_opened(_script: Script) -> void:
	_tints.refresh()
	_marks.refresh()


var _actions := ""


static func _input_map() -> String:
	var out := PackedStringArray()
	for p in ProjectSettings.get_property_list():
		if str(p.name).begins_with("input/"):
			out.append("%s=%s" % [p.name, var_to_str(ProjectSettings.get_setting(p.name))])
	return "\n".join(out)


# Play and an export build the game on this thread, in the files a check going on writes, so they wait for it to end
# first. An editor save never waits for a compiler here.
func _join_bg() -> void:
	if _bg_thread != null:
		var said: Variant = PurrBuild.EditorThread.finish(_bg_thread)
		if _phase == SavePhase.BUILD and _bg_full and said.code == 0:
			_built(_bg_build)
		_bg_thread = null
		_bg_build = null
		_bg_plan = {}
	_bg_queued = false
	_bg_queued_full = false


# An export builds the game on this thread, in the files a check going on writes: the check ends first, and is done again
# once the export is over
var _cut_short := false


func _export_begins() -> void:
	_cut_short = _bg_thread != null or _bg_queued
	_join_bg()


func _export_ends() -> void:
	if _cut_short:
		_cut_short = false
		_run_async(EditorInterface.is_playing_scene())


func _work(phase: SavePhase, job: Callable) -> void:
	_phase = phase
	_bg_thread = Thread.new()
	if _bg_thread.start(job) != OK:
		_bg_thread = null
		_bg_build._general("Purr: couldn't start a build. Try Cheetah: Check again.")
		_done(false)


func _run_async(full: bool) -> void:
	if _bg_thread != null or not _settled:
		_bg_queued = true
		_bg_queued_full = _bg_queued_full or full
		return
	_bg_build = PurrBuild.new()
	_bg_full = full
	var ready := _bg_build.begin(full)
	_last_waiting = _bg_build.waiting
	if _last_waiting:
		_fetching_shown = -1.0
		_watching = true
		make_bottom_panel_item_visible(_dock)
	elif ready:
		_work(SavePhase.LIBRARIES, _bg_build.check_libraries)
	else:
		_done(false)


# A new save supersedes the pending diagnostics. Declarations are published here, on the main thread, once checked; the
# match is worked out on the build's own, which asks this one for the scenes' nodes (EditorThread).
func _advance(result: Variant) -> void:
	if _phase == SavePhase.BUILD and _bg_full and result.code == 0:
		_built(_bg_build)   # superseded or not, a running game can have it
	if _phase == SavePhase.SERVER and result.code == 0 and _bg_build.publish_server(_server_program):
		LocalServer.made(_server_program)   # ...which waits for its server (purr_local_server.gd)
	if _bg_queued and not (_phase == SavePhase.BUILD and _bg_full and result.code == 0 and _runs_server()):
		_done(false)
		return
	match _phase:
		SavePhase.LIBRARIES:
			_libraries = _bg_build.shared.watch
			if not _bg_build.publish_libraries(result):
				_done(false)
				return
			if _bg_build.cs_build != null:
				var cs := PurrBuildCSharp.find_purr_cs(_bg_build.purr_path)
				_work(SavePhase.CSHARP, _bg_build.compile_csharp.bind(cs))
				return
		SavePhase.CSHARP:
			if not result:
				_done(false)
				return
		SavePhase.BAKE:
			_bg_plan = result
			if _bg_plan.ok:
				_work(SavePhase.BUILD, PurrBuild.invoke_purr.bind(_bg_plan.purr_path, _bg_plan.args))
			else:
				_done(false)
			return
		SavePhase.BUILD:
			var ok := _bg_build.finish(result, _bg_plan.lower, _bg_plan.args)
			if ok and _bg_full and _needs_server():
				_server_program = LocalServer.next()
				_work(SavePhase.SERVER, PurrBuild.invoke_purr.bind(_bg_plan.purr_path, _bg_build.server_args(_server_program)))
			else:
				_done(ok)
			return
		SavePhase.SERVER:
			_done(_bg_build.finish(result, _bg_plan.lower, _bg_build.server_args(_server_program)))
			return
	_work(SavePhase.BAKE, _bg_build.bake.bind(_bg_full))


func _done(ok: bool) -> void:
	if not _bg_queued:
		_present_result(_bg_build, _bg_full, ok)
	_bg_build = null
	_bg_plan = {}
	_bg_queued_full = _bg_queued_full or _bg_full
	_run_queued()


func _run_queued() -> void:
	var full := _bg_queued_full
	_bg_queued_full = false
	if _bg_queued:
		_bg_queued = false
		_run_async(full)


# `said` false: the panel goes on with what it says of the game, unless this fails
func _run(full: bool, server := "", release := false, system := "", said := true) -> bool:
	# The build of a save that a playing game waits for is done again after this one, where this isn't the same
	var cut_short := (_bg_queued_full or _bg_full and _bg_thread != null) and (not full or server != "")
	_join_bg()
	_checking = true
	var build := PurrBuild.new()
	var ok := build.run(full, release, server, system)
	_checking = false
	_libraries = build.shared.watch
	_last_waiting = build.waiting
	if build.waiting:
		_fetching_shown = -1.0   # the panel's line of how far the fetch is, written again at once
		_watching = true
		make_bottom_panel_item_visible(_dock)
		return false
	if ok and full and server == "" and not release:
		_built(build)
	if said or not ok:
		_present_result(build, full, ok)
	if cut_short:
		_run_async(EditorInterface.is_playing_scene())
	return ok


# The project's build, which the editor's games take, changed
func _built(build: PurrBuild) -> void:
	_edits.built(build.purr_path, build.shared.project_args())


func _present_result(build: PurrBuild, full: bool, ok: bool) -> void:
	_dock.show_result(build, full)
	_tints.show(build.diagnostics + build.hints, build.texts)
	var errors := 0
	for d in build.diagnostics:
		if d.severity == "error":
			errors += 1
			printerr(PurrDock.line_of(d))
	if not ok:
		var first: Dictionary = build.diagnostics[0] if not build.diagnostics.is_empty() else {"message": "the build failed"}
		EditorInterface.get_editor_toaster().push_toast("Purr: %d problem%s: %s" % [errors, "" if errors == 1 else "s", first.message],
			EditorToaster.SEVERITY_ERROR)
		make_bottom_panel_item_visible(_dock)
