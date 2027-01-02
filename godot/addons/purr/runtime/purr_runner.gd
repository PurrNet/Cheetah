@icon("res://addons/purr/icons/PurrRunner.svg")
## Runs the game's simulation, as the `Purr` autoload. It loads the built game, runs it every frame and updates each
## simulated node. Only one can run at a time.
class_name PurrRunner
extends Node

# <embed_api enums>
## What a frame's game said (purr_embed_log_kind)
enum Log { GAME = 1, PROBLEM = 2, RELOADED = 3, STARTED_OVER = 4, NOTICE = 5, GAME_ERROR = 6 }
## ...and how it's shown (purr_embed_weight)
enum _Weight { LINE = 0, WARNING = 1, ERROR = 2, QUIET = 3 }
## purr_session_request_kind
enum Request { START = 1, JOIN = 2, CONNECT = 3, LEAVE = 4, OPEN = 5, CLOSE = 6, KICK = 7, KICK_ALL = 8, END = 9, BAN = 13, UNBAN = 14 }
## What became of this machine's session (purr_embed_session_kind)
enum _Told { CONNECTED = 1, DISCONNECTED = 2, ROOM = 3, JOINED = 4, LEFT = 5, HOST = 6, ASKED = 7 }
# </embed_api>

## Who runs the game's matches.
enum HostingMode {
	PROJECT_SETTING,  ## Project Settings > Cheetah > Hosting Mode
	PLAYER_HOSTED,    ## The player who opens the match runs it for everyone
	CONSENSUS,        ## No player hosts, so the match goes on when any of them leaves
	DEDICATED_SERVER, ## A server you deploy runs the matches, and players join it. Session.open() has nothing to open
	SINGLE_PLAYER,    ## One player and no network. Session.start() starts the match, and nobody can join it
}

## How this machine joins a Consensus match that's under way
enum LateJoiners {
	PROJECT_SETTING, ## Project Settings > Cheetah > Late Joiners, or `[assembly: Settings]` in a C# game that has one
	CHECKED,         ## Plays every tick since the start itself, so a cheater can't give it a false state. If that would take longer than `late_join_limit`, it takes a player's copy instead
	ALWAYS_CHECKED,  ## Never takes a copy, however long the join takes
	NEVER_CHECKED,   ## Takes a player's copy right away, for the fastest joins
}

## Who runs the game's matches. Read as the game starts.
@export var hosting_mode := HostingMode.PROJECT_SETTING
## The PurrLay region for new Consensus rooms, like `france`. Empty uses the project's setting, or the region that
## answers first.
@export var region := ""
## The game's command line, like `--start`, `--host`, `--join <room>` or `--seed <n>`. One that starts, hosts or joins a
## match is used instead of Project Settings > Cheetah > Testing's start flags.
@export var arguments: PackedStringArray = []
## Ticks per second. 0 uses the game's own setting.
@export var tick_rate := 0
## The folder with the built game. Empty uses the project's (res://.godot/purr).
@export var build_folder := ""
## Off (the default): matches use Purr's rooms. Open gives a room code to join with.
## On: matches use Godot's own UDP. Open listens on a port, Join takes "<address>:<port>" and find_hosts finds
## matches on the LAN. A change applies to the next match opened or joined.
@export var godot_network := false:
	set(value):
		godot_network = value
		if simulation:
			_supply()
## The address Godot's UDP listens on: "*" for every address, "127.0.0.1" for this machine only.
@export var bind_address := "*":
	set(value):
		bind_address = value
		if _network:
			_network.bind_address = value
## How softly objects move to their right place after a wrong prediction. 1 adapts to the player's ping, 2 takes twice
## as long, 0 jumps at once. Changes only what this machine shows. Starts as Project Settings > Cheetah > Correction
## Smoothing.
var correction_smoothing := float(ProjectSettings.get_setting(CORRECTION_SMOOTHING_SETTING, 1.0)):
	set(value):
		correction_smoothing = value
		if simulation:
			simulation.correction_smoothing(value)
## How this machine joins a Consensus match that's under way, over Project Settings > Cheetah > Late Joiners. It applies to
## the next join, so a game can always check its ranked matches and never those among friends.
##   Purr.late_joiners = PurrRunner.LateJoiners.ALWAYS_CHECKED
var late_joiners := LateJoiners.PROJECT_SETTING:
	set(value):
		late_joiners = value
		_say_late_join()
## With LateJoiners.CHECKED, how many seconds this machine may take to play the match from its start before it takes a
## player's copy instead: 1 to 3600. Set `late_joiners` to CHECKED first: the others have no limit.
var late_join_limit := 20:
	set(value):
		if value < 1 or value > 3600:
			push_error("Purr: late_join_limit takes 1 to 3600 seconds, not %d. For no limit, set late_joiners to PurrRunner.LateJoiners.ALWAYS_CHECKED." % value)
			return
		if late_joiners != LateJoiners.CHECKED:
			push_error("Purr: late_join_limit is only used with PurrRunner.LateJoiners.CHECKED, and late_joiners is %s. Set late_joiners to CHECKED first." % LateJoiners.find_key(late_joiners))
			return
		late_join_limit = value
		_say_late_join()
## Runs the simulation on its own thread, so a slow tick doesn't hold up the frame. What you see is one frame later, or
## more while ticks are slow. Has no effect on the web. Starts as Project Settings > Cheetah > Separate Thread.
var separate_thread := bool(ProjectSettings.get_setting(SEPARATE_THREAD_SETTING, false))
var _network: PurrUdpNetwork   # while godot_network is on: before_frame, after_frame, close

## Emitted every frame, after the match's state was read.
signal frame_shown(packet: PurrPacket)
## Emitted for each line the game logs (Debug.Log) and each message from Purr.
signal logged(kind: int, text: String)
## Emitted once this machine is in a match. Same as Session.connected.
signal connected()
## Emitted when this machine leaves a match, is removed from it, or can't join it. `reason` is a Session.Reason.
## Same as Session.disconnected.
signal disconnected(reason: int, message: String)
## Emitted when the code others join with changes. Same as Session.room_changed.
signal room_changed(room: String)
## Emitted when another player joins the match. Same as Session.player_joined.
signal player_joined(player: int)
## Emitted when another player leaves the match. Same as Session.player_left.
signal player_left(player: int)
## Emitted when another machine takes over the match. Same as Session.host_changed.
signal host_changed(here: bool)
## Emitted when the game can't start. `error` says why.
signal failed(error: String)
## Emitted when find_hosts finds a match on the LAN. Join it with "<address>:<port>".
signal host_found(room: String)
## Emitted when a found match closed or left the network.
signal host_gone(room: String)

## The matches find_hosts can see now, each as "<address>:<port>".
var hosts_found: Array[String]:
	get:
		var rooms: Array[String] = []
		rooms.assign(_finder.hosts.keys())
		return rooms

var _authentication := PurrAuthentication.new()
## What a PurrAnimator answers this machine's own code, GDScript's and C#'s
var _animators := preload("res://addons/purr/runtime/animator_shown.gd").new(self)
## ...and a PurrNavigationAgent3D
var _agents := preload("res://addons/purr/runtime/agent_shown.gd").new(self)
var _tiles := preload("res://addons/purr/runtime/tiles_shown.gd").new(self)
var _resources := preload("res://addons/purr/runtime/resources_shown.gd").new(self)
var _looks := preload("res://addons/purr/runtime/animator_looks.gd").new(self)
## The packets of Session.send_packet and Session.subscribe, GDScript's and C#'s
var _packets := preload("res://addons/purr/runtime/purr_packets.gd").new(self)
var _guest_frame_us := -1
var _asked := {}        # Each request made with ask() that isn't over yet, by its number: what hears how it went
var _asked_early: Array[Array] = []   # ...and those made before the game runs (_too_early): [kind, text, number, told, scene]
var _finder := PurrLanFinder.new()
var _monitors: PurrProfile._Monitors   # a debug build's Debugger > Monitors (purr_profile.gd)

var simulation: Object:
	set(value):
		simulation = value
		_lose_csharp_types()
var schema: PurrSchema:
	set(value):
		schema = value
		_lose_csharp_types()
var packet: PurrPacket
var _joined_room := ""   # Some transports only report the code on the host
var _status_dirty := true
var _status_cache: Dictionary = {}
var status: Dictionary:
	get:
		if _status_dirty and simulation != null:
			_status_cache = simulation.status()
			if _joined_room != "":
				var state := int(_status_cache.get("state", -1))
				if state == 0 or _status_cache.get("server", false):
					_joined_room = ""
				elif state == 2 and _status_cache.get("room", "") == "":
					_status_cache.room = _joined_room
			_status_dirty = false
		return _status_cache
	set(value):
		_status_cache = value
		_status_dirty = false
## Why the game isn't running, or "" while it is.
var error := ""
## What the match last said of its clock, which Match reads: its time scale, the ticks and the fixed steps it has lost to
## it (Purr's Time.Scale, in a game that sets Match.time_scale), and `level_at`, the match's time at its last scene
## change (SceneLoads.Scenes.loadedAt, of a game whose simulated code changes the scene or reads which the match has)
var clock := {"time_scale": 1.0, "lost": 0.0, "missed": 0, "level_at": 0.0}

const DEFAULT_FOLDER := "res://.godot/purr"
## The PurrNet project rooms on PurrLay are counted for, as Project > Tools > PurrNet > Link Free Project keeps it:
## project settings, so an exported game carries them.
const PROJECT_KEY_SETTING := "purrnet/project/public_key"
const PROJECT_ID_SETTING := "purrnet/project/id"
const PROJECT_NAME_SETTING := "purrnet/project/name"
## Project Settings > Cheetah > Hosting Mode and Region, which an exported game carries. The mode is one of HOSTING_HINT's
## numbers, HostingMode's less one; Consensus where nothing is saved.
const HOSTING_SETTING := "cheetah/hosting_mode"
const HOSTING_HINT := "Single Player:3,Consensus:1,Player Hosted:0,Dedicated Server:2"
const HOSTING_DEFAULT := 1
const REGION_SETTING := "cheetah/region"
## Project Settings > Cheetah > Debug > Desync Check: each tick run again in a debug run, a tick that comes out otherwise
## said as an error with the fields where it differs; off in exported release builds
const DESYNC_CHECK_SETTING := "cheetah/debug/desync_check"
## Project Settings > Cheetah > Debug > Console Key: Godot's number of the key that opens the dev console, KEY_NONE for none
const CONSOLE_KEY_SETTING := "cheetah/debug/console_key"
const CONSOLE_KEY_DEFAULT := KEY_QUOTELEFT
## Project Settings > Cheetah > Correction Smoothing, which an exported game carries
const CORRECTION_SMOOTHING_SETTING := "cheetah/correction_smoothing"
## Project Settings > Cheetah > Separate Thread, which an exported game carries
const SEPARATE_THREAD_SETTING := "cheetah/separate_thread"
const TIME_TRAVEL_SETTING := "cheetah/debug/time_travel_seconds"
const Telemetry := preload("purr_telemetry.gd")


## The linked project's public key, or "" when none is linked.
static func project_key() -> String:
	return str(ProjectSettings.get_setting(PROJECT_KEY_SETTING, "")).strip_edges()


## The key that opens the dev console, KEY_NONE for none and in a release export, which has no console
static func console_key() -> int:
	if not OS.is_debug_build():
		return KEY_NONE
	var key: Variant = ProjectSettings.get_setting(CONSOLE_KEY_SETTING, CONSOLE_KEY_DEFAULT)
	if key is int:
		return key
	push_error("Purr: %s in project.godot is %s, which isn't a key's number, so the console opens with backquote. Pick a key in Project Settings > Cheetah > Debug > Console Key, or write its number in Godot's Key enum (%d is F10, 0 is no key)." % [CONSOLE_KEY_SETTING, var_to_str(key), KEY_F10])
	return CONSOLE_KEY_DEFAULT


## The Hosting Mode of a game with this runner's: its own, or the project's
static func hosting_of(own: HostingMode) -> HostingMode:
	if own != HostingMode.PROJECT_SETTING:
		return own
	var saved := int(ProjectSettings.get_setting(HOSTING_SETTING, HOSTING_DEFAULT)) + 1
	return (saved if saved > HostingMode.PROJECT_SETTING and saved <= HostingMode.SINGLE_PLAYER else HOSTING_DEFAULT + 1) as HostingMode


# As purr_embed_late_join takes it
func _say_late_join() -> void:
	if simulation:
		simulation.late_join({LateJoiners.CHECKED: late_join_limit, LateJoiners.ALWAYS_CHECKED: -1, LateJoiners.NEVER_CHECKED: -2}.get(late_joiners, 0))


# The game's command line, its hosting mode before what `arguments` says. Each mode is said: the embed's own is Consensus
func _words() -> PackedStringArray:
	var mode := hosting_of(hosting_mode)
	if godot_network:
		if hosting_mode != HostingMode.PROJECT_SETTING and hosting_mode != HostingMode.PLAYER_HOSTED:
			push_warning("Purr: godot_network carries the match over Godot's UDP, so Hosting Mode's %s isn't used. Turn one of the two off on the PurrRunner." % HostingMode.find_key(hosting_mode).capitalize())
		mode = HostingMode.PLAYER_HOSTED
	if mode != HostingMode.CONSENSUS:
		var word: String = {HostingMode.PLAYER_HOSTED: "player", HostingMode.DEDICATED_SERVER: "dedicated", HostingMode.SINGLE_PLAYER: "single"}[mode]
		return PackedStringArray(["--hosting", word]) + arguments
	var words := PackedStringArray(["--hosting", "consensus"])
	var where := region.strip_edges()
	if where == "":
		where = str(ProjectSettings.get_setting(REGION_SETTING, "")).strip_edges()
	if where != "":
		words.append_array(["--region", where])
	if late_joiners != LateJoiners.PROJECT_SETTING:   # Set before the game starts, which may join a match by itself
		words.append_array(["--late-joiners", {LateJoiners.ALWAYS_CHECKED: "always", LateJoiners.NEVER_CHECKED: "never"}.get(late_joiners, str(late_join_limit))])
	return words + arguments


func _ready() -> void:
	if Engine.is_editor_hint() or Engine.get_main_loop() is PurrAuthenticatorServer:
		return   # ...or beside a dedicated server, where the project runs to check who joins, and is in no match
	if get_tree().has_meta(&"purr_initial_build") and get_parent() == get_tree().root and name == &"Purr":
		get_tree().remove_meta(&"purr_initial_build")
		# quit() in _initialize still allows ready and a final frame. Only open a match if the script continues.
		get_tree().process_frame.connect(_after_build_frame, CONNECT_ONE_SHOT)
		return
	_open_match()


func _after_build_frame() -> void:
	get_tree().process_frame.connect(_open_match, CONNECT_ONE_SHOT)


var _menu_paths: Array[String] = []
var _initial_map: Dictionary = {}   # Read once for startup and consumed by the first _find_nodes


func _read_menu_paths(data: Dictionary) -> void:
	_menu_paths.clear()
	if data.get("menu", false):
		for level in data.levels:
			_menu_paths.append(level.path)


func _open_match() -> void:
	var autoload := get_node_or_null(^"/root/Purr") as PurrRunner
	# (One with no simulation yet opens it in a moment, after a build in this same process)
	if autoload != null and autoload != self and autoload.error == "" and (autoload.simulation == null or autoload.simulation.is_running()):
		_fail("Purr: the `Purr` autoload already runs the match. Delete the PurrRunner node from your scene (%s)." % get_path())
		return
	_animators.next_game()
	_agents.next_game()
	var copies := other_copies()
	if copies != "":
		push_error(copies)
	if OS.has_feature("web"):
		_reset_clock()
		simulation = PurrWebSimulation.new()
	else:
		if not ClassDB.class_exists("PurrSimulation"):
			_fail("Purr: the Cheetah extension isn't loaded, so the game can't run. Install the addon again (res://addons/purr), then restart the editor.")
			return
		_reset_clock()
		simulation = ClassDB.instantiate("PurrSimulation")
		_shown_here = simulation._show_here(true)
	var folder := game_folder()
	if (OS.has_feature("editor") and folder == ProjectSettings.globalize_path(DEFAULT_FOLDER)
			and not Engine.has_meta(&"purr_build_failed")
			and (OS.get_cmdline_args().has("--script") or OS.get_cmdline_args().has("-s"))):
		var changed: String = load("res://addons/purr/build/purr_build.gd").new().stale_input()
		if changed != "":
			_fail("Cheetah: stale simulation (%s). Rebuild with tests/build_game.gd as in the Testing guide before running this test." % changed)
			get_tree().quit(1)
			return
	# An autoload enters before the scene. A standalone menu owns startup, while Play Scene
	# in a gameplay level still uses the project's testing flags.
	var map := map_file(folder)
	if FileAccess.file_exists(map):
		var data = JSON.parse_string(FileAccess.get_file_as_string(map))
		if data is Dictionary:
			_initial_map = data
			_built_scene_path = str(data.get("scene", ""))
			_read_menu_paths(data)
		if not _menu_paths.is_empty():
			if get_tree().current_scene == null:
				await get_tree().process_frame
			if get_tree().current_scene:
				_level = maxi(0, _menu_paths.find(get_tree().current_scene.scene_file_path))
			if simulation.has_method("menu_level"):
				simulation.menu_level(maxi(1, _level))
	var start := PurrStarts.Start.NONE
	if _menu_paths.is_empty() or _level > 0:
		start = PurrStarts.ask(arguments, HostingMode.PLAYER_HOSTED if godot_network else hosting_of(hosting_mode))
	var words := _words()
	if not godot_network:   # Else once the extension has it (below)
		match start:
			PurrStarts.Start.HOST: words.append_array(["--host", "--room", PurrStarts.room()])
			PurrStarts.Start.SERVE: words.append_array(["--host", "--no-player", "--room", PurrStarts.room()])
			PurrStarts.Start.JOIN:
				words.append_array(["--join", PurrStarts.room()])
				_joined_room = PurrStarts.room()
			PurrStarts.Start.CONNECT: words.append_array(["--connect", _place(PurrStarts.server_address(), PurrStarts.server_port())])
			PurrStarts.Start.ALONE: words.append("--start")
	if not simulation.open(folder, words, tick_rate, project_key()):
		# A script's run that built the game, failed and said why (PurrBuild.FAILED_MARK), then quits: the game that
		# isn't there is that build's, and saying so again reads as another failure
		if Engine.has_meta(&"purr_build_failed"):
			error = simulation.last_error()
			return
		_fail(simulation.last_error())
		_drain_log()
		return
	_packets.begin()
	var schema_text: String = simulation.schema()
	if schema_text != "":
		schema = PurrSchema.parse(schema_text)
		if schema == null:
			_fail("Purr: can't read the game's schema. Build the game again.")
			return
	elif not OS.has_feature("web"):
		_fail("Purr: can't read the game's schema. Build the game again.")
		return
	_folder = folder
	Input.joy_connection_changed.connect(func(device: int, connected: bool) -> void: _pad_connection(device, connected))
	# The debugger's Cheetah tab times the match while it records (purr_profile.gd): only a run with the editor's debugger
	if EngineDebugger.is_active() and not EngineDebugger.has_profiler(PurrProfile.NAME):
		var profiler := PurrProfile._Profiler.new(self)
		EngineDebugger.register_profiler(PurrProfile.NAME, profiler)
		EngineDebugger.register_message_capture(PurrProfile.NAME, profiler.hear)
		EngineDebugger.send_message(PurrProfile.NAME + ":ready", [])   # the tab answers with its Record
	# ...and its Time Travel tab pauses, shows and records it (purr_travel.gd)
	if EngineDebugger.is_active() and not EngineDebugger.has_capture(PurrTravel.NAME):
		PurrTravel.new().follow(self)
	# ...and a value changed in its Inspector goes into the match (purr_inspected.gd)
	if EngineDebugger.is_active() and not EngineDebugger.has_capture(PurrInspected.NAME):
		PurrInspected.new().follow(self)
	# ...and it registers the build a Consensus room waits for (purr_consensus.gd)
	if OS.has_feature("editor") and EngineDebugger.is_active() and not EngineDebugger.has_capture(PurrConsensus.NAME):
		PurrConsensus.new().follow(self)
	elif OS.has_feature("editor") and project_key() == "":
		simulation.consensus_registers(true)   # With no project there's nothing to register, and any run with the editor's program has rooms
	# Edits in every editor of a match: the editor's own Play of the project's build
	if OS.has_feature("editor") and EngineDebugger.is_active() and folder == ProjectSettings.globalize_path(DEFAULT_FOLDER):
		load("res://addons/purr/build/purr_edits_game.gd").new().follow(self)
		load("res://addons/purr/build/purr_resume.gd").begin(self)
	if OS.is_debug_build() and _monitors == null:
		_monitors = PurrProfile._Monitors.new(self)
		_monitors.add()
	if OS.is_debug_build() and bool(ProjectSettings.get_setting(DESYNC_CHECK_SETTING, false)):
		simulation.desync_check(true)
	if correction_smoothing != 1.0:
		simulation.correction_smoothing(correction_smoothing)
	var keep_s := float(ProjectSettings.get_setting(TIME_TRAVEL_SETTING, 0.0))
	if keep_s > 0.0:
		simulation.travel_keep(keep_s)
	_supply()
	_authentication.start(simulation)
	if godot_network:
		match start:
			PurrStarts.Start.HOST: request(Request.OPEN, "", PurrStarts.port())
			PurrStarts.Start.SERVE:
				simulation.request(Request.START, "", _UNPLAYED)   # (Not a request that gives up this game's place)
				request(Request.OPEN, "", PurrStarts.port())
			PurrStarts.Start.JOIN: request(Request.JOIN, "127.0.0.1:%d" % PurrStarts.port())
	elif start == PurrStarts.Start.SERVER or start == PurrStarts.Start.SERVER_PLAYED:   # In the editor alone
		load("res://addons/purr/build/purr_local_server.gd").new().follow(self, start == PurrStarts.Start.SERVER_PLAYED)


const _UNPLAYED := 1   # PURR_START_UNPLAYED


# "<address>:<port>", an IPv6 one in brackets
static func _place(address: String, port: int) -> String:
	return "%s:%d" % ["[%s]" % address if ":" in address and not address.begins_with("[") else address, port]


# What carries the next match: Godot's UDP (godot_network), or Purr's rooms
func _supply() -> void:
	if godot_network:
		if _network == null:
			_network = PurrUdpNetwork.new()
			_network.bind_address = bind_address
			_network.game = _game_name()
			simulation.network_supply(true, PurrUdpNetwork.DATAGRAM)
	elif _network != null:
		_network = null
		simulation.network_supply(false, 0)


## Looks for matches of this game on the LAN that use Godot's UDP. host_found and host_gone report changes, and
## hosts_found lists them all. Returns false if it can't listen. find_hosts(false) stops.
func find_hosts(listen := true) -> bool:
	if not listen:
		_finder.stop()
		return true
	var why := _finder.start(bind_address, _game_name())
	if why != "":
		push_error(why)
		return false
	return true


# What a host announces its game as, and what a finder hears only: the project's name
func _game_name() -> String:
	var name: String = ProjectSettings.get_setting("application/config/name", "")
	return name if name != "" else "purr"


var _folder := ""
var _waited := 0   # frames the match ran before its main scene was there (_scene_ready)


# Whether the scene the game was built for is there to find its nodes in: the current scene, or the runner's parent
# where it isn't an autoload. A script's run (`--script`) has no current scene: a test adds the main scene under the
# root itself, which is made the current scene here, as Godot's run of the main scene would. A match that goes on
# without it is said once, with what to write.
func _scene_ready() -> bool:
	var tree := get_tree()
	if tree.current_scene != null or get_parent() != tree.root:
		return true
	var built := _built_scene()
	for child in tree.root.get_children():
		if child != self and built != "" and child.scene_file_path == built:
			tree.current_scene = child
			return true
	_waited += 1
	if _waited == 120 and built != "":
		push_warning("Purr: the match runs, but its main scene %s isn't in the tree, so none of its simulated nodes are in the match. In a test run with --script, add it: `get_tree().root.add_child(load(\"%s\").instantiate())`, or `change_scene_to_file(\"%s\")`." % [built, built, built])
	return false


var _built_scene_path: Variant = null

# The main scene the game was built for (godot.json's), "" for none
func _built_scene() -> String:
	if _built_scene_path == null:
		var path := map_file(_folder)
		var data: Variant = JSON.parse_string(FileAccess.get_file_as_string(path)) if FileAccess.file_exists(path) else null
		_built_scene_path = str(data.get("scene", "")) if data is Dictionary else ""
	return _built_scene_path
## Where a match whose edits its editors share has its build (purr_edits_game.gd), "" for the project's
var held_folder := ""


## Where the game's files are: `build_folder` where it's set; `--purr-folder <path>` after Godot's `--` on the command
## line; an exported game's `purr` folder beside its executable (PurrExport); else the editor's build of the project
func game_folder() -> String:
	if held_folder != "":
		return held_folder
	if build_folder != "":
		return ProjectSettings.globalize_path(build_folder)
	return default_game_folder()


static func default_game_folder() -> String:
	var args := OS.get_cmdline_user_args()
	var at := args.find("--purr-folder")
	if at >= 0 and at + 1 < args.size():
		return args[at + 1]
	if not OS.has_feature("editor"):
		if OS.has_feature("android") or OS.has_feature("ios") or OS.has_feature("web"):
			return "res://.purr-export"
		return _beside_player()
	return ProjectSettings.globalize_path(DEFAULT_FOLDER)


# The folder a desktop player's libraries are in (PurrExport.TARGET and MAC_TARGET: that class is the editor's, and isn't in an export)
static func _beside_player() -> String:
	var beside := OS.get_executable_path().get_base_dir()
	if OS.get_name() == "macOS":
		beside = beside.get_base_dir().path_join("Resources")   # a .app's Contents/Resources
	return beside.path_join("purr")


## Where the godot.json of the game in `folder` is: in there, but an exported game's is in its pack (PurrExport.BUNDLED), where
## no player comes across it. One beside a player is of an export before this one, which wrote it there
static func map_file(folder: String) -> String:
	var there := folder.path_join("godot.json")
	var packed := "res://.purr-export/godot.json"
	if OS.has_feature("editor") or (folder != _beside_player() and FileAccess.file_exists(there)):
		return there
	return packed if FileAccess.file_exists(packed) else there


## The main scene's simulated nodes, by GodotSource.node: what the build wrote in godot.json, found in this scene
var _nodes: Array = []
var _classes: Array[String] = []
## Each one's parent among them (a simulated node nested under another), or -1
var _parents: Array[int] = []
## Each one's place in _nodes, by its GodotSource.node (a number the build gives its path)
var _index := {}
## The scenes simulated code instantiates, by GodotScene.scene: {path, class, packed, parts (the nodes under its root
## the match has, by Godot.ScenePart.node: {path, class, parent}), components ([{path, class, part_node}])}
var _finds_scenes := false   # The build looked for the scenes code may make (godot.json's `finds`)
var _scenes: Array = []
## Main scene SimulatedComponent children, keyed by parent _nodes index: [{node: Node, class: String}]
var _node_components := {}
## Every entity's node this frame and the last, by "<birth>:<lineage>"
var _by_entity := {}
## The nodes of entities gone this frame, hidden or being freed, keyed by slot, which their `destroyed` is still emitted on
var _leaving := {}
var _leaving_by_entity := {}
## ...and their SimulatedComponent children, by slot, which a C# one's handlers of those events are still run on
var _leaving_comps := {}
# Static systems bind once per slot, after its component nodes are available.
var _system_views := []
var _frame_views := {}
var _system_signals := {}
# Active slots whose node or component child exposes C# _PurrDispatchViews (filtered to active views when batched).
var _view_slots := {}
# C# batched bridge state (PurrCSharpGlobals._PurrRegisterSlot / _PurrApplyFields / _PurrDispatchAllViews).
var _cs_slots := {}
var _gd_view_slots := {}
var _non_cs_slot := {}
var _cs_has_leaving := false
var _of_csharp := false   # The game's simulated code is C#
var _turns := false        # ...and disables nodes of the match, or has some saved Disabled (PurrLowerOff)
var _csharp_batch := false
var _csharp_hears := false   # ...and takes a frame's events whole (_PurrHear)
# What Simulated.find_all found, kept until a node enters, leaves or moves in the tree, or the match gives or takes one:
# every node that is alive, in the tree's order, and those of each class asked for
var _found_all := []
var _found_of := {}
var _found_in: Node = null   # the scene they were found in, null where nothing is kept
var _tree_watched := false   # the tree says its next change
var _csharp_found := false   # C# keeps its own (Match.FindAll)
var _binding := false        # the match gives and takes nodes now: what is found meanwhile isn't kept
var _packed_fields := false
## Compiled view lambdas from godot.json (`Simulated.view` / `Simulated.view_verified`)
var _views_meta := {}
var _views_script: GDScript
var _views_alone := {}   # where one of them doesn't compile, the script of each of the others
## The C# Views' events with a line no node played, each said once
var _shown_unplayed := {}
## Extra event names from godot.json (e.g. C# [On<T>, Local] events) that view_want should deliver
var _extra_events: Array = []
var _csharp_safe := false   # ...and whether some C# hears how an agent's node is to go (_hear_safe)
## What the simulation's code asks of the player's camera and screen (godot.json's `screen`):
## the sampler worked out each frame, the local singleton it fills, its numbers, and whether the missing camera was said
var _screen_script: GDScript
var _screen_singleton := ""
var _screen_numbers := PackedFloat32Array()
var _screen_said := 0
## What the simulation's code reads of the Input Map's actions (godot.json's `actions`): each [an _Asks, the place of its
## answer, the actions, whether they match exactly or their deadzone], the local singleton the answers go to, the answers in
## its fields' order, whether those hold a frame no step was given, and the actions said to be missing
enum _Asks { HELD, PRESSED, RELEASED, STRENGTH, RAW, AXIS, VECTOR }
var _action_reads: Array = []
var _action_singleton := ""
var _action_numbers := PackedFloat32Array()
var _actions_kept := false
var _actions_missing := {}
## Whether the game's inputs carry the player's camera, and the schema that was looked up in
var _camera_schema: PurrSchema
var _camera_sent := false
## Simulated scripts by class name (for syncing static simulated vars from `<Class>Statics` singletons)
var _class_scripts := {}
## Per-slot tables indexed by C's compact entity slot (O(1) per changed row, zero string keys per frame)
var _slot_node: Array = []
var _slot_components: Array = []   # Dictionary (StringName class -> Node) or null
var _slot_comp_nodes: Array = []   # Array of unique SimulatedComponent child Nodes, or null
var _slot_key := PackedStringArray()
var _slot_is_scene_node := PackedByteArray()
var _slot_source_at := PackedInt32Array()
var _slot_scene_id := PackedInt32Array()
var _slot_part_node := PackedInt32Array()
var _slot_part_parent: Array = []
var _slot_part_root := PackedInt32Array()   # the slot of the scene's root it is a part of
const PART_SCENE := 65536   # PurrLower.PART_SCENE
var _slot_scale3: Array = []
var _slot_scale2: Array = []
var _slot_has_entity := PackedByteArray()
var _slot_is_3d := PackedByteArray()
var _slot_is_2d := PackedByteArray()
var _slot_home_parent: Array = []
var _slot_sim_parent := PackedInt32Array()
var _slot_strayed := PackedByteArray()
var _slot_on_bone := PackedByteArray()   # 1 for a node its BoneAttachment3D places (_posed), or in 2D the bone it is or is under
var _owner_of := {}      # slot: player id
var _last_me := -1
var _slot_under := PackedByteArray()   # a body's node is under another node of the match
## The extension places the nodes and writes the GDScript fields itself, from the packet (_show_here).
## The web's adapter has no extension: it hands every row out, and _apply_step shows them.
var _shown_here := false

# Call the engine transform methods directly. Property access can cross the C# script
# boundary even though the property belongs to Node3D or Node2D.
# Parts precede scene children. Within each group, the bake puts parents first.
const ChildPose = _ChildPose
class _ChildPose:
	var order: int
	var child3: Node3D
	var parent3: Node3D
	var child2: Node2D
	var parent2: Node2D
	var in_world: bool
	var sized: bool   # whether a place in the world has its scale: its node's own otherwise, once what it's under is placed
	var local: Variant

	func _init(at: int, child: Node, parent: Variant) -> void:
		order = at
		if child is Node3D:
			child3 = child
			if is_instance_valid(parent):
				parent3 = parent as Node3D
		elif child is Node2D:
			child2 = child
			if is_instance_valid(parent):
				parent2 = parent as Node2D

	func apply() -> void:
		if is_instance_valid(child3):
			if in_world:
				var size := Vector3.ONE if sized else child3.get_global_transform().basis.get_scale()
				if size.x * size.y * size.z != 0.0:   # (under one of no size it has no place of its own to be put)
					child3.set_global_transform((local as Transform3D) * Transform3D(Basis.from_scale(size), Vector3.ZERO) if not sized else local)
			elif is_instance_valid(parent3):
				child3.set_global_transform(parent3.get_global_transform() * (local as Transform3D))
		elif is_instance_valid(child2):
			if in_world:
				var size := Vector2.ONE if sized else child2.get_global_scale()
				if size.x * size.y != 0.0:
					child2.set_global_transform((local as Transform2D) * Transform2D(0.0, size, 0.0, Vector2.ZERO) if not sized else local)
			elif is_instance_valid(parent2):
				child2.set_global_transform(parent2.get_global_transform() * (local as Transform2D))


var _nested_local := {}  # scene source index to _ChildPose
var _part_local := {}    # slot to _ChildPose
var _part_order: Array = []
var _nested_order: Array = []
var _watched_set := {}   # script class names watched for changed fields
var _want_all_last := true
var _waits := false      # something in the build waits for the server to confirm what it hears
var _waits_shown := false   # ...a line of C# that is shown once
var _waits_said := -1    # ...or in the scripts that run, as the match was told: 1, 0, or -1 for nothing yet
## Each script's properties that hold an Object (another node, a PackedScene) or a list of PackedScenes, which the match's
## values don't go into as they are
var _object_props := {}
## The scripts' data classes (`class Slot:`), whose objects the match has as values
var _data := PurrData.new()
var _scene_root: Node
var _scene_shown: Node   # the scene the match's nodes were found in, which this machine's code may leave
var _level_nodes := {}   # what godot.json says of it: `nodes` and `components`
## The scenes simulated code changes to (godot.json's `levels`): how many, the one shown by
## its number in Godot.Levels (0: the main scene), and the entity of the match's copy shown ("" before the first), with
## the match it is of (`match` in `status`): another's entities are no copy of these
var _levels: Array = []
var _level := 0
var _level_key := ""
var _level_match := 0
var _saved_loaded := false   # a saved match was loaded, and isn't shown yet
## The match's scenes changed to by this machine's own code (get_tree().change_scene_to_file outside the match), each
## said once
var _hand_changed := {}
var _scene_seen := 0     # the current scene's instance id, last frame
var _built_for := ""   # the main scene the game was built for (godot.json's `scene`)

const CORE_WANTED := ["GodotSource", "GodotScene", "Godot.ScenePart", "GodotPart", "Transform", "Owner", "Box3D.Body", "Box2D.Body", "GodotWheel", "Animator.Kept",
	"PlayerJoined", "PlayerLeft", "Spawned", "Destroyed", "Shown", "Hidden",
	"Box3D.Touched", "Box3D.Parted", "Box3D.JointBroke", "Box2D.Touched", "Box2D.Parted"]


func _find_nodes(folder: String, changing_level := false) -> void:
	var path := map_file(folder)
	var data: Variant = _initial_map
	_initial_map = {}
	if data.is_empty():
		if not FileAccess.file_exists(path):
			return
		data = JSON.parse_string(FileAccess.get_file_as_string(path))
		if typeof(data) != TYPE_DICTIONARY:
			push_error("Purr: can't read %s. Build the game again (Project > Tools > Cheetah: Build)." % path)
			return
		_read_menu_paths(data)
	var scene := get_tree().current_scene if get_tree().current_scene else get_parent()
	var built: String = data.get("scene", "")
	_built_for = built
	var was: String = _levels[_level].get("path", "") if _level < _levels.size() else ""
	_levels = data.get("levels", [])
	if was != "" and not changing_level:   # another build, whose levels can have other numbers: the one shown is still shown
		for i in _levels.size():
			if _levels[i].get("path", "") == was:
				_level = i
				break
	if _level >= _levels.size():
		_level = 0
	if not _levels.is_empty():
		# A level of the match is shown: its nodes, as the main scene's are listed
		var shown: Dictionary = _levels[_level]
		built = shown.get("path", built)
		data["nodes"] = shown.get("nodes", [])
		data["components"] = shown.get("components", [])
	if scene and built != "" and scene.scene_file_path != "" and scene.scene_file_path != built:
		push_warning("Purr: the game was built for the main scene %s, but this is %s. Run the main scene, or make this one the main scene and build again." % [built, scene.scene_file_path])
		return
	_scene_root = scene
	_scene_shown = scene
	_level_nodes = data
	var old_classes := _classes
	var old_parents := _parents
	var old_components := _node_components
	_nodes.clear()
	_classes = []
	_parents = []
	_index.clear()
	_scenes.clear()
	_node_components = {}
	_views_meta.clear()
	_views_script = null
	_views_alone.clear()
	for ev in data.get("events", []):
		_hear_also(ev)
	for space: String in SharedEvents.made():
		_shared_spaces[space] = SharedEvents.made()[space]
		_wants_shared(_shared_spaces[space])
	_index_level(scene, data)
	if changing_level:
		_index_survivors(old_classes, old_parents, old_components)
	_finds_scenes = data.get("finds", false)
	for s in data.get("scenes", []):
		_scenes.append({
			"path": s.path,
			"class": s["class"],
			"packed": null if s.get("found", false) else _load_scene(s.path),
			"of": s.get("of", []),
			"late": s.get("scripts", []) if s.get("found", false) else null,
			"parts": s.get("parts", []),
			"components": s.get("components", []),
		})
	_system_views.clear()
	_frame_views.clear()
	_system_signals.clear()
	for plan in data.get("system_views", []):
		var script := load(plan.path) as GDScript
		if script == null or not script.can_instantiate():
			push_error("Purr: fix the script errors in %s to run %s." % [plan.path, plan.fn])
			continue
		plan.callable = Callable(script, plan.fn)
		if (plan.signal.begins_with("Changed<") or plan.has("space")) and not _extra_events.has(plan.signal):
			_extra_events.append(plan.signal)
		if plan.get("space", "") != "":
			_space_signals(plan.space)
		if plan.world and plan.types.is_empty():
			if not _system_signals.has(plan.signal):
				_system_signals[plan.signal] = {}
			if not _system_signals[plan.signal].has(-1):
				_system_signals[plan.signal][-1] = []
			_system_signals[plan.signal][-1].append([plan.callable, plan.verified, plan.count])
		else:
			_system_views.append(plan)
	_load_views(data.get("views", {}))
	_here = data.get("here", {})
	_here_of.clear()
	_waits = _any_verified(data.get("system_views", [])) or _any_verified(data.get("views", {}).values()) \
		or _here.values().any(_any_verified)
	for s in _slot_node.size():   # (those a newer build finds shown)
		if _slot_node[s] != null and is_instance_valid(_slot_node[s]):
			_hear_here(s)
	_data.write = _write_field
	_data.key = _convert_val
	_data.component = _component_of
	_data.resource = _resource_of
	_data.read(data.get("data", {}))
	for event: String in _shared_heard:
		if not _system_signals.has(event):
			_system_signals[event] = {}
	for sig: String in _data.signals():   # the extension emits every signal but those named here itself, and its values are the match's
		if not _system_signals.has(sig):
			_system_signals[sig] = {}
	_of_csharp = data.get("host", "") == "godot-csharp"
	_turns = data.get("turns", false)
	_removed = PackedStringArray(data.get("removed", []))
	_pixels = float(data.get("pixels", 0))
	_load_screen(data.get("screen", {}))
	_tiles.next_build(data)
	_resources.next_build(data.get("rows", {}))
	_looks.next_build(data.get("looks", {}))
	_lose_csharp_types()   # (which has the last build's Resources)
	_load_actions(data.get("actions", {}))
	_collect_watched_classes()


## What `#@... @local` has this machine run, by a script's path (godot.json's `here`): {fn, on, of, verified} for a signal,
## {fn, field, verified} for a field's change and {fn, command} for this machine's console
var _here := {}
var _here_of := {}       # a script: those of it and of the scripts it extends
var _heard_here := false # whether any node had some, which a build that takes them out takes from it


static func _any_verified(said: Array) -> bool:
	return said.any(func(one: Dictionary) -> bool: return one.get("verified", false))


# Has the match keep what waits for confirmation here for a machine that falls far behind, where anything does
func _say_waits() -> void:
	var waits := int(_waits or _waits_shown or get_tree().has_meta(Simulated._World.WAITS))
	if waits != _waits_said:
		_waits_said = waits
		simulation.hears_verified(waits == 1)


func _here_in(script: Script) -> Array:
	if not _here_of.has(script):
		var its := []
		var at := script
		while at != null:
			for one: Dictionary in _here.get(at.resource_path, []):
				if not one in its:   # (above a function of its parent's and above its own of that name)
					its.append(one)
			at = at.get_base_script()
		_here_of[script] = its
	return _here_of[script]


# Has the functions of a slot's node and its components heard here, as `Simulated.local` and `verified` in `_ready` would
func _hear_here(s: int) -> void:
	if _here.is_empty() and not _heard_here:
		return
	for node in [_slot_node[s]] + (_slot_comp_nodes[s] if _slot_comp_nodes[s] != null else []):
		if not is_instance_valid(node) or not node.get_script() is GDScript:
			continue
		for one: Array in node.get_meta(&"_purr_here", []):   # what it had before, or in an older build
			_stop_here(one)
		var made := []   # [a signal, what is connected to it, whether it's the whole match's], [a field, the function, whether
		# the server confirms it first] or [null, a command]
		for one: Dictionary in _here_in(node.get_script()):
			var fn := Callable(node, one.fn)
			if one.has("command"):
				Simulated.command(fn).dev().local()
				made.append([null, fn])
			elif one.has("field"):
				Simulated._register_changed(one.field, fn, one.verified)
				made.append([one.field, fn, one.verified])
			else:
				var sig := _signal_here(_slot_node[s], node, one)
				if sig.is_null():
					push_error("Purr: %s has no signal `%s`, which runs `%s`. Build the game again." % [node.name, one.on, one.fn])
				else:
					made.append(Simulated._hear(sig, fn, one.verified) + [one.of != ""])
		if not made.is_empty():
			_heard_here = true
			node.set_meta(&"_purr_here", made)
		elif node.has_meta(&"_purr_here"):
			node.remove_meta(&"_purr_here")


# The signal an attribute names: the node's own (its body's, for a component without it), the whole match's or an events
# autoload's
func _signal_here(body: Node, node: Node, one: Dictionary) -> Signal:
	if one.has("agent"):   # ...or its PurrNavigationAgent3D's
		var agent := _agent_of(body)
		return Signal(agent, one.on) if agent != null else Signal()
	if one.has("space"):   # ...or each of a .purr file's events
		return Signal(_space_signals(one.space), one.on)
	match one.of:
		"":
			var on := node if node.has_signal(one.on) else body
			return Signal(on, one.on) if on.has_signal(one.on) else Signal()
		"Simulated":
			return Simulated.player_joined if one.on == "player_joined" else Simulated.player_left
		"Chunks":
			return Chunks.loading if one.on == "loading" else Chunks.unloading
	var events := get_node_or_null("/root/" + one.of)
	return Signal(events, one.on) if events != null and events.has_signal(one.on) else Signal()


func _stop_here(one: Array) -> void:
	if one[0] is Signal:
		if not one[0].is_null() and one[0].is_connected(one[1]):
			one[0].disconnect(one[1])
	elif one[0] is String:
		var node: Object = one[1].get_object()
		node.set_meta(&"_purr_changed", node.get_meta(&"_purr_changed", []).filter(func(h: Dictionary) -> bool:
			return h.field != one[0] or h.fn != one[1] or h.verified != one[2]))
	else:
		Simulated._forget_command(one[1])


# A node that left the match hears nothing more of the whole match, nor this machine's console. Its own signals it still
# hears: `destroyed`, and what the server confirms of it later
func _hush_here(node: Variant) -> void:
	if not is_instance_valid(node) or not node.has_meta(&"_purr_here"):
		return
	var kept := []
	for one: Array in node.get_meta(&"_purr_here"):
		if one[0] == null or one[0] is Signal and one[2]:
			_stop_here(one)
		else:
			kept.append(one)
	node.set_meta(&"_purr_here", kept)


# Surviving slots get no spawn row. Rebase their authored indices onto the new
# table, keeping the destination's source lookup separate even on a reload.
func _index_survivors(old_classes: Array[String], old_parents: Array[int], old_components: Dictionary) -> void:
	var moved := {}
	for s in _slot_node.size():
		var at := _slot_source_at[s]
		if at < 0 or not is_instance_valid(_slot_node[s]):
			continue
		moved[at] = _nodes.size()
		_slot_source_at[s] = _nodes.size()
		if old_components.has(at):
			_node_components[_nodes.size()] = old_components[at]
		_nodes.append(_slot_node[s])
		_classes.append(old_classes[at])
		_parents.append(-1)
	for at in moved:
		_parents[moved[at]] = moved.get(old_parents[at], -1)


func _index_level(scene: Node, data: Dictionary, top := "") -> void:
	var entries: Array = data.get("nodes", [])
	var offset := _nodes.size()
	var remap := {}
	for i in entries.size():
		var n: Dictionary = entries[i]
		if top != "" and n.path != top and not n.path.begins_with(top + "/"):
			continue
		if top != "":
			remap[i] = _nodes.size()
		_index[int(n.get("id", _nodes.size()))] = _nodes.size()
		var node := scene.get_node_or_null(NodePath(n.path)) if scene else null
		_keep_scale(node, n)
		if node == null:
			push_warning("Purr: this scene has no simulated node at %s. Build the game again after changing the scene." % n.path)
		elif node is RigidBody3D or node is RigidBody2D:
			# The match moves it, not Godot's physics (a SimulatedRigidBody3D does this itself; one with no script doesn't)
			_freeze(node)
		if node != null:
			_stop_local_animators(node)
		_nodes.append(node)
		_classes.append(n["class"])
		var up := int(n.get("parent", -1))
		_parents.append(up if top == "" else remap.get(up, -1))
	for c in data.get("components", []):
		if typeof(c) != TYPE_DICTIONARY:
			continue
		var owner_id := int(c.get("owner_id", -1))
		if _index.get(owner_id, -1) < offset:
			continue
		var owner_idx: int = _index[owner_id]
		var cpath: String = str(c.get("path", ""))
		var ccls: String = str(c.get("class", ""))
		var cnode: Node = scene.get_node_or_null(NodePath(cpath)) if scene and cpath != "" else null
		if cnode == null:
			push_warning("Purr: this scene has no simulated component at %s. Build the game again after changing the scene." % cpath)
			continue
		if not _node_components.has(owner_idx):
			_node_components[owner_idx] = []
		(_node_components[owner_idx] as Array).append({"node": cnode, "class": ccls})


# A join snapshot can contain authored nodes from a level this machine never showed. Only the kept
# branch enters the tree: from the node, or from the one above it that comes too (`came`: the source ids of its copy of the
# level in this step). One taken from what it lay on, by a node that was kept, comes without that.
# Resolve it by its baked source id, even if the current level has the same path: that level's own nodes stay the ones
# `_index` finds. Gives where in `_nodes` the branch's are, by source id.
func _restore_kept(source: int, came: Dictionary) -> Dictionary:
	for level in _levels:
		var entries: Array = level.get("nodes", [])
		for entry in entries:
			if int(entry.get("id", -1)) != source:
				continue
			var up := int(entry.get("parent", -1))
			while up >= 0 and entries[up].path != "." and came.has(int(entries[up].get("id", -1))):
				entry = entries[up]
				up = int(entry.get("parent", -1))
			var top: String = entry.path
			if top == "." or top == "":
				return {}   # The level root is never a kept node (PGD0114).
			var packed := load(level.path) as PackedScene
			if packed == null:
				return {}
			var kept := {}
			var scene := packed.instantiate()
			var branch := scene.get_node_or_null(NodePath(top))
			if branch != null:
				var before := _index.duplicate()
				_index_level(scene, level, top)
				for id: int in _index:
					if _index[id] != before.get(id, -1):
						kept[id] = _index[id]
				for id: int in kept:
					if before.has(id) and _entry_of(_level_nodes.get("nodes", []), id) >= 0:
						_index[id] = before[id]
				_clear_scene_owner(branch, scene)
				_reparent_node(branch, get_tree().root)
			scene.free()
			return kept
	return {}


# An off-tree scene keeps ownership through remove_child. Preserve owners inside the kept branch.
static func _clear_scene_owner(node: Node, scene: Node) -> void:
	if node.owner == scene:
		node.owner = null
	for child in node.get_children():
		_clear_scene_owner(child, scene)


# The node's PurrNavigationAgent3D, GDScript's or C#'s: null for none
static func _agent_of(node: Node) -> Node:
	for child in node.get_children():
		var script := child.get_script() as Script
		if script != null and (script.resource_path.ends_with("/purr_navigation_agent_3d.gd") or script.resource_path.ends_with("/PurrNavigationAgent3D.cs")):
			return child
	return null


# Resolve a static view once when the slot is filled. Bound arguments follow the event's own.
func _bind_system_views(slot: int, node: Node, cls: String) -> void:
	var chain := _chain_of(node, cls)
	var components = _slot_components[slot]
	for plan in _system_views:
		if plan.filter != "" and plan.filter not in chain and (components == null or not components.has(plan.filter)):
			continue
		var args := []
		for type in plan.types:
			if type in chain:
				args.append(node)
			elif components != null and components.has(type):
				args.append(components[type])
			elif type == "PurrAnimator":
				for child in node.get_children():
					if child is PurrAnimator:
						args.append(child)
						break
			elif type == "PurrNavigationAgent3D":
				var agent := _agent_of(node)
				if agent != null:
					args.append(agent)
		if args.size() != plan.types.size():
			continue
		var fn: Callable = plan.callable.bindv(args)
		if plan.signal == "":
			if not _frame_views.has(slot):
				_frame_views[slot] = []
			_frame_views[slot].append([fn, plan.delta])
		else:
			if not _system_signals.has(plan.signal):
				_system_signals[plan.signal] = {}
			var key = slot if plan.world else node
			if not _system_signals[plan.signal].has(key):
				_system_signals[plan.signal][key] = []
			_system_signals[plan.signal][key].append([fn, plan.verified, plan.count])


func _load_views(views: Dictionary) -> void:
	_views_meta = views
	_views_script = null if views.is_empty() else _compiled(views_source(views), "views.gd")
	_views_alone.clear()
	if _views_script != null:
		return
	# One that doesn't compile shows nothing, and all the others do
	for ename in views:
		var alone := _compiled(views_source({ename: views[ename]}), "views.gd")
		if alone != null:
			_views_alone[ename] = alone
		else:
			push_error("Purr: the `Simulated.view` at %s can't be compiled, so it shows nothing. Move its code to a function whose name starts with `_`, and call that in it." % views[ename].get("at", ename))


# A script the build wrote, null if it doesn't compile. It's the addon's `file`: a project can have GDScript's warnings as errors,
# and leaves an addon's out
static func _compiled(source: String, file: String) -> GDScript:
	var gd := GDScript.new()
	gd.take_over_path("res://addons/purr/runtime/" + file)
	gd.source_code = source
	return gd if gd.reload() == OK else null


## The script the views of a game are compiled in, a function for each
static func views_source(views: Dictionary) -> String:
	var src := PackedStringArray(["extends Object"])
	var scripts := {}   # those without a `class_name`, by what the views call them
	for ename in views:
		scripts.merge(views[ename].get("scripts", {}))
	for id: String in scripts:
		src.append("const %s := preload(\"%s\")" % [id, scripts[id]])
	for ename in views:
		var info: Dictionary = views[ename]
		var fn_name: String = info.get("fn", "")
		var body: String = info.get("body", "pass")
		if fn_name == "":
			continue
		var types: Dictionary = info.get("types", {})
		var sig := PackedStringArray()
		for p: String in ["_self"] + info.get("params", []):
			sig.append("%s: %s" % [p, types[p]] if types.has(p) else p)
		src.append("static func %s(%s) -> void:" % [fn_name, ", ".join(sig)])
		for line in body.split("\n"):
			src.append("\t" + line)
	return "\n".join(src) + "\n"


func _load_screen(screen: Dictionary) -> void:
	_screen_script = null
	_screen_singleton = ""
	if screen.is_empty():
		return
	var gd := _compiled(str(screen.get("source", "")), "screen.gd")
	if gd == null:
		push_error("Purr: can't compile the camera's sampler in godot.json. Build the game again.")
		return
	_screen_script = gd
	_screen_singleton = str(screen.get("singleton", ""))
	_screen_numbers.resize(int(screen.get("numbers", 0)))


func _load_actions(actions: Dictionary) -> void:
	_action_reads = []
	_action_singleton = str(actions.get("singleton", ""))
	_actions_kept = false
	var numbers := 0
	for read: Array in actions.get("reads", []):
		var asks: int = _Asks[str(read[0]).to_upper()]
		var many: int = {_Asks.AXIS: 2, _Asks.VECTOR: 4}.get(asks, 1)
		var names := read.slice(1, 1 + many).map(func(name: String) -> StringName: return StringName(name))
		_action_reads.append([asks, numbers, names, read[1 + many] if read.size() > 1 + many else (-1.0 if asks == _Asks.VECTOR else false)])
		numbers += 2 if asks == _Asks.VECTOR else 1
	_action_numbers.resize(numbers)
	_action_numbers.fill(0.0)


# Each frame, on every machine with a player: the actions the match's code reads, as Godot's Input has them here, whatever
# keys this machine gives them and whoever presses them (`Input.action_press`). `closed`: the developer console has the
# keys. Whether one was let go and pressed again within the frame, which the match is told of in turn
func _sample_actions(closed: bool) -> bool:
	var again := false
	for read: Array in _action_reads:
		var at: int = read[1]
		var names: Array = read[2]
		if closed or not _has_actions(names):
			_action_numbers[at] = 0.0
			if read[0] == _Asks.VECTOR:
				_action_numbers[at + 1] = 0.0
			continue
		var name: StringName = names[0]
		match read[0]:
			_Asks.HELD:   # one pressed and let go within the frame was held in it
				var held := Input.is_action_pressed(name, read[3])
				again = again or held and Input.is_action_just_released(name, read[3])
				if held or Input.is_action_just_pressed(name, read[3]):
					_action_numbers[at] = 1.0
				elif not _actions_kept:
					_action_numbers[at] = 0.0
			_Asks.PRESSED, _Asks.RELEASED:
				var happened := Input.is_action_just_pressed(name, read[3]) if read[0] == _Asks.PRESSED else Input.is_action_just_released(name, read[3])
				_action_numbers[at] = (_action_numbers[at] if _actions_kept else 0.0) + float(happened)
			_Asks.STRENGTH:
				_action_numbers[at] = Input.get_action_strength(name, read[3])
			_Asks.RAW:
				_action_numbers[at] = Input.get_action_raw_strength(name, read[3])
			_Asks.AXIS:
				_action_numbers[at] = Input.get_axis(name, names[1])
			_Asks.VECTOR:
				var way := Input.get_vector(name, names[1], names[2], names[3], read[3])
				_action_numbers[at] = way.x
				_action_numbers[at + 1] = way.y
	return again


func _has_actions(names: Array) -> bool:
	var all := true
	for name: StringName in names:
		if InputMap.has_action(name):
			_actions_missing.erase(name)
			continue
		all = false
		if not _actions_missing.has(name):
			_actions_missing[name] = true
			push_error("Purr: simulated code reads the action \"%s\", which the Input Map doesn't have now, so nobody can press it here. Add it with `InputMap.add_action(\"%s\")` or in Project Settings > Input Map." % [name, name])
	return all


func _give_actions(closed: bool) -> void:
	if _sample_actions(closed):   # held before this frame and after it, and let go in between
		var let_go := _action_numbers.duplicate()
		for read: Array in _action_reads:
			if read[0] == _Asks.HELD and Input.is_action_just_released(read[2][0], read[3]):
				let_go[read[1]] = 0.0
			elif read[0] in [_Asks.PRESSED, _Asks.RELEASED]:
				let_go[read[1]] = 0.0   # (told once, below)
		simulation.local_singleton(_action_singleton, let_go)
	simulation.local_singleton(_action_singleton, _action_numbers)
	_actions_kept = false


# Each frame before the match's: this machine's current Camera3D, which every input carries, as
# the platform wants one said on every engine: metres, and the degrees its turn has in YXZ order as one looking along its
# +z (Godot's looks along its -z: its basis times half a turn about its own y); the vertical field of view and half the
# orthogonal view's height, converted where the camera keeps its width. With no current camera the last one's is kept.
# A 2D match has its canvas's view instead
func _sample_camera(viewport: Viewport, size: Vector2) -> void:
	if schema != _camera_schema:
		_camera_schema = schema
		_camera_sent = schema != null and schema.type_named("PurrCameraNow") >= 0
	if not _camera_sent:
		return
	if _pixels > 0.0:
		_sample_canvas(viewport, size)
		return
	var cam := viewport.get_camera_3d()
	if cam == null:
		return
	var p := cam.global_position
	var turned := (cam.global_transform.basis.orthonormalized() * _HALF_TURN).get_euler(EULER_ORDER_YXZ)
	var aspect := size.x / size.y if size.y > 0.0 else 1.0
	var fov := cam.fov
	var height := cam.size * 0.5
	if cam.keep_aspect == Camera3D.KEEP_WIDTH and aspect > 0.0:
		fov = rad_to_deg(2.0 * atan(tan(deg_to_rad(fov) * 0.5) / aspect))
		height = height / aspect
	simulation.player_camera(p.x, p.y, p.z, rad_to_deg(turned.x), rad_to_deg(turned.y), rad_to_deg(turned.z), fov, aspect,
			cam.near, cam.far, height, cam.projection == Camera3D.PROJECTION_ORTHOGONAL)


## How many pixels a metre of the match is, 0 for one in 3D (godot.json's `pixels`)
var _pixels := 0.0

# A 2D match's camera is its canvas, wherever a Camera2D or the game's own code has put it: an orthogonal view from ten
# metres in front of the game along +z, whose up is the screen's (y goes down, so one that isn't turned is half a turn round)
func _sample_canvas(viewport: Viewport, size: Vector2) -> void:
	var seen := viewport.get_canvas_transform().affine_inverse()
	var middle := seen * (size * 0.5) / _pixels
	var up := seen.basis_xform(Vector2(0.0, size.y * -0.5)) / _pixels
	var right := seen.basis_xform(Vector2(size.x * 0.5, 0.0)) / _pixels
	if up.is_zero_approx():
		return
	simulation.player_camera(middle.x, middle.y, -10.0, 0.0, 0.0, rad_to_deg(atan2(-up.x, up.y)), 0.0, right.length() / up.length(),
			0.0, 20.0, up.length(), true)


# Half a turn about y: a camera looking along its -z as one looking along its +z, up still its +y
const _HALF_TURN := Basis(Vector3(-1.0, 0.0, 0.0), Vector3(0.0, 1.0, 0.0), Vector3(0.0, 0.0, -1.0))


# Each frame before the match's, on every machine with a player: what the code asks of this machine's camera and
# screen, as Godot works it out with the pointer the match is handed, into the game's local singleton, which the
# player's input copies. A scene with no current camera sends zeros, said once a run
func _sample_screen(viewport: Viewport, mouse: Vector2) -> void:
	var missing: int = _screen_script.sample(viewport, mouse, _screen_numbers)
	if missing != 0 and (_screen_said & missing) == 0:
		_screen_said |= missing
		push_warning("Purr: the simulation's code asks the %s camera (`get_viewport().get_camera_%s()`), and the scene has no current Camera%s, so what it asks is zero until there is one. Make the camera that shows the player's view current." % ["3D" if missing == 1 else "2D", "3d" if missing == 1 else "2d", "3D" if missing == 1 else "2D"])
	if simulation.has_method("local_singleton"):
		simulation.local_singleton(_screen_singleton, _screen_numbers)


func _collect_watched_classes() -> void:
	_component_fields.clear()
	_watched_set.clear()
	_watched_set["Godot.ProcessMode"] = true   # each node's `process_mode`, in a game that disables any
	for i in _nodes.size():
		var node = _nodes[i]
		var cls := _classes[i]
		if node != null and is_instance_valid(node):
			for c: String in _chain_of(node, cls):
				if c != "":
					_watched_set[c] = true
		elif cls != "":
			_watched_set[cls] = true
	for entries in _node_components.values():
		for entry in entries:
			var cnode = entry.get("node")
			var ccls: String = str(entry.get("class", ""))
			if cnode != null and is_instance_valid(cnode):
				for c: String in _chain_of(cnode as Node, ccls):
					if c != "" and c != "SimulatedComponent":
						_watched_set[c] = true
			elif ccls != "":
				_watched_set[ccls] = true
	for s in _scenes:
		var cls: String = s.get("class", "")
		if cls != "":
			_watched_set[cls] = true
		for pt in s.get("parts", []):
			var pcls: String = pt.get("class", "")
			if pcls != "":
				_watched_set[pcls] = true
		for comp in s.get("components", []):
			if typeof(comp) == TYPE_DICTIONARY:
				var ccls: String = str(comp.get("class", ""))
				if ccls != "":
					_watched_set[ccls] = true
		if s.get("late") != null:   # not loaded yet
			for path: String in s.late:
				_add_script_chain(load(path) as Script)
		var packed: PackedScene = s.get("packed")
		if packed != null:
			var st := packed.get_state()
			for ni in st.get_node_count():
				for pi in st.get_node_property_count(ni):
					if st.get_node_property_name(ni, pi) == &"script":
						var sc = st.get_node_property_value(ni, pi)
						if sc is Script:
							_add_script_chain(sc as Script)


func _load_scene(path: String) -> PackedScene:
	var packed := load(path) as PackedScene if ResourceLoader.exists(path) else null
	if packed == null:
		push_error("Purr: can't load %s. Build the game again after moving or renaming a scene." % path)
	return packed


# The project's Resource that the match has as row `number` of `type`, for C#'s views
func _resource_of(type: String, number: int) -> Resource:
	return _resources.shown(type, number)


# What Simulated.scenes, and C#'s Match.Scenes, give this machine's code. `cls` is the class's name in the match
func _scenes_of(cls: String) -> Array[PackedScene]:
	var out: Array[PackedScene] = []
	if not _finds_scenes:
		push_error("Simulated.scenes (Match.Scenes in C#): the build looks for the project's scenes only where simulated code calls it or loads a scene by a path worked out as the game runs. Call it in simulated code too.")
		return out
	var its := range(_scenes.size()).filter(func(i: int) -> bool: return cls in _scenes[i].get("of", []))
	its.sort_custom(func(a: int, b: int) -> bool: return _scenes[a].path < _scenes[b].path)
	for i: int in its:
		var packed := _packed(i)
		if packed != null:
			out.append(packed)
	return out


# A scene code makes. One that it names only by a path worked out as the game runs is loaded the first time it's asked for
func _packed(scene_id: int) -> PackedScene:
	var s: Dictionary = _scenes[scene_id]
	if s.get("late") != null:
		s.late = null
		s.packed = _load_scene(s.path)
	return s.packed


func _add_script_chain(script: Script) -> void:
	var s := script
	while s != null:
		var cname := PurrSchema.class_of(s)
		if cname != "":
			_watched_set[cname] = true
			_class_scripts[cname] = s
		s = s.get_base_script()


# `everyone`: C#'s PurrEvents hears it, sent to a node as well
func want_event(event_name: String, everyone := false) -> void:
	if event_name == "":
		return
	_csharp_match = _csharp_match or everyone
	_hear_also(event_name)
	_sync_view_want()


var _csharp_match := false


const SharedEvents = preload("res://addons/purr/runtime/shared_events.gd")
var _shared_signals := {}   # a script: the events of .purr files it has signals for, by their names in the match
var _shared_heard := {}     # those that some script hears, which the extension leaves to _raise_step (_system_signals has them)
var _shared_spaces := {}    # a namespace of theirs that some script hears the match's events of: the object with its signals


# The .purr events an object has a signal for, a component's node or a namespace's events: {"Duel.Hit": "hit"}
func _shared_on(on: Object) -> Dictionary:
	var script := on.get_script() as Script
	if not _shared_signals.has(script):
		var its := {}
		var at := script
		while at != null and its.is_empty():
			its = at.get_script_constant_map().get("_PURR_EVENTS", {})
			at = at.get_base_script()
		_shared_signals[script] = its
	return _shared_signals[script]


# Has the match say the .purr events an object has signals for. Whether one is new
func _wants_shared(on: Object) -> bool:
	var new := false
	for event: String in _shared_on(on):
		if not _shared_heard.has(event):
			_shared_heard[event] = true
			new = true
		if not _system_signals.has(event):
			_system_signals[event] = {}
		if not _extra_events.has(event):
			_extra_events.append(event)
	return new


# The object with the signals of a namespace's events, which `Duel.hit` gives
func _space_signals(space: String) -> Object:
	var at := load("res://%s.purr.gd" % space.get_slice(".", 0)) as Script
	for part in space.split(".").slice(1):
		at = at.get_script_constant_map()[part]
	var on := SharedEvents.of(space, at.get_script_constant_map()["_PurrEvents"])
	_shared_spaces[space] = on
	_wants_shared(on)
	return on


func _hear_shared(space: String, on: Object) -> void:
	_shared_spaces[space] = on
	if _wants_shared(on):
		_sync_view_want()


# An event of a .purr file, on the signal that its namespace has for every one of the match: `Duel.hit`
func _emit_shared(ename: String, fields: Dictionary, predicted: bool, verified: bool) -> void:
	var all: Object = _shared_spaces.get(ename.substr(0, maxi(ename.rfind("."), 0)))
	if all != null and _shared_on(all).has(ename):
		var sig: String = _shared_on(all)[ename]
		var args := _signal_args(all, sig, fields, ename)
		_emit_on(all, sig, args, predicted, verified)
		if _system_signals.has(ename):
			_hear_systems(ename, null, args, predicted, verified)


# ...and on the .purr components' nodes of the one it's sent to
func _emit_shared_to(node: Node, comps: Array, ename: String, fields: Dictionary, predicted: bool, verified: bool) -> void:
	var args: Variant = null
	for on: Variant in comps:
		if on == null or not is_instance_valid(on) or not _shared_on(on).has(ename):
			continue
		var sig: String = _shared_on(on)[ename]
		if args == null:
			args = _signal_args(on, sig, fields, ename)
		_emit_on(on, sig, args, predicted, verified)
	if args != null and _system_signals.has(ename):
		_hear_systems(ename, node, args, predicted, verified)


# An event some class hears, by the match's own name for it: C# says Events.Hit2D by its type's
func _hear_also(event_name: String) -> void:
	var heard := event_name
	if event_name in [AGENT_SAFE, "PurrNet.Cheetah.Events+VelocityComputed"]:
		_csharp_safe = true
		return
	if event_name.begins_with("PurrNet.Cheetah.Events+"):
		for names: Dictionary in [CSHARP_CONTACTS, CSHARP_AGENT]:
			var its = names.find_key(event_name.trim_prefix("PurrNet.Cheetah.Events+"))
			heard = its if its != null else heard
	if not _extra_events.has(heard):
		_extra_events.append(heard)


## One component in the current blended frame. A read gets packed rows and their stride in bytes.
const ComponentRows = _ComponentRows
class _ComponentRows:
	var _runner: PurrRunner
	var _schema: PurrSchema
	var _id := -1
	var _stride := 0
	var _fields := {}
	var _layout := ""

	func _init(runner: PurrRunner, component: String) -> void:
		_runner = runner
		_schema = runner.schema
		if _schema == null:
			return
		_id = _schema.type_named(component)
		if _schema.type_at(_id).get("kind") != "component":
			_id = -1
			# A placement can have the same name as its component.
			for i in _schema.types.size():
				var t: Dictionary = _schema.types[i]
				if t.name == component and t.kind == "component":
					_id = i
					break
		if _id < 0:
			return
		var data := _schema.type_at(_id)
		_stride = int(data.size)
		var parts := PackedStringArray()
		for i in data.fields.size():
			var f: Dictionary = data.fields[i]
			_fields[f.name] = i
			parts.append("%s:%s@%d" % [f.name, f.type, int(f.offset)])
		parts.sort()
		_layout = "%d/" % _stride + ",".join(parts)

	func _current() -> bool:
		return _id >= 0 and is_instance_valid(_runner) and _runner.schema == _schema and _runner.simulation != null

	func _bytes() -> PackedByteArray:
		return _runner.simulation.component_bytes(_id, -1) if _current() else PackedByteArray()

	func read(visit: Callable) -> void:
		visit.call(_bytes(), _stride)

	## Replace the packed array's contents and return the number of rows.
	func copy_to(destination: Variant, field: String) -> int:
		if not _current():
			destination.clear()
			return 0
		if not _fields.has(field):
			push_error("Purr: choose a field of %s for copy_to. There is no '%s'." % [_schema.type_at(_id).name, field])
			return 0
		var i: int = _fields[field]
		var f: Dictionary = _schema.type_at(_id).fields[i]
		var sim := _runner.simulation
		var packed: Variant
		var width := 1
		match typeof(destination):
			TYPE_PACKED_BYTE_ARRAY:
				packed = sim.component_bytes(_id, i)
				width = int(f.size)
			TYPE_PACKED_FLOAT32_ARRAY when f.kind == "float":
				packed = sim.component_floats(_id, i)
				width = int(f.dim)
			TYPE_PACKED_INT32_ARRAY when f.kind == "int":
				packed = sim.component_int32s(_id, i)
				width = int(f.dim)
			TYPE_PACKED_VECTOR2_ARRAY when f.type == "float2":
				packed = sim.component_vec2s(_id, i)
			TYPE_PACKED_VECTOR3_ARRAY when f.type == "float3":
				packed = sim.component_vec3s(_id, i)
			_:
				push_error("Purr: pass a packed array matching %s (%s) or a PackedByteArray." % [field, f.type])
				return 0
		destination.clear()
		destination.append_array(packed)
		return int(packed.size() / width)


var _row_types := {}


func find_all(component: String) -> _ComponentRows:
	var rows: _ComponentRows = _row_types.get(component)
	if rows == null or rows._schema != schema:
		rows = _ComponentRows.new(self, component)
		_row_types[component] = rows
		if rows._id < 0 and schema != null:
			push_error("Purr: no component named '%s'. Use its name from the game schema." % component)
		elif not _want_all_last:
			_sync_view_want()
	return rows


# Every node of a simulated class in the match, in the tree's order (Simulated.find_all): what a walk of the whole tree
# finds, reached from the nodes the match has. Null while it gives and takes them, where only a walk is right.
func _nodes_of(type: GDScript) -> Variant:
	var scene := get_tree().current_scene
	if _binding or scene == null:
		return null
	if _found_in != scene:
		_lose_found()
		if not _shown_here or not simulation._found(_slot_node, _slot_comp_nodes, _leaving.values(), _found_tops(), _found_all):
			_found_all.clear()
			for top: Node in _found_tops():
				_find_alive(top)
		_found_in = scene
		_watch_tree()
	var found = _found_of.get(type)
	if found == null:
		if _shown_here:
			found = simulation._of_class(_found_all, type)
		else:
			found = _found_all.filter(func(node: Node) -> bool: return Simulated._is_a(node.get_script(), type))
		_found_of[type] = found
	return found.duplicate()


# The same for C#'s Match.FindAll, which has the nodes by slot and is told their order (PurrGodotBridge.Found.cs). False
# where it has to walk the tree.
func _find_csharp() -> bool:
	if _binding or not _shown_here or not _csharp_batch or get_tree().current_scene == null:
		return false
	var slots: PackedInt32Array = simulation._found_slots(_slot_node, _slot_comp_nodes, _found_tops())
	if slots.size() == 1:
		return false
	_csharp_globals.call(&"_PurrFound", slots)
	_csharp_found = true
	_watch_tree()
	return true


# The current scene, and what stands beside it: a node kept across scene changes (reparent(get_tree().root))
func _found_tops() -> Array:
	var scene := get_tree().current_scene
	var tops := [scene]
	for top in get_tree().root.get_children():
		if top != scene and (top.get(&"alive") != null or top.has_method(&"_PurrSetEntity")):
			tops.append(top)
	return tops


func _find_alive(node: Node) -> void:
	if node.get(&"alive"):
		_found_all.append(node)
	for child in node.get_children():
		_find_alive(child)


func _watch_tree() -> void:
	if not _tree_watched:
		_tree_watched = true
		get_tree().tree_changed.connect(_tree_changed, CONNECT_ONE_SHOT)


func _tree_changed() -> void:
	_tree_watched = false
	_lose_found()


func _lose_found() -> void:
	_found_in = null
	_found_all = []
	_found_of.clear()
	if _csharp_found:
		_csharp_found = false
		_csharp_globals.call(&"_PurrLoseFound")


# The number of C#'s struct or class in the game's schema, by which its reads ask `simulation` themselves
# (PurrGodotBridge.Shown.cs), and whether C# lays it out as the match does: [-1, 0] for one the match hasn't, and nothing
# before a match. Kept there until the match or its build is another (_lose_csharp_types).
func _csharp_type(qualified: String, simple: String, layout: String) -> PackedInt32Array:
	if schema == null or simulation == null or _csharp() == null:
		return PackedInt32Array()
	# A class the match keeps nothing of has no component. A struct it hasn't is find_all's error, once
	if layout == "class" and schema.type_named(qualified) < 0 and schema.type_named(simple) < 0:
		return PackedInt32Array([-1, 0])
	var rows := find_all(qualified if schema.type_named(qualified) >= 0 else simple)
	return PackedInt32Array([rows._id, 1 if rows._layout == layout else 0])


# ...and for the classes a C# object of the match's can be (PurrGodotBridge.Objects.cs)
func _csharp_families() -> Array:
	return schema.families() if schema != null else []


func _lose_csharp_types() -> void:
	if _csharp_globals != null:
		_csharp_globals.call(&"_PurrLoseTypes")


func _component_bytes(qualified: String, simple: String, layout: String) -> PackedByteArray:
	if schema == null:
		return PackedByteArray()
	var rows := find_all(qualified if schema.type_named(qualified) >= 0 else simple)
	if rows._layout != layout:
		push_error("Purr: %s has a different layout in the match (%s) and in C# (%s). Rebuild or use matching numeric fields." % [qualified, rows._layout, layout])
		return PackedByteArray()
	return rows._bytes()


func _sync_view_want() -> void:
	if simulation == null or not simulation.is_running():
		return
	var want_all := (_nodes.is_empty() and _scenes.is_empty()) or frame_shown.get_connections().size() > 0
	_want_all_last = want_all
	var wanted := PackedStringArray(CORE_WANTED)
	var wanted_seen := {}
	for wname: String in CORE_WANTED:
		wanted_seen[wname] = true
	for component: String in _row_types:
		if not wanted_seen.has(component):
			wanted_seen[component] = true
			wanted.append(component)
	for vname: String in _views_meta:
		if not wanted_seen.has(vname):
			wanted_seen[vname] = true
			wanted.append(vname)
	for ename in _extra_events:
		var es := str(ename)
		if es != "" and not wanted_seen.has(es):
			wanted_seen[es] = true
			wanted.append(es)
	_waits_said = -1
	_waits_shown = false
	if schema != null:
		for t in schema.types:
			var tname: String = t.get("name", "")
			_waits_shown = _waits_shown or tname.begins_with("PurrShownVerified_")
			if (tname in ["Animator.Animated", "Navigation.Follower", _tiles.TYPE] or AGENT_SIGNALS.has(tname) or tname.begins_with(VIEWS) or tname.begins_with("PurrShown_") or tname.begins_with("PurrShownVerified_") or tname.begins_with("Changed<")) and not wanted_seen.has(tname):
				wanted_seen[tname] = true
				wanted.append(tname)
			else:
				for ename in _extra_events:
					var es := str(ename)
					if es != "" and (tname == es or tname.ends_with("." + es)) and not wanted_seen.has(tname):
						wanted_seen[tname] = true
						wanted.append(tname)
	var watched := PackedStringArray()
	for c: String in _watched_set:
		watched.append(c)
	simulation._watch_removed(_removed)
	simulation.configure_view(wanted, watched, want_all)
	_packed_fields = false
	_sync_own_fields()
	_sync_field_format()


var _component_fields := {}   # the class of a .purr component: its script's variables, null for any other class


# Whether a .purr component's node is without the field: one GDScript can't have, or whose name is the node's own
# (`name`), which the match's value isn't
func _lacks(cls: StringName, field: StringName) -> bool:
	if not _component_fields.has(cls):
		var script = _class_scripts.get(String(cls))
		var fields = null
		if script is GDScript and PurrSchema.node_component(script.resource_path) != "":
			fields = {}
			for p in script.get_script_property_list():
				fields[StringName(p.name)] = true
		_component_fields[cls] = fields
	return _component_fields[cls] != null and not _component_fields[cls].has(field)


# The fields of GDScript's the extension writes: all but a variable that holds an object, a list or a dictionary of them
# (a data class's), which the match's value isn't
func _sync_own_fields() -> void:
	if not _shown_here:
		return
	var names: Array = simulation._field_names()   # [class, field, ...]
	var own := PackedByteArray()
	own.resize(names.size() / 2)
	var any := false
	for i in own.size():
		var script = _class_scripts.get(names[i * 2])
		if script is GDScript and not _lacks(names[i * 2], names[i * 2 + 1]) and not _object_props_of(script).has(names[i * 2 + 1]) \
				and not _data.held_by(script).has(names[i * 2 + 1]):
			own[i] = 1
			any = true
	if any:
		simulation._own_fields(own)


# Change formats only at binding boundaries. The native extension always names fields on
# spawn and departure frames, so newly mixed scenes can immediately take the script path.
func _sync_field_format() -> void:
	var pack := _csharp_batch and not _cs_slots.is_empty() and _non_cs_slot.is_empty()
	if pack == _packed_fields or simulation == null or not simulation.has_method(&"_pack_fields"):
		return
	var names: Array = simulation.call(&"_pack_fields", pack)
	_packed_fields = pack
	if pack:
		_csharp_globals.call(&"_PurrBindFields", names)


func _ensure_slot(s: int) -> void:
	var need := s + 1
	if need <= _slot_node.size():
		return
	var old := _slot_node.size()
	_slot_node.resize(need)
	_slot_components.resize(need)
	_slot_comp_nodes.resize(need)
	_slot_key.resize(need)
	_slot_is_scene_node.resize(need)
	_slot_source_at.resize(need)
	_slot_scene_id.resize(need)
	_slot_part_node.resize(need)
	_slot_part_parent.resize(need)
	_slot_part_root.resize(need)
	_slot_scale3.resize(need)
	_slot_scale2.resize(need)
	_slot_has_entity.resize(need)
	_slot_is_3d.resize(need)
	_slot_is_2d.resize(need)
	_slot_home_parent.resize(need)
	_slot_sim_parent.resize(need)
	_slot_strayed.resize(need)
	_slot_on_bone.resize(need)
	_slot_under.resize(need)
	for i in range(old, need):
		_slot_source_at[i] = -1
		_slot_scene_id[i] = -1
		_slot_part_node[i] = -1
		_slot_part_root[i] = -1
		_slot_sim_parent[i] = -1
		_slot_strayed[i] = 0


func _bind_slot_components(s: int, comp_entries: Array, birth: int, lineage: int, owner_player: int, me: int) -> bool:
	var comp_map := {}
	var comp_nodes := []
	var seen_nodes := {}
	var need_sync := false
	for entry in comp_entries:
		var cnode_raw = entry.get("node")
		if cnode_raw == null or not is_instance_valid(cnode_raw):
			continue
		var cnode: Node = cnode_raw
		var ccls: String = str(entry.get("class", ""))
		var nid := cnode.get_instance_id()
		if not seen_nodes.has(nid):
			seen_nodes[nid] = true
			comp_nodes.append(cnode)
			_tell_component(cnode, birth, lineage, owner_player, me)
		for c: String in _chain_of(cnode, ccls):
			if c == "" or c == "SimulatedComponent":
				continue
			comp_map[StringName(c)] = cnode
			if not _watched_set.has(c):
				_watched_set[c] = true
				need_sync = true
		if _wants_shared(cnode):
			need_sync = true
	_slot_components[s] = comp_map if not comp_map.is_empty() else null
	_slot_comp_nodes[s] = comp_nodes if not comp_nodes.is_empty() else null
	return need_sync


func _tell_component(cnode: Node, birth: int, lineage: int, owner_player: int, me: int) -> void:
	if cnode.has_method(&"_PurrSetEntity"):   # a C# SimulatedComponent (csharp/Api/SimulatedComponent.cs)
		cnode.call(&"_PurrSetEntity", birth, lineage, true, owner_player, owner_player > 0 and owner_player == me)
	elif "entity" in cnode:
		cnode.entity = {"birth": birth, "lineage": lineage}
	if "alive" in cnode:
		cnode.alive = true
	if "owner_id" in cnode:
		cnode.owner_id = owner_player
	if "is_owner" in cnode:
		cnode.is_owner = owner_player > 0 and owner_player == me


# Its entity has none any more, or is gone
func _tell_component_gone(comp: Node) -> void:
	if comp.has_method(&"_PurrSetEntity"):
		comp.call(&"_PurrSetEntity", 0, 0, false, 0, false)
	if "alive" in comp:
		comp.alive = false
	if "owner_id" in comp:
		comp.owner_id = 0
	if "is_owner" in comp:
		comp.is_owner = false


# A SimulatedComponent simulated code removed (`queue_free()`) leaves the tree, as a freed one does, and is kept: a
# rollback, or the match's code, can give its entity one again, whose node goes back where it was
var _removed := PackedStringArray()   # the classes of those the match's code removes (godot.json's)
var _off := {}   # by slot: a removed one's class and [its node, what it was under, its place there, its owner]


func _take_off(s: int, cls: StringName) -> void:
	var comp = _slot_components[s].get(cls) if s < _slot_node.size() and _slot_components[s] != null else null
	if comp == null or not is_instance_valid(comp) or _chain_of(comp, "").front() != String(cls):
		return   # (a class its own extends, which goes with it)
	var node: Node = comp
	var up := node.get_parent()
	if not _off.has(s):
		_off[s] = {}
	_off[s][cls] = [node, up, node.get_index(), node.owner]
	_slot_comp_nodes[s] = _slot_comp_nodes[s].filter(func(other: Variant) -> bool: return other != comp)
	for c: String in _chain_of(node, ""):
		_slot_components[s].erase(StringName(c))
	_hush_here(node)
	_tell_component_gone(node)
	if up != null:
		up.remove_child(node)
	_rebind_components(s)


func _put_on(s: int, cls: StringName) -> void:
	if not _off.has(s) or not _off[s].has(cls):
		return
	var node: Node = _off[s][cls][0]
	if not _put_back(s, cls):
		return
	var ids := _slot_key[s].split(":")
	_tell_component(node, int(ids[0]), int(ids[1]), int(_owner_of.get(s, 0)), _last_me)
	if _slot_comp_nodes[s] == null:
		_slot_comp_nodes[s] = []
	_slot_comp_nodes[s].append(node)
	if _slot_components[s] == null:
		_slot_components[s] = {}
	for c: String in _chain_of(node, ""):
		if c != "SimulatedComponent":
			_slot_components[s][StringName(c)] = node
	_hear_here(s)
	_rebind_components(s)


# In the tree again, unless what it was under is gone, which it goes with
func _put_back(s: int, cls: StringName) -> bool:
	var kept: Array = _off[s][cls]
	_off[s].erase(cls)
	if _off[s].is_empty():
		_off.erase(s)
	if not is_instance_valid(kept[0]):
		return false
	var node: Node = kept[0]
	if not is_instance_valid(kept[1]) or kept[1].is_queued_for_deletion():
		node.queue_free()
		return false
	if node.get_parent() == null:
		kept[1].add_child(node)
		kept[1].move_child(node, mini(kept[2], kept[1].get_child_count() - 1))
		if is_instance_valid(kept[3]) and kept[3].is_ancestor_of(node):
			node.owner = kept[3]
	return true


# The slot's node goes, or is bound anew: with all it had
func _put_all_back(s: int) -> void:
	var classes: Array = _off.get(s, {}).keys()
	classes.reverse()   # each has the place it had without those that went before it
	for cls: StringName in classes:
		_put_back(s, cls)


func _rebind_components(s: int) -> void:
	var ids := _slot_key[s].split(":")
	_bind_script(s, _slot_node[s])
	_register_views(s, _slot_node[s], int(ids[0]), int(ids[1]))
	_sync_field_format()


# Whether a slot's node is where the bone it's on is, which the pose puts it at (_apply_animator_poses): not one the match has
# put under another since
func _goes_with_bone(s: int, node: Variant) -> bool:
	if _slot_strayed[s] != 0 or not is_instance_valid(node):
		return false
	return _posed(node) if node is Node3D else node is Node2D and node.has_meta(&"purr_on_bone")


# How the extension places the slot's node, told as it is bound and as it is moved in the tree: in the world, under the
# node it is authored beneath, or as the match's child of another slot's node.
func _bind_place(s: int) -> void:
	var node = _slot_node[s]
	_slot_on_bone[s] = 1 if _goes_with_bone(s, node) else 0
	if is_instance_valid(node) and node is CollisionObject3D and _on_bone(node):   # where the match has it: its BoneAttachment3D goes there later in the frame
		(node as Node3D).top_level = true
	if not _shown_here:
		return
	if node == null or not is_instance_valid(node) or _slot_on_bone[s] != 0:
		simulation._bind_node(s, 0, 0, 0, 0, 0, Vector3.INF)
		return
	var space := 3 if _slot_is_3d[s] != 0 else 2 if _slot_is_2d[s] != 0 else 0
	var part := _slot_part_node[s]
	var at := _slot_source_at[s]
	var up := _parents[at] if at >= 0 and at < _parents.size() else -1
	var how := 0
	var parent := 0
	if _slot_strayed[s] == 0 and (part >= 0 or up >= 0):
		how = 1
		var above = _slot_part_parent[s] if part >= 0 else _nodes[up] if up < _nodes.size() else null
		if above != null and is_instance_valid(above) and (above is Node3D if space == 3 else above is Node2D):
			parent = above.get_instance_id()
	elif _slot_sim_parent[s] >= 0:
		how = 2
		parent = _slot_sim_parent[s]
	if _slot_under[s] != 0:
		how |= 4
	var scale := Vector3.INF
	if _slot_scale3[s] != null:
		var full: Basis = _slot_scale3[s]
		scale = Vector3(full.x.x, full.y.y, full.z.z)
	elif _slot_scale2[s] != null:
		var flat: Vector2 = _slot_scale2[s]
		scale = Vector3(flat.x, flat.y, 1.0)
	# Parts precede scene children. Within each group, the bake puts parents first.
	simulation._bind_node(s, node.get_instance_id(), space, how, parent, part - 0x40000000 if part >= 0 else at, scale)


static func _on_bone(node: Node) -> bool:
	var up := node.get_parent()
	while up is Node3D and not up is Skeleton3D:
		if up is BoneAttachment3D:
			return true
		up = up.get_parent()
	return false


# Whether a node with no body is on a bone the match plays (PurrBuildAnimator.posed): its BoneAttachment3D, which goes with
# the pose the match shows, has it in place already. Not one under another of the match's nodes there, which it's placed under
static func _posed(node: Node3D) -> bool:
	if node is CollisionObject3D or node.top_level:
		return false
	var up: Node = node
	while up is Node3D and not up is BoneAttachment3D:
		up = up.get_parent()
		if up is Node3D and (up.has_meta(&"purr_placed") or up is CollisionObject3D or (up as Node3D).top_level or "entity" in up or up.has_method(&"_PurrSetEntity")):
			return false
	var attached := up as BoneAttachment3D
	if attached == null or attached.get_override_pose():
		return false
	var at: Node = attached.get_node_or_null(attached.get_external_skeleton()) if attached.get_use_external_skeleton() else attached.get_parent()
	while at is Node3D:
		for child in at.get_children():
			if child is PurrAnimator:
				return true
		at = at.get_parent()
	return false


# Whose GDScript the extension writes the slot's fields in: its node's, and each SimulatedComponent child's by class
func _bind_script(s: int, node: Node) -> void:
	if not _shown_here:
		return
	var components := []
	if _slot_components[s] != null:
		for c: StringName in _slot_components[s]:
			var child: Node = _slot_components[s][c]
			components.append(String(c))
			components.append(0 if child.has_method(&"_PurrSetField") else child.get_instance_id())
	# A collision shape's fields are its Shape's too, which _show_shape knows; a plain node's come with the C# nodes' (_register_views)
	var apart := node.has_method(&"_PurrSetField") or (_of_csharp and (_turns or _is_ground(node)) and node.get_script() == null) or node is CollisionShape3D or node is CollisionShape2D
	simulation._bind_script(s, 0 if apart else node.get_instance_id(), components)


# C# gets the slot and its component nodes once, then the complete field batch each frame.
# Keep the original per-node path for GDScript and for hosts without the C# helper.
func _register_views(s: int, node: Node, birth: int, lineage: int) -> void:
	var script := node.get_script() as Script
	# A collision shape code can reach has no script, and its `disabled` comes with the C# nodes' fields. So does the
	# `process_mode` of any node, where the match turns them, and what it has of an obstacle, a region and a link
	var has_cs := _is_cs_script(script) or (_of_csharp and script == null and (_turns or node is CollisionShape3D or node is CollisionShape2D or node is CollisionPolygon2D or _is_ground(node)))
	var has_gd := script != null and not has_cs
	var has_views := node.has_method(&"_PurrDispatchViews")
	var comps = _slot_comp_nodes[s]
	if comps != null:
		for comp: Node in comps:
			var child := comp.get_script() as Script
			if _is_cs_script(child):
				has_cs = true
			elif child != null:
				has_gd = true
			has_views = has_views or comp.has_method(&"_PurrDispatchViews")
	if has_gd:
		_non_cs_slot[s] = true
	else:
		_non_cs_slot.erase(s)

	if has_cs and _csharp() != null and _csharp_batch:
		_cs_slots[s] = true
		_gd_view_slots.erase(s)
		var cmap: Dictionary = _slot_components[s] if _slot_components[s] != null else {}
		var children: Array = comps if comps != null else []
		has_views = bool(_csharp_globals.call(&"_PurrRegisterSlot", s, node, birth, lineage, cmap, children))
	else:
		if _cs_slots.erase(s):
			_csharp_globals.call(&"_PurrUnregisterSlot", s)
			_cs_has_leaving = true
		if has_views:
			_gd_view_slots[s] = true
		else:
			_gd_view_slots.erase(s)
	if has_views:
		_view_slots[s] = true
	else:
		_view_slots.erase(s)


# The slot's entity is gone, or its node is: a scene's own node is hidden, and one made for it freed
# `outlived` (_outliving): the one kept for each entity in it goes there
func _unbind_slot(s: int, outlived := {}) -> void:
	var was = _slot_node[s]   # untyped: a freed node can't be assigned to a Node
	_put_all_back(s)
	_slot_node[s] = null
	if was != null and is_instance_valid(was):
		_slot_of.erase(was.get_instance_id())
		if was is TileMapLayer:
			_tiles.left(was)
	if _heard_here:
		for node in [was] + (_slot_comp_nodes[s] if _slot_comp_nodes[s] != null else []):
			_hush_here(node)
	_frame_views.erase(s)
	_view_slots.erase(s)
	_gd_view_slots.erase(s)
	_non_cs_slot.erase(s)
	if _cs_slots.erase(s) and _csharp_batch and _csharp_globals != null:
		_csharp_globals.call(&"_PurrUnregisterSlot", s)
		_cs_has_leaving = true
	for sig in _system_signals:
		_system_signals[sig].erase(s)
	_slot_skeleton.erase(s)
	_slot_rig.erase(s)
	_slot_bone_map.erase(s)
	_slot_bone_names.erase(s)
	_looks.left(s)
	var gone_comps = _slot_comp_nodes[s]
	_slot_components[s] = null
	_slot_comp_nodes[s] = null
	if gone_comps != null:
		_leaving_comps[s] = gone_comps
		for comp in gone_comps:
			if comp != null and is_instance_valid(comp):
				_tell_component_gone(comp)
	var key := _slot_key[s]
	if key != "":
		_by_entity.erase(key)
		_slot_key[s] = ""
	_owner_of.erase(s)
	_forget_pose(s)
	_slot_source_at[s] = -1
	_slot_scene_id[s] = -1
	_slot_part_node[s] = -1
	_slot_part_parent[s] = null
	_slot_part_root[s] = -1
	_slot_scale3[s] = null
	_slot_scale2[s] = null
	var was_home = _slot_home_parent[s]
	var was_strayed := _slot_strayed[s]
	_slot_home_parent[s] = null
	_slot_sim_parent[s] = -1
	_slot_strayed[s] = 0
	if was != null and is_instance_valid(was):
		var gone: Node = was
		_leaving[s] = gone
		if key != "":
			_leaving_by_entity[key] = gone
		if _slot_is_scene_node[s] != 0:
			# The active level also lives under the viewport. A snapshot rebinds it.
			if was_home == get_tree().root and gone != _scene_root:
				gone.queue_free()
			elif was_strayed != 0:
				var home: Node = was_home as Node if was_home != null and is_instance_valid(was_home) and was_home is Node else _scene_root
				_reparent_node(gone, home)
			if gone.has_method(&"_PurrSetEntity"):
				gone.call(&"_PurrSetEntity", 0, 0, false, 0, false)
			elif _slot_has_entity[s] != 0:
				gone.alive = false
			gone.visible = false
		else:
			if outlived.has(key) and not gone.is_queued_for_deletion():
				outlived[key] = gone
				_leaving.erase(s)
				_leaving_by_entity.erase(key)
				_reparent_node(gone, _scene_root)
			else:
				if gone.has_method(&"_PurrSetEntity"):
					gone.call(&"_PurrSetEntity", 0, 0, false, 0, false)
				gone.queue_free()
	_slot_is_scene_node[s] = 0
	_slot_has_entity[s] = 0
	_slot_is_3d[s] = 0
	_slot_is_2d[s] = 0


# The parts whose root goes in this step and which stay, as the match had given them away: they come again in it, each as
# a node of its own. By entity, for the node each has here
static func _outliving(came: PackedInt64Array) -> Dictionary:
	var out := {}
	for i in range(0, came.size(), 8):
		if came[i + 5] >= 0 and came[i + 6] < 0:
			out["%d:%d" % [came[i + 1], came[i + 2]]] = null
	return out


# What this machine's code frees of what the match shows (a view's queue_free, an effect that takes its parent with it)
# is made again in the next frame, as the match still has it
var _slot_of := {}   # a shown node's instance id -> its slot
var _left := {}      # those that left the tree: the same. Moved in it or out of it, or freed
var _again := {}     # slots whose nodes were freed, until each is bound anew: where its scene had it, null for a kept one
var _sees_nodes_leave := false


func _node_left(node: Node) -> void:
	var s: int = _slot_of.get(node.get_instance_id(), -1)
	if s >= 0:
		_left[node.get_instance_id()] = s


func _find_lost() -> void:
	# This machine's code left the match's scene for one of its own: nothing is shown there
	var away: bool = not is_instance_valid(_scene_shown) or not _scene_shown.is_inside_tree() or _scene_shown.is_queued_for_deletion()
	var made := {}   # of the lost, those that are a scene's own root
	for id: int in _left.keys():
		if is_instance_id_valid(id):
			var node := instance_from_id(id) as Node
			if node.is_inside_tree() and not node.is_queued_for_deletion():
				_left.erase(id)
			continue   # out of the tree: it may be freed yet
		var s: int = _left[id]
		_left.erase(id)
		if _slot_of.get(id, -1) != s:
			continue
		_slot_of.erase(id)
		if away:
			continue
		if _slot_is_scene_node[s] == 0 and _slot_part_node[s] < 0:
			made[s] = true
		_lose_node(s)
	if made.is_empty():
		return
	# A scene is made again whole, with each of its parts, wherever the match had moved them
	for part in _slot_node.size():
		if made.has(_slot_part_root[part]):
			_lose_node(part)


func _lose_node(s: int) -> void:
	var home = _slot_home_parent[s]
	_again[s] = null if _slot_is_scene_node[s] != 0 and home == get_tree().root else true
	_unbind_slot(s)
	simulation._let_go(s)


# The parts of `made`, a scene just made and in no tree yet, that the match has no more: a node that code freed before
# this machine joined, or before the scene was made here again. `came`: the parts the match has. One with a part under it
# that came waits in `late` till that one is under its own parent.
func _drop_parts(made: Node, scene_id: int, came: Dictionary, late: Array[Node]) -> void:
	var parts: Array = _scenes[scene_id].parts
	for part in parts.size():
		if came.has(part):
			continue
		var path: String = parts[part].path
		var gone := made.get_node_or_null(NodePath(path))
		if gone == null or gone == made:
			continue
		made.set_meta(&"purr_dropped", true)
		if came.keys().any(func(other: int) -> bool: return str(parts[other].path).begins_with(path + "/")):
			late.append(gone)
		else:
			gone.free()


# The level's nodes that no entity came for, which the match freed before this machine joined: hidden, as those are that
# it sees go. One that comes back is shown as it's bound
func _hide_unbound() -> void:
	var bound := {}
	for at in _slot_source_at:
		bound[at] = true
	for at in _nodes.size():
		var node = _nodes[at]
		if not bound.has(at) and is_instance_valid(node) and node != _scene_root and (node is Node3D or node is CanvasItem):
			node.visible = false


# A part of a scene code made, freed alone: from another copy of its scene
func _make_part(root_slot: int, scene_id: int, part: int) -> Node:
	var parts: Array = _scenes[scene_id].parts
	var packed := _packed(scene_id)
	var root: Node = _slot_node[root_slot]
	if packed == null:
		return null
	var there := {}
	for s in _slot_node.size():
		if _slot_part_root[s] == root_slot and is_instance_valid(_slot_node[s]):
			there[parts[_slot_part_node[s]].path] = _slot_node[s]
	var path: String = parts[part].path
	var up := int(parts[part].get("parent", -1))
	var up_path: String = parts[up].path if up >= 0 else "."
	var above: Node = there.get(up_path) if up >= 0 else root
	if above == null:
		above = root.get_node_or_null(NodePath(up_path))
	if above == null:   # freed too, and not made again yet: with what is under it
		_make_part(root_slot, scene_id, up)
		return root.get_node_or_null(NodePath(path))
	var copy := packed.instantiate()
	var made := _take(copy, root, path, above, up_path, there.keys())
	copy.free()
	return made


# A part of a scene code made whose root is gone, as this machine first shows it: from another copy of its scene, without the
# parts under it, which come by themselves
func _make_alone(scene_id: int, part: int) -> Node:
	var parts: Array = _scenes[scene_id].parts
	var packed := _packed(scene_id)
	if packed == null or _scene_root == null:
		return null
	var path: String = parts[part].path
	var copy := packed.instantiate()
	var up := path.get_base_dir()
	var made := _take(copy, _scene_root, path, _scene_root, up if up != "" else ".", parts.map(func(p: Dictionary) -> String: return p.path))
	copy.free()
	return made


# A node of a level, freed alone or with what is under it: from another copy of the level
func _make_authored(source: int) -> void:
	var entries: Array = _level_nodes.get("nodes", [])
	var of := _level_nodes
	var i := _entry_of(entries, source)
	var file := _scene_root.scene_file_path if is_instance_valid(_scene_root) else ""
	for level: Dictionary in _levels:   # under one the match kept from another level
		if i < 0:
			of = level
			entries = level.get("nodes", [])
			i = _entry_of(entries, source)
			file = level.path
	if i < 0 or file == "":
		return
	var path: String = entries[i].path
	var up := int(entries[i].get("parent", -1))
	var above: Node = _scene_root
	if up >= 0 or of != _level_nodes:
		var up_at: int = _index.get(int(entries[up].id), -1) if up >= 0 else -1
		if up_at < 0:
			return
		if not is_instance_valid(_nodes[up_at]):   # freed too, and not made again yet: with what is under it
			_make_authored(int(entries[up].id))
			return
		above = _nodes[up_at]
	var packed := load(file) as PackedScene
	if packed == null:
		return
	var there := []
	for n: Dictionary in entries:
		var at: int = _index.get(int(n.get("id", -1)), -1)
		if at >= 0 and is_instance_valid(_nodes[at]):
			there.append(n.path)
	var copy := packed.instantiate()
	var made := _take(copy, _scene_root, path, above, entries[up].path if up >= 0 else ".", there)
	copy.free()
	if made == null:
		return
	for n: Dictionary in entries:
		var at: int = _index.get(int(n.get("id", -1)), -1)
		if at < 0 or is_instance_valid(_nodes[at]) or not (n.path == path or n.path.begins_with(path + "/")):
			continue
		var node := made if n.path == path else made.get_node_or_null(NodePath(n.path.trim_prefix(path + "/")))
		if node == null:
			continue
		_nodes[at] = node
		_keep_scale(node, n)
		var components := []
		for c in of.get("components", []):
			if typeof(c) == TYPE_DICTIONARY and int(c.get("owner_id", -1)) == int(n.id) and str(c.get("path", "")).begins_with(path + "/"):
				var child := made.get_node_or_null(NodePath(str(c.path).trim_prefix(path + "/")))
				if child != null:
					components.append({"node": child, "class": str(c.get("class", ""))})
		_node_components[at] = components


static func _entry_of(entries: Array, source: int) -> int:
	for i in entries.size():
		if int(entries[i].get("id", -1)) == source:
			return i
	return -1


# The node at `path` of `copy`, a scene in no tree, put under `above`, which stands for the copy's at `above_path`, where
# the copy has it. `into` is the scene shown. `there`: the paths of what is still shown, which the node comes without
func _take(copy: Node, into: Node, path: String, above: Node, above_path: String, there: Array) -> Node:
	var made := copy.get_node_or_null(NodePath(path))
	if made == null or made == copy:
		return null
	for other: String in there:
		if other.begins_with(path + "/"):
			var twin := made.get_node_or_null(NodePath(other.trim_prefix(path + "/")))
			if twin != null:
				twin.free()
	_freeze_bodies(made)
	var from := made.get_parent()
	var under := path.get_base_dir() if above_path == "." else path.get_base_dir().trim_prefix(above_path).trim_prefix("/")
	var to := above.get_node_or_null(NodePath(under)) if under != "" else above
	if to == null:
		to = above
	var place := made.get_index()
	var owned: Array[Node] = []
	_point_into(made, made, copy, into, owned)
	from.remove_child(made)
	to.add_child(made)
	to.move_child(made, mini(place, to.get_child_count() - 1))
	if into.is_ancestor_of(made):
		for node in owned:
			node.owner = into
	return made


# Whatever in `node` points at a node of `copy` outside `made` points at that one of `into`, whose it is from here
func _point_into(node: Node, made: Node, copy: Node, into: Node, owned: Array[Node]) -> void:
	for property: Dictionary in node.get_property_list():
		if property.type != TYPE_OBJECT or not property.usage & PROPERTY_USAGE_STORAGE:
			continue
		var at := node.get(property.name) as Node
		if at != null and at != made and not made.is_ancestor_of(at) and (at == copy or copy.is_ancestor_of(at)):
			node.set(property.name, into.get_node_or_null(copy.get_path_to(at)))
	for child in node.get_children():
		_point_into(child, made, copy, into, owned)
	if node.owner == copy:
		node.owner = null
		owned.append(node)


# Applies only what changed this frame from C's purr_view_diff (view_step): gone/spawned entities, moving bodies and
# transforms, ownership changes, changed script component fields, and heard events.
func _apply_step(step: Array) -> void:
	if not _leaving.is_empty():
		_leaving.clear()
	if not _leaving_by_entity.is_empty():
		_leaving_by_entity.clear()
	if not _leaving_comps.is_empty():
		_leaving_comps.clear()
	if _cs_has_leaving:
		_cs_has_leaving = false
		if _csharp_batch and _csharp_globals != null:
			_csharp_globals.call(&"_PurrClearLeaving")
	var me: int = int(step[6])
	var has_scene := not (_nodes.is_empty() and _scenes.is_empty())
	var any_moved := false
	_binding = step[8] != null or step[9] != null
	if _binding:
		_lose_found()

	var gone_slots = step[8]
	var outlived := _outliving(step[9]) if gone_slots != null and step[9] != null else {}
	if gone_slots != null:
		for s: int in gone_slots:
			if s >= 0 and s < _slot_node.size():
				_unbind_slot(s, outlived)

	var spawned = step[9]
	# A scene's own entity, of a level simulated code changes to, comes first: its nodes are the ones the rest are found in
	var previous_level := _level_key
	if spawned != null and not _levels.is_empty():
		var ls: PackedInt64Array = spawned
		var j := 0
		while j + 7 < ls.size():
			if int(ls[j + 3]) <= -2:
				_show_level(-2 - int(ls[j + 3]), "%d:%d" % [ls[j + 1], ls[j + 2]])
			j += 8
		has_scene = true
	# Those born before the level shown are of an earlier one, maybe of the same scene, whose nodes have the same source ids
	var level_birth := int(_level_key.get_slice(":", 0)) if _level_key != "" else 0
	var restored := {}   # where the kept ones made here are in `_nodes`, by birth and source id
	var late: Array[Node] = []
	if spawned != null and has_scene:
		var sc: PackedInt64Array = spawned
		var i := 0
		var n := sc.size()
		var came := {}         # The source ids of the authored nodes in this step, by the birth their copy of a level has
		var parts_came := {}   # ...and the parts of each scene code made, by its root's slot
		while i < n:
			if int(sc[i + 5]) >= 0:
				var root_slot := int(sc[i + 6])
				if not parts_came.has(root_slot):
					parts_came[root_slot] = {}
				parts_came[root_slot][int(sc[i + 5]) % PART_SCENE] = true
			elif int(sc[i + 3]) >= 0:
				if not came.has(sc[i + 1]):
					came[sc[i + 1]] = {}
				came[sc[i + 1]][int(sc[i + 3])] = true
			i += 8
		i = 0
		while i < n:
			var s := int(sc[i])
			var birth := sc[i + 1]
			var lineage := sc[i + 2]
			var source_node := int(sc[i + 3])
			var scene_id := int(sc[i + 4])
			var part_node := int(sc[i + 5])
			var part_scene := -1
			if part_node >= 0:
				@warning_ignore("integer_division")
				part_scene = part_node / PART_SCENE
				part_node %= PART_SCENE
			var part_root_slot := int(sc[i + 6])
			var owner_player := int(sc[i + 7])
			i += 8
			if s < 0:
				continue
			any_moved = true
			_ensure_slot(s)
			_put_all_back(s)
			var key := "%d:%d" % [birth, lineage]
			var node: Node = null
			var cls := ""
			var is_scene_node := 0
			var src_at := -1
			var part_parent: Node = null
			var part_root: Node = null
			var part_root_scene := -1
			var alone := false   # a part whose root is gone
			if part_node >= 0:
				var root_raw = _slot_node[part_root_slot] if part_root_slot >= 0 and part_root_slot < _slot_node.size() else null
				part_root = root_raw if root_raw != null and is_instance_valid(root_raw) else null
				part_root_scene = _slot_scene_id[part_root_slot] if part_root_slot >= 0 and part_root_slot < _slot_scene_id.size() else -1
				var parts: Array = _scenes[part_root_scene].get("parts", []) if part_root_scene >= 0 and part_root_scene < _scenes.size() else []
				if part_root != null and part_node < parts.size():
					var at_d: Dictionary = parts[part_node]
					var up: int = int(at_d.get("parent", -1))
					part_parent = part_root if up < 0 or up >= parts.size() else part_root.get_node_or_null(NodePath(parts[up].path))
					node = part_root.get_node_or_null(NodePath(at_d.path))
					if node == null and (_again.has(s) or part_root.has_meta(&"purr_dropped")):
						node = _make_part(part_root_slot, part_root_scene, part_node)
					cls = at_d["class"]
					if node != null and not node.has_meta(&"purr_scale"):
						_keep_scale(node, at_d)
				elif part_root_slot < 0 and part_scene < _scenes.size() and part_node < _scenes[part_scene].parts.size():
					var at_d: Dictionary = _scenes[part_scene].parts[part_node]
					alone = true
					node = outlived.get(key)
					if node == null:
						node = _make_alone(part_scene, part_node)
					cls = at_d["class"]
					_keep_scale(node, at_d)
			elif source_node >= 0:
				var kept := birth < level_birth and _again.get(s) == null
				src_at = restored.get(birth, {}).get(source_node, -1) if kept else _index.get(source_node, -1)
				if src_at < 0 or not is_instance_valid(_nodes[src_at]):
					# One that was freed here, or that the level kept from the last match lost since, goes where the level has it
					if not kept and (_again.get(s) != null or not _again.has(s) and _entry_of(_level_nodes.get("nodes", []), source_node) >= 0):
						_make_authored(source_node)
						src_at = _index.get(source_node, -1)
					else:   # one the match keeps across scenes
						if not restored.has(birth):
							restored[birth] = {}
						restored[birth].merge(_restore_kept(source_node, came[birth]), true)
						src_at = restored[birth].get(source_node, -1)
					if src_at < 0 or not is_instance_valid(_nodes[src_at]):
						continue
				node = _nodes[src_at]
				cls = _classes[src_at]
				is_scene_node = 1
			elif scene_id >= 0 and scene_id < _scenes.size():
				cls = _scenes[scene_id]["class"]
				var existing = _slot_node[s]
				if existing != null and is_instance_valid(existing):
					node = existing
				elif _scene_root != null and _packed(scene_id) != null:
					node = _packed(scene_id).instantiate()
					_drop_parts(node, scene_id, parts_came.get(s, {}), late)
					_freeze_bodies(node)
					_scene_root.add_child(node)
			if node == null:
				continue
			# Godot's Sync to Physics restores the previous pose until its next physics step.
			# Only the match places these nodes, including the first frame of a spawn or scrub.
			if node is AnimatableBody2D:
				(node as AnimatableBody2D).sync_to_physics = false
			elif node is AnimatableBody3D:
				(node as AnimatableBody3D).sync_to_physics = false
			_slot_node[s] = node
			_slot_home_parent[s] = node.get_parent()
			_slot_sim_parent[s] = -1
			_slot_strayed[s] = 0
			_slot_key[s] = key
			_by_entity[key] = node
			_slot_is_scene_node[s] = is_scene_node
			_slot_source_at[s] = src_at
			_slot_scene_id[s] = scene_id
			_slot_part_node[s] = part_node if not alone else -1
			_slot_part_parent[s] = part_parent
			_slot_part_root[s] = part_root_slot
			_slot_of[node.get_instance_id()] = s
			if not _sees_nodes_leave and is_inside_tree():
				_sees_nodes_leave = true
				get_tree().node_removed.connect(_node_left)
			_slot_under[s] = 1 if part_node >= 0 and not alone or src_at >= 0 and _under_shown(node) else 0
			var is3d := 1 if node is Node3D else 0
			var is2d := 1 if node is Node2D else 0
			_slot_is_3d[s] = is3d
			_slot_is_2d[s] = is2d
			_slot_scale3[s] = Basis.from_scale(node.get_meta(&"purr_scale")) if is3d != 0 and node.has_meta(&"purr_scale") else null
			if node is VehicleWheel3D:
				_slot_scale3[s] = _wheel_own(node)
			_slot_scale2[s] = node.get_meta(&"purr_scale") if is2d != 0 and node.has_meta(&"purr_scale") else null
			var has_ent := 1 if ("entity" in node or node.has_method(&"_PurrSetEntity")) else 0
			_slot_has_entity[s] = has_ent
			if node.has_method(&"_PurrSetEntity"):
				node.call(&"_PurrSetEntity", birth, lineage, true, owner_player, owner_player > 0 and owner_player == me)
			elif has_ent != 0:
				node.entity = {"birth": birth, "lineage": lineage}
				node.alive = true
				node.is_owner = owner_player > 0 and owner_player == me
				node.owner_id = owner_player
			if owner_player > 0:
				_owner_of[s] = owner_player
			else:
				_owner_of.erase(s)
			if is3d != 0 or node is CanvasItem:
				node.visible = true
			var comp_entries := []
			if src_at >= 0:
				comp_entries = _node_components.get(src_at, [])
			elif part_node >= 0 and part_root != null and part_root_scene >= 0 and part_root_scene < _scenes.size():
				for comp_d in _scenes[part_root_scene].get("components", []):
					if typeof(comp_d) == TYPE_DICTIONARY and int(comp_d.get("part_node", -1)) == part_node:
						var cpath: String = str(comp_d.get("path", ""))
						if cpath == "":
							continue
						var cnode := part_root.get_node_or_null(NodePath(cpath))
						if cnode == null:
							cnode = node.get_node_or_null(NodePath(cpath))
						if cnode != null:
							comp_entries.append({"node": cnode, "class": str(comp_d.get("class", ""))})
			elif alone:
				var from: String = _scenes[part_scene].parts[part_node].path + "/"
				for comp_d: Dictionary in _scenes[part_scene].components:
					var cnode := node.get_node_or_null(NodePath(str(comp_d.path).trim_prefix(from))) if int(comp_d.part_node) == part_node else null
					if cnode != null:
						comp_entries.append({"node": cnode, "class": str(comp_d["class"])})
			elif scene_id >= 0 and scene_id < _scenes.size():
				for comp_d in _scenes[scene_id].get("components", []):
					if typeof(comp_d) == TYPE_DICTIONARY and int(comp_d.get("part_node", -1)) < 0:
						var cpath: String = str(comp_d.get("path", ""))
						if cpath == "":
							continue
						var cnode := node.get_node_or_null(NodePath(cpath))
						if cnode != null:
							comp_entries.append({"node": cnode, "class": str(comp_d.get("class", ""))})
			var need_sync := _bind_slot_components(s, comp_entries, birth, lineage, owner_player, me)
			_hear_here(s)
			_bind_place(s)
			_bind_script(s, node)
			if node is TileMapLayer:
				_tiles.came(node, birth, lineage)
			_register_views(s, node, birth, lineage)
			if not _system_views.is_empty():
				_bind_system_views(s, node, cls)
			for c: String in _chain_of(node, cls):
				if c != "" and not _watched_set.has(c):
					_watched_set[c] = true
					need_sync = true
			if need_sync:
				_sync_view_want()
		# A reused low slot still dispatches before higher ones, as in the original slot walk.
		if not _gd_view_slots.is_empty() and _view_slots.size() > 1:
			_view_slots.sort()

	if spawned != null:
		_again.clear()
	if spawned != null or gone_slots != null:
		_sync_field_format()
	if previous_level != _level_key or not restored.is_empty():
		_hide_unbound()
		_discard_spare_copies()
	_binding = false

	var parent_changes = step[22] if step.size() > 22 else null
	if parent_changes != null:
		_apply_parents(parent_changes as PackedInt32Array)
	for gone in late:
		if not _slot_node.any(func(node) -> bool: return is_instance_valid(node) and gone.is_ancestor_of(node)):
			gone.queue_free()

	if step.size() > 26 and step[25] != null:
		_place_wheels(step[25], step[26])
	# Before the places in the world of what's under a bone in 2D, whose nodes are moved with it at once
	if step.size() > 21 and step[21] != null:
		_apply_animator_poses(step[21])
		any_moved = true
	if step.size() > 28 and step[27] != null:
		_place_kept(step[27], step[28])
		any_moved = true
	if _shown_here:
		simulation._place(any_moved)
	else:
		_place_rows(step, any_moved)

	var own_changes = step[16]
	if own_changes != null:
		var oc: PackedInt32Array = own_changes
		var i := 0
		var n := oc.size()
		while i < n:
			var s := oc[i]
			var pid := oc[i + 1]
			i += 2
			if pid > 0:
				_owner_of[s] = pid
			else:
				_owner_of.erase(s)
			if s >= 0 and s < _slot_node.size():
				var is_mine: bool = pid > 0 and pid == me
				if _slot_has_entity[s] != 0:
					var raw = _slot_node[s]
					if raw != null and is_instance_valid(raw):
						if raw.has_method(&"_PurrSetEntity"):
							var parts := _slot_key[s].split(":")
							var b_id := int(parts[0]) if parts.size() == 2 else 0
							var l_id := int(parts[1]) if parts.size() == 2 else 0
							raw.call(&"_PurrSetEntity", b_id, l_id, true, pid, is_mine)
						else:
							raw.is_owner = is_mine
							raw.owner_id = pid
				var comps = _slot_comp_nodes[s]
				if comps != null:
					for comp in comps:
						if comp != null and is_instance_valid(comp):
							if comp.has_method(&"_PurrSetEntity"):
								_set_csharp_comp(comp, s, pid, is_mine)
							if "owner_id" in comp:
								comp.owner_id = pid
							if "is_owner" in comp:
								comp.is_owner = is_mine

	if me != _last_me:
		_last_me = me
		for s: int in _owner_of:
			if s < _slot_node.size():
				var is_mine: bool = _owner_of[s] == me
				if _slot_has_entity[s] != 0:
					var raw = _slot_node[s]
					if raw != null and is_instance_valid(raw):
						if raw.has_method(&"_PurrSetEntity"):
							var parts := _slot_key[s].split(":")
							var b_id := int(parts[0]) if parts.size() == 2 else 0
							var l_id := int(parts[1]) if parts.size() == 2 else 0
							raw.call(&"_PurrSetEntity", b_id, l_id, true, int(_owner_of[s]), is_mine)
						else:
							raw.is_owner = is_mine
				var comps = _slot_comp_nodes[s]
				if comps != null:
					for comp in comps:
						if comp != null and is_instance_valid(comp):
							if comp.has_method(&"_PurrSetEntity"):
								_set_csharp_comp(comp, s, int(_owner_of[s]), is_mine)
							elif "is_owner" in comp:
								comp.is_owner = is_mine

	var removed: Array = step[29] if step.size() > 29 and step[29] != null else []
	for i in range(removed.size() - 3 if not _off.is_empty() else -1, -1, -3):
		for s: int in removed[i + 2]:
			_put_on(s, removed[i])
	if step[17] != null:
		_write_changes(step[17])
	if _shown_here:
		var rest: Array = simulation._write_fields()
		if not rest.is_empty():
			_write_changes(rest)
	_tiles.frame()
	_looks.frame(step[30] if step.size() > 30 else null)

	var singleton_changes = step[20] if step.size() > 20 else null
	if singleton_changes != null:
		var sc_arr: Array = singleton_changes
		var si := 0
		var sn := sc_arr.size()
		var csharp_singletons := {}
		while si < sn:
			var tname: String = sc_arr[si]
			var fname: StringName = sc_arr[si + 1]
			var val = sc_arr[si + 2]
			si += 3
			if tname == "Time.Scale":
				match fname:
					&"value": clock.time_scale = float(val)
					&"lost": clock.lost = float(val)
					&"missed": clock.missed = int(val)
			elif tname == "SceneLoads.Scenes":
				if fname == &"loadedAt":
					clock.level_at = float(val)
			elif tname.ends_with("Statics"):
				var cls_name := tname.substr(0, tname.length() - 7)
				var sc: Script = _class_scripts.get(cls_name)
				if sc is GDScript:
					_write_script_static(sc, fname, val)
				var sdict: Dictionary = csharp_singletons.get(tname, {})
				sdict[String(fname)] = val   # as the match has it: C# knows whether its static is an Entity or its node
				csharp_singletons[tname] = sdict
		if not csharp_singletons.is_empty():
			_sync_csharp_statics(csharp_singletons)

	var events = step[18]
	if events != null:
		_raise_step(events as Array)
	if _shown_here:
		_raise_held()
	# Keep exiting nodes bound through the frame's Destroyed and Hidden events.
	if not _system_signals.is_empty():
		for slot in _leaving:
			for sig in _system_signals:
				_system_signals[sig].erase(_leaving[slot])
	for i in range(0, removed.size(), 3):   # (after what they said as they went is heard)
		for s: int in removed[i + 1]:
			_take_off(s, removed[i])
	# Dispatch C# [View] methods on active simulated C# nodes once per frame after state sync
	if _view_slots.is_empty():
		return
	if _gd_view_slots.is_empty():
		_csharp_globals.call(&"_PurrDispatchAllViews")
	else:
		var first_view := true
		for s: int in _view_slots:
			var raw = _slot_node[s]
			if raw != null and is_instance_valid(raw):
				if raw.has_method(&"_PurrDispatchViews"):
					raw.call(&"_PurrDispatchViews", first_view)
					first_view = false
				# A C# SimulatedComponent child's own [View] methods, its node's or a plain node's whose entity it is on
				# (PurrGodotBridge.DispatchNodeViews: the static ones run once for the entity)
				var comps = _slot_comp_nodes[s]
				if comps != null:
					for comp in comps:
						if comp != null and is_instance_valid(comp) and comp.has_method(&"_PurrDispatchViews"):
							comp.call(&"_PurrDispatchViews", first_view)
							first_view = false


# Each VehicleWheel3D on its body: hung, steered and rolled (GodotWheel). Before anything is
# placed in the world, as what is under a wheel is put where the match has it after
func _place_wheels(slots: PackedInt32Array, vals: PackedFloat32Array) -> void:
	var j := 0
	for s in slots:
		var raw = _slot_node[s] if s < _slot_node.size() else null
		if raw != null and is_instance_valid(raw) and raw is VehicleWheel3D:
			(raw as VehicleWheel3D).transform = Transform3D(Basis(Quaternion(vals[j + 3], vals[j + 4], vals[j + 5], vals[j + 6]))
				* (_slot_scale3[s] as Basis), Vector3(vals[j], vals[j + 1], vals[j + 2]))
		j += 7


# Each node code moved on the bone it's kept on (Animator.Kept): put there in the bone's frame, which the pose shown moves.
# One it hasn't, or a rollback took back, is where the scene has it
func _place_kept(slots: PackedInt32Array, vals: PackedFloat32Array) -> void:
	var rigs := _slot_rig.values()
	var j := -11
	for s in slots:
		j += 11
		var node = _slot_node[s] if s < _slot_node.size() else null
		if node == null or not is_instance_valid(node) or _slot_on_bone[s] == 0:
			continue
		if vals[j + 10] == 0.0:
			if node.has_meta(&"purr_kept"):
				node.transform = node.get_meta(&"purr_kept")
			continue
		if not node.has_meta(&"purr_kept"):
			node.set_meta(&"purr_kept", node.transform)
		var turn := Quaternion(vals[j + 3], vals[j + 4], vals[j + 5], vals[j + 6])
		var up: Node = node.get_parent()
		if node is Node3D:
			var held := Transform3D.IDENTITY   # its parent, on the bone
			while up is Node3D and not up is BoneAttachment3D:
				held = (up as Node3D).transform * held
				up = up.get_parent()
			(node as Node3D).transform = held.affine_inverse() * Transform3D(Basis(turn) * Basis.from_scale(Vector3(vals[j + 7], vals[j + 8], vals[j + 9])),
				Vector3(vals[j], vals[j + 1], vals[j + 2]))
		elif node is Node2D:
			var held := Transform2D.IDENTITY
			while up is Node2D and not rigs.any(func(rig: Array) -> bool: return rig.has(up)):
				held = (up as Node2D).transform * held
				up = up.get_parent()
			(node as Node2D).transform = held.affine_inverse() * Transform2D(2.0 * atan2(turn.z, turn.w), Vector2(vals[j + 7], vals[j + 8]), 0.0, Vector2(vals[j], vals[j + 1]))


# The rows of a step placed in GDScript, where there is no extension to (the web's adapter)
func _place_rows(step: Array, any_moved: bool) -> void:
	var b3_slots = step[10]
	if b3_slots != null:
		any_moved = true
		var slots: PackedInt32Array = b3_slots
		var vals: PackedFloat32Array = step[11]
		var j := 0
		for idx in slots.size():
			var s := slots[idx]
			if s < _slot_node.size() and _slot_is_3d[s] != 0:
				var raw = _slot_node[s]
				if raw != null and is_instance_valid(raw):
					var n3 := raw as Node3D
					var basis := Basis(Quaternion(vals[j + 3], vals[j + 4], vals[j + 5], vals[j + 6]))
					var sb = _slot_scale3[s]
					if sb != null:
						if sb != Basis.IDENTITY:
							basis = basis * (sb as Basis)
					elif _slot_under[s] == 0:
						basis = basis * Basis.from_scale(n3.get_global_transform().basis.get_scale())
					var place3 := Transform3D(basis, Vector3(vals[j], vals[j + 1], vals[j + 2]))
					if _slot_under[s] != 0:
						_place_under(s, place3, true, sb != null)
					else:
						n3.set_global_transform(place3)
			j += 7

	var b2_slots = step[12]
	if b2_slots != null:
		any_moved = true
		var slots: PackedInt32Array = b2_slots
		var vals: PackedFloat32Array = step[13]
		var j := 0
		for idx in slots.size():
			var s := slots[idx]
			if s < _slot_node.size() and _slot_is_2d[s] != 0 and _slot_on_bone[s] == 0:
				var raw = _slot_node[s]
				if raw != null and is_instance_valid(raw):
					var n2 := raw as Node2D
					var sc2 = _slot_scale2[s]
					var scale: Vector2 = sc2 as Vector2 if sc2 != null else Vector2.ONE if _slot_under[s] != 0 else n2.get_global_scale()
					var place2 := Transform2D(vals[j + 2], scale, 0.0, Vector2(vals[j], vals[j + 1]))
					if _slot_under[s] != 0:
						_place_under(s, place2, true, sc2 != null)
					else:
						n2.set_global_transform(place2)
			j += 3

	var tr_slots = step[14]
	if tr_slots != null:
		any_moved = true
		var slots: PackedInt32Array = tr_slots
		var vals: PackedFloat32Array = step[15]
		var j := 0
		for idx in slots.size():
			var s := slots[idx]
			if s < _slot_node.size() and _slot_is_3d[s] != 0:
				var raw = _slot_node[s]
				if raw != null and is_instance_valid(raw):
					var local := Transform3D(
						Basis(Quaternion(vals[j + 3], vals[j + 4], vals[j + 5], vals[j + 6]))
						* Basis.from_scale(Vector3(vals[j + 7], vals[j + 8], vals[j + 9])),
						Vector3(vals[j], vals[j + 1], vals[j + 2]))
					var sim_parent := _slot_sim_parent[s]
					var at := _slot_source_at[s]
					var up := _parents[at] if at >= 0 and at < _parents.size() else -1
					if _slot_on_bone[s] != 0:
						pass   # (by its BoneAttachment3D: _posed)
					elif _slot_strayed[s] == 0 and (_slot_part_node[s] >= 0 or up >= 0):
						_place_under(s, local)
					elif sim_parent >= 0:
						_apply_dynamic_transform_3d(raw as Node3D, sim_parent, local)
					else:
						(raw as Node3D).set_global_transform(local)
			elif s < _slot_node.size() and _slot_is_2d[s] != 0 and _slot_on_bone[s] == 0:
				var raw = _slot_node[s]
				if raw != null and is_instance_valid(raw):
					var n2 := raw as Node2D
					var q := Quaternion(vals[j + 3], vals[j + 4], vals[j + 5], vals[j + 6])
					var ang := 2.0 * atan2(q.z, q.w)
					var sx := vals[j + 7]
					var sy := vals[j + 8]
					var scale := Vector2(sx if sx != 0.0 else 1.0, sy if sy != 0.0 else 1.0)
					var local2 := Transform2D(ang, scale, 0.0, Vector2(vals[j], vals[j + 1]))
					var sim_parent := _slot_sim_parent[s]
					var at := _slot_source_at[s]
					var up := _parents[at] if at >= 0 and at < _parents.size() else -1
					if _slot_strayed[s] == 0 and (_slot_part_node[s] >= 0 or up >= 0):
						_place_under(s, local2)
					elif sim_parent >= 0:
						_apply_dynamic_transform_2d(n2, sim_parent, local2)
					else:
						n2.set_global_transform(local2)
			j += 10

	# Those under another, each after what it's under (the scene's order): moving that one moved its node
	if any_moved:
		if _part_order.size() != _part_local.size():
			_part_order = _part_local.values()
			_part_order.sort_custom(_pose_before)
		for pose: _ChildPose in _part_order:
			pose.apply()
		if _nested_order.size() != _nested_local.size():
			_nested_order = _nested_local.values()
			_nested_order.sort_custom(_pose_before)
		for pose: _ChildPose in _nested_order:
			pose.apply()


func _write_changes(changes: Array) -> void:
	if _non_cs_slot.is_empty() and _csharp_batch and _csharp_globals != null and not _cs_slots.is_empty():
		_csharp_globals.call(&"_PurrApplyFields", changes)
		return
	var i := 0
	var n := changes.size()
	while i < n:
		var s: int = changes[i]
		var comp_name: StringName = changes[i + 1]
		var fname: StringName = changes[i + 2]
		var val = changes[i + 3]
		i += 4
		if _lacks(comp_name, fname):
			continue
		if s >= 0 and s < _slot_node.size():
			var comp_map = _slot_components[s]
			if comp_map != null and (comp_map as Dictionary).has(comp_name):
				var cnode = (comp_map as Dictionary)[comp_name]
				if cnode != null and is_instance_valid(cnode):
					_write_field(cnode as Node, fname, val)
			else:
				var raw = _slot_node[s]
				if raw != null and is_instance_valid(raw) and (comp_name != &"Godot.NavigationObstacle" or raw is NavigationObstacle3D):   # (one that code gave another node)
					_write_field(raw as Node, fname, val)


# A C# SimulatedComponent child's entity, owner and ownership, which are its node's
func _set_csharp_comp(comp: Node, s: int, owner_player: int, mine: bool) -> void:
	var parts := _slot_key[s].split(":")
	comp.call(&"_PurrSetEntity", int(parts[0]) if parts.size() == 2 else 0, int(parts[1]) if parts.size() == 2 else 0, true, owner_player, mine)


func _baked_parent_of(s: int) -> Node:
	if _slot_part_node[s] >= 0:
		var pp = _slot_part_parent[s]
		return pp as Node if pp != null and is_instance_valid(pp) else null
	var at := _slot_source_at[s]
	if at >= 0 and at < _parents.size():
		var up := _parents[at]
		if up >= 0 and up < _nodes.size():
			var pn = _nodes[up]
			return pn as Node if pn != null and is_instance_valid(pn) else null
	return null


func _reparent_node(node: Node, target: Node) -> void:
	if target == null or not is_instance_valid(target):
		return
	if node == target or node.is_ancestor_of(target):
		return
	var cur := node.get_parent()
	if cur == target:
		return
	var prev_owner := node.owner
	if cur != null:
		cur.remove_child(node)
	target.add_child(node)
	if prev_owner != null and is_instance_valid(prev_owner) and prev_owner.is_ancestor_of(node):
		node.owner = prev_owner


func _apply_parents(changes: PackedInt32Array) -> void:
	var i := 0
	var n := changes.size()
	while i + 1 < n:
		var s := changes[i]
		var p_slot := changes[i + 1]
		i += 2
		if s < 0 or s >= _slot_node.size():
			continue
		_slot_sim_parent[s] = p_slot
		var raw = _slot_node[s]
		if raw == null or not is_instance_valid(raw) or not (raw is Node):
			continue
		var node: Node = raw
		var baked_parent := _baked_parent_of(s)
		if p_slot >= 0:
			var p_raw = _slot_node[p_slot] if p_slot < _slot_node.size() else null
			var target: Node = p_raw as Node if p_raw != null and is_instance_valid(p_raw) and p_raw is Node else null
			if target == null:
				continue
			if baked_parent != null and target == baked_parent:
				if _slot_strayed[s] != 0:
					var home_raw = _slot_home_parent[s]
					var home: Node = home_raw as Node if home_raw != null and is_instance_valid(home_raw) and home_raw is Node else target
					_reparent_node(node, home)
					_slot_strayed[s] = 0
				continue
			_forget_pose(s)
			_slot_strayed[s] = 1
			_reparent_node(node, target)
		else:
			_forget_pose(s)
			var home_raw = _slot_home_parent[s]
			var home: Node = home_raw as Node if home_raw != null and is_instance_valid(home_raw) and home_raw is Node else null
			if baked_parent != null:
				_slot_strayed[s] = 1
				_reparent_node(node, _scene_root)
			else:
				_slot_strayed[s] = 0
				_reparent_node(node, home if home != null else _scene_root)
	for j in range(0, n - 1, 2):
		if changes[j] >= 0 and changes[j] < _slot_node.size():
			_bind_place(changes[j])


func _under_shown(node: Node) -> bool:
	var up := node.get_parent()
	while up != null and up != _scene_root:
		if _nodes.has(up):
			return true
		up = up.get_parent()
	return false


static func _pose_before(a: _ChildPose, b: _ChildPose) -> bool:
	return a.order < b.order


func _forget_pose(s: int) -> void:
	if _part_local.erase(s):
		_part_order.clear()
	var at := _slot_source_at[s]
	if at >= 0 and _nested_local.erase(at):
		_nested_order.clear()


# Remember the pose until unbound or reparented. A moving child keeps its position
# in the ordered list. Physics bodies supply a world pose even when nested.
func _place_under(s: int, place: Variant, in_world := false, sized := true) -> void:
	var part := _slot_part_node[s] >= 0
	var poses := _part_local if part else _nested_local
	var key := s if part else _slot_source_at[s]
	var pose: _ChildPose = poses.get(key)
	if pose == null:
		var parent = null
		if part:
			parent = _slot_part_parent[s]
		elif key >= 0 and key < _parents.size():
			var up := _parents[key]
			if up >= 0 and up < _nodes.size():
				parent = _nodes[up]
		pose = _ChildPose.new(_slot_part_node[s] if part else key, _slot_node[s], parent)
		poses[key] = pose
	pose.in_world = in_world
	pose.sized = sized
	pose.local = place


func _apply_dynamic_transform_3d(node: Node3D, parent_slot: int, local: Transform3D) -> void:
	var p_raw = _slot_node[parent_slot] if parent_slot >= 0 and parent_slot < _slot_node.size() else null
	if p_raw != null and is_instance_valid(p_raw) and node.get_parent() == p_raw:
		node.set_transform(local)
	elif p_raw != null and is_instance_valid(p_raw) and p_raw is Node3D:
		node.set_global_transform((p_raw as Node3D).get_global_transform() * local)
	else:
		node.set_global_transform(local)


func _apply_dynamic_transform_2d(node: Node2D, parent_slot: int, local: Transform2D) -> void:
	var p_raw = _slot_node[parent_slot] if parent_slot >= 0 and parent_slot < _slot_node.size() else null
	if p_raw != null and is_instance_valid(p_raw) and node.get_parent() == p_raw:
		node.set_transform(local)
	elif p_raw != null and is_instance_valid(p_raw) and p_raw is Node2D:
		node.set_global_transform((p_raw as Node2D).get_global_transform() * local)
	else:
		node.set_global_transform(local)


# A join or checkpoint can give a child an earlier slot than its parent. Move only the top
# surviving nodes, so their whole branches travel with them even through ordinary Godot nodes.
func _move_survivors(old: Node, root: Node) -> void:
	var survivors := {}
	for s in _slot_node.size():
		var raw = _slot_node[s]
		if is_instance_valid(raw) and raw is Node and old.is_ancestor_of(raw):
			survivors[raw] = s
	for node: Node in survivors:
		var up := node.get_parent()
		while up != old and up != null and not survivors.has(up):
			up = up.get_parent()
		if up == old:
			_reparent_node(node, root)
			_slot_home_parent[survivors[node]] = root


# Whether this machine's code left the scene the match's nodes are in, for one of its own (a menu)
func _left_the_level() -> bool:
	return not is_instance_valid(_scene_shown) or not _scene_shown.is_inside_tree() \
		or _scene_shown.is_queued_for_deletion() or _scene_shown != _scene_root


# The match has a scene it didn't (get_tree().change_scene_to_file of simulated code, a reload, or a rollback past
# one): the old level goes, a fresh copy of the new one comes into Godot's tree, and a node of the old one that still
# stands for an entity (one made in no scene's code) is kept, moved out from under it. As where Godot changes the scene,
# the old nodes are gone before the new ones wake: a node that asks in `_ready` whether there is another of it finds none.
# The first copy is the scene Godot started in. Another match (one joined, or started again) in the level already shown is
# shown in that copy: its plain nodes stay as they are, and its own nodes show the new match. One that this machine's code
# left for a menu is shown no more: its next match, or a saved one, takes the menu's place.
func _show_level(level: int, key: String) -> void:
	var of_match := int(status.get("match", 0))
	var another := _level_key == "" or of_match != _level_match or _saved_loaded
	_saved_loaded = false
	if (key == _level_key and not another) or level < 0 or level >= _levels.size():
		return
	var left := _level_key != "" and _left_the_level()   # (The first is where Godot started, whatever scene that is)
	_level_key = key
	_level_match = of_match
	if another and level == _level and is_instance_valid(_scene_root) and not left:
		return
	var path: String = _levels[level].get("path", "")
	var packed := load(path) as PackedScene if ResourceLoader.exists(path) else null
	if packed == null:
		push_error("Purr: can't load %s, the scene the match changed to. Build the game again after moving or renaming a scene." % path)
		return
	var tree := get_tree()
	var old: Node = tree.current_scene if left else _scene_root
	var fresh := packed.instantiate()
	if old != null and is_instance_valid(old) and old.is_inside_tree():
		_move_survivors(old, tree.root)
		if old.is_ancestor_of(self):
			old.queue_free()   # with this runner, which is in the middle of a frame
		else:
			old.free()
	# The current scene is the new one for its nodes' own `_ready`, as Godot has it (which takes one that is in the tree)
	fresh.tree_entered.connect(func() -> void: tree.current_scene = fresh, CONNECT_ONE_SHOT)
	tree.root.add_child(fresh)
	_level = level
	_nested_local.clear()
	_nested_order.clear()
	_find_nodes(game_folder(), true)
	for s in _slot_node.size():
		if _slot_source_at[s] >= 0:
			_bind_place(s)
	_sync_view_want()


# EarlySpawned can destroy a level's spare before it ever gets a view slot.
# Only discard unbound top-level copies. Another live instance of the same class stays.
func _discard_spare_copies() -> void:
	var bound := {}
	var kept := {}
	for s in _slot_node.size():
		var at := _slot_source_at[s]
		if at >= 0:
			bound[at] = true
			if _slot_home_parent[s] == get_tree().root and _slot_node[s] != _scene_root:
				kept[_classes[at]] = true
	if kept.is_empty():
		return
	for entry in _levels[_level].nodes:
		var at: int = _index[int(entry.id)]
		if bound.has(at) or not kept.has(_classes[at]):
			continue
		var node = _nodes[at]   # untyped: it may be freed already
		if is_instance_valid(node) and node.get_parent() == _scene_root:
			node.queue_free()


# This machine's code changed Godot's scene (get_tree().change_scene_to_file outside simulated code): a scene of the
# match changed to so is this machine's copy and shows nothing of it, said once a scene; so is one with simulated nodes
# that the match doesn't have (a menu's Play button opens the level); any other is the game's own (a menu)
func _scene_changed_by_hand() -> void:
	var now := get_tree().current_scene
	if now == null or now.get_instance_id() == _scene_seen:
		return
	# The scene the match's nodes were found in, or the level the match changed to
	var opened := _scene_seen == 0 or now == _scene_root
	_scene_seen = now.get_instance_id()
	if opened or _built_for == "":
		return
	var path := now.scene_file_path
	if _levels.size() > 1:
		_scene_root = now
	if not _menu_paths.is_empty() and path in _menu_paths and (packet == null or not packet.in_match or path == _built_for):
		_level = _menu_paths.find(path)
		_level_key = ""
		_find_nodes(game_folder(), true)
		_sync_view_want()
		if _level > 0 and simulation.has_method("menu_level"):
			simulation.menu_level(_level)
		return
	if _hand_changed.has(path):
		return
	var ours := path == _built_for
	for l in _levels:
		ours = ours or l.get("path", "") == path
	if not ours:
		var names := PackedStringArray()
		_simulated_under(now, names)
		if names.is_empty():
			return
		_hand_changed[path] = true
		push_warning("Purr: %s was changed to by this machine's code, and the match doesn't have it, so its simulated nodes (%s) do nothing. The match has the main scene (%s) and the scenes simulated code changes to. Make %s the main scene and show the menu over it, or change to it in simulated code (get_tree().change_scene_to_file)." % [
			path, ", ".join(names), _built_for, path])
		return
	# A game that shows its match itself: one scene, with no node of the match's (looked for: _level_nodes), so this copy
	# shows all there is
	if not _level_nodes.is_empty() and _nodes.is_empty() and _scenes.is_empty() and _levels.is_empty():
		return
	_hand_changed[path] = true
	push_warning("Purr: %s was changed to by this machine's code, and it is one of the match's scenes: this copy is this machine's and shows nothing of the match. To change the scene in the match, call get_tree().change_scene_to_file in simulated code, or send a command whose function does." % path)


const SIMULATED_BASES := [&"SimulatedIdentity", &"SimulatedIdentity2D", &"SimulatedComponent", &"SimulatedSystem",
	&"SimulatedRigidBody3D", &"SimulatedRigidBody2D", &"SimulatedAnimatableBody3D", &"SimulatedAnimatableBody2D",
	&"SimulatedCharacterBody3D", &"SimulatedCharacterBody2D", &"SimulatedArea3D", &"SimulatedArea2D", &"SimulatedVehicleBody3D"]


# The names of the nodes with a simulated script at or under one: the first three
func _simulated_under(node: Node, names: PackedStringArray) -> void:
	if names.size() == 3:
		return
	var simulated := node.has_method(&"_PurrSetField")   # every C# base's
	var script := node.get_script() as Script
	while script != null and not simulated:
		simulated = script.get_global_name() in SIMULATED_BASES
		script = script.get_base_script()
	if simulated:
		names.append(node.name)
	for child in node.get_children():
		_simulated_under(child, names)


func _restore_authored_nodes() -> void:
	for s: int in _off.keys():
		_put_all_back(s)
	for s in _slot_node.size():
		if _slot_is_scene_node[s] == 0 or _slot_strayed[s] == 0:
			continue
		var raw = _slot_node[s]
		var home_raw = _slot_home_parent[s]
		if raw != null and is_instance_valid(raw) and raw is Node \
				and home_raw != null and is_instance_valid(home_raw) and home_raw is Node:
			var node: Node = raw
			var home: Node = home_raw
			if node.is_inside_tree() and home.is_inside_tree():
				_reparent_node(node, home)
		_slot_strayed[s] = 0


var _slot_skeleton := {}   # slot -> Skeleton3D (or null when searched and absent)
var _slot_bone_map := {}   # slot -> PackedInt32Array (controller bone i -> Skeleton3D bone idx)
var _slot_bone_names := {}   # slot -> the Array of names that map is of, one for each controller


func _find_slot_skeleton(node: Node) -> Skeleton3D:
	if node is Skeleton3D:
		return node as Skeleton3D
	for child in node.get_children():
		var found := _find_slot_skeleton(child)
		if found != null:
			return found
	return null


var _slot_rig := {}   # slot -> the Array of nodes its controller's bones are, in 2D, by their paths (null for one that isn't there)


# A 2D rig's bones are nodes under the animator's object. One the match put elsewhere since is where that has it
func _pose_2d(s: int, object: Node2D, names: Array, floats: PackedFloat32Array) -> void:
	var rig: Array = _slot_rig.get(s, [])
	if not is_same(_slot_bone_names.get(s), names):
		rig = names.map(func(path: Variant) -> Node: return object.get_node_or_null(NodePath(str(path))))
		_slot_rig[s] = rig
		_slot_bone_names[s] = names
	for i in mini(rig.size(), floats.size() / 10):
		if not is_instance_valid(rig[i]):   # freed, and made again since
			rig[i] = object.get_node_or_null(NodePath(str(names[i])))
		var node := rig[i] as Node2D
		if node == null:
			continue
		var own: int = _slot_of.get(node.get_instance_id(), -1)
		if own >= 0 and _slot_on_bone[own] == 0:
			continue
		var o := i * 10
		node.position = Vector2(floats[o], floats[o + 1])
		node.rotation = 2.0 * atan2(floats[o + 5], floats[o + 6])
		node.scale = Vector2(floats[o + 7], floats[o + 8])


func _apply_animator_poses(poses: Array) -> void:
	var i := 0
	var n := poses.size()
	while i + 2 < n:
		var s := int(poses[i])
		var bnames: Array = poses[i + 1]
		var floats: PackedFloat32Array = poses[i + 2]
		i += 3
		if s < 0 or s >= _slot_node.size():
			continue
		var raw = _slot_node[s]
		if raw == null or not is_instance_valid(raw) or not (raw is Node):
			continue
		_looks.came(s, raw as Node)
		if raw is Node2D:
			_pose_2d(s, raw as Node2D, bnames, floats)
			continue
		var skel: Skeleton3D = null
		if _slot_skeleton.has(s):
			var cached = _slot_skeleton[s]
			if cached != null and is_instance_valid(cached):
				skel = cached as Skeleton3D
			elif cached == null:
				continue
		if skel == null:
			skel = _find_slot_skeleton(raw as Node)
			_slot_skeleton[s] = skel
			_slot_bone_names.erase(s)
		if skel == null:
			continue
		var bcount := floats.size() / 10
		var bmap: PackedInt32Array = _slot_bone_map.get(s, PackedInt32Array())
		if not is_same(_slot_bone_names.get(s), bnames):   # a new skeleton, another controller or another build
			bmap = PackedInt32Array()
			bmap.resize(bcount)
			for bi in bcount:
				bmap[bi] = skel.find_bone(str(bnames[bi])) if bi < bnames.size() else -1
			_slot_bone_map[s] = bmap
			_slot_bone_names[s] = bnames
		if _shown_here and simulation._pose_skeleton(skel, bmap, floats):
			continue
		for bi in bcount:
			var si := bmap[bi] if bi < bmap.size() else -1
			if si < 0:
				continue
			var o := bi * 10
			skel.set_bone_pose_position(si, Vector3(floats[o], floats[o + 1], floats[o + 2]))
			skel.set_bone_pose_rotation(si, Quaternion(floats[o + 3], floats[o + 4], floats[o + 5], floats[o + 6]))
			skel.set_bone_pose_scale(si, Vector3(floats[o + 7], floats[o + 8], floats[o + 9]))


func _stop_local_animators(node: Node) -> void:
	var has_purr_anim := false
	for child in node.get_children():
		if child is PurrAnimator:
			has_purr_anim = true
			break
		var sc := child.get_script() as Script
		if sc != null and (sc.resource_path.ends_with("/purr_animator.gd") or sc.resource_path.ends_with("/PurrAnimator.cs")):
			has_purr_anim = true
			break
	if has_purr_anim:
		for child in node.get_children():
			if child is AnimationTree:
				(child as AnimationTree).active = false
			elif child is AnimationPlayer:
				(child as AnimationPlayer).stop()


# The RigidBody3Ds and RigidBody2Ds of a scene instantiated for the match: the match moves them, not Godot's physics.
# Also stops any AnimationTree/AnimationPlayer paired with a PurrAnimator so local playback doesn't fight the match.
func _freeze_bodies(node: Node) -> void:
	if node is RigidBody3D or node is RigidBody2D:
		_freeze(node)
	_stop_local_animators(node)
	for child in node.get_children():
		_freeze_bodies(child)


# A RigidBody3D or RigidBody2D the match moves
func _freeze(body: Node) -> void:
	if body is RigidBody2D:
		(body as RigidBody2D).freeze_mode = RigidBody2D.FREEZE_MODE_STATIC
		(body as RigidBody2D).freeze = true
		return
	var r := body as RigidBody3D
	r.axis_lock_linear_x = false
	r.axis_lock_linear_y = false
	r.axis_lock_linear_z = false
	r.axis_lock_angular_x = false
	r.axis_lock_angular_y = false
	r.axis_lock_angular_z = false
	r.freeze_mode = RigidBody3D.FREEZE_MODE_STATIC
	r.freeze = true


# A body's scale as the scene has it (godot.json's `scale`), which the node is placed with: Godot's physics writes a
# RigidBody3D's transform back with no scale now and then, so the node's own can't be read back (a 2D body's too). And
# whether a 2D node is on a bone (`on_bone`), which places it, and whether the match has one with no script (`placed`)
static func _keep_scale(node: Node, entry: Dictionary) -> void:
	if node != null and entry.get("on_bone", false):
		node.set_meta(&"purr_on_bone", true)
	if node != null and entry.get("placed", false):
		node.set_meta(&"purr_placed", true)
	var s: Array = entry.get("scale", [])
	if node != null and s.size() == 3:
		node.set_meta(&"purr_scale", Vector3(s[0], s[1], s[2]))
	elif node != null and s.size() == 2:
		node.set_meta(&"purr_scale", Vector2(s[0], s[1]))


# What a VehicleWheel3D's own basis has beside the turn the match gives it: its scale, and a side that's mirrored. The
# match turns a wheel about its x and hangs it along its y (PurrBuild._wheel). Kept, as the match moves the node after
static func _wheel_own(wheel: Node3D) -> Basis:
	if not wheel.has_meta(&"purr_wheel"):
		var b := wheel.transform.basis
		wheel.set_meta(&"purr_wheel", wheel_frame(b).transposed() * b)
	return wheel.get_meta(&"purr_wheel")


## The turn a VehicleWheel3D's basis stands for, as Godot reads one: it hangs along its y and turns about its x, whatever
## its scale is and whichever side is mirrored
static func wheel_frame(b: Basis) -> Basis:
	var up := b.y.normalized()
	var axle := (b.x - up * b.x.dot(up)).normalized()
	return Basis(axle, up, axle.cross(up))


# The `details` of waypoint_reached and link_reached, as Godot has them. Its regions aren't told of: their `owner` is null
func _details(fields: Dictionary) -> Dictionary:
	var over: Dictionary = fields.get("overLink", {})
	var link: bool = over.get("any", false)
	var owner := _node_of(over.link) if link else null
	var its := {"position": _convert_val(fields.position), "type": NavigationPathQueryResult3D.PATH_SEGMENT_TYPE_LINK if link else NavigationPathQueryResult3D.PATH_SEGMENT_TYPE_REGION,
		"rid": owner.get_rid() if owner is NavigationLink3D else RID(), "owner": owner}
	if link:
		its["link_entry_position"] = over.entry
		its["link_exit_position"] = over.exit
	return its


## The match's events that Godot's signals stand for: a script's own signal (Godot.Signals.<name>), and a body's
const SIGNALS := "Godot.Signals."
const VIEWS := "Godot.Views."
const BODY_SIGNALS := {"Box3D.Touched": "body_entered", "Box3D.Parted": "body_exited", "Box3D.JointBroke": "joint_broke",
	"Box2D.Touched": "body_entered", "Box2D.Parted": "body_exited"}
# ...and C#'s names of the physics' events. A Hit is C#'s alone, and shown only where a class hears one
const CSHARP_CONTACTS := {"Box2D.Touched": "Touched2D", "Box2D.Parted": "Parted2D", "Box2D.Hit": "Hit2D",
	"Box3D.Touched": "Touched", "Box3D.Parted": "Parted", "Box3D.Hit": "Hit"}
# What the match tells a node's PurrNavigationAgent3D, in GDScript or C#, as its signals
const AGENT_SIGNALS := {"Navigation.PathChanged": "path_changed", "Navigation.WaypointReached": "waypoint_reached", "Navigation.LinkReached": "link_reached",
	"Navigation.TargetReached": "target_reached", "Navigation.PathFinished": "navigation_finished"}
const CSHARP_AGENT := {"Navigation.PathChanged": "PathChanged", "Navigation.WaypointReached": "WaypointReached", "Navigation.LinkReached": "LinkReached",
	"Navigation.TargetReached": "TargetReached", "Navigation.PathFinished": "NavigationFinished"}
# ...and the one of its signals that is no event: what hears it in the match runs as a tick does (_hear_safe)
const AGENT_SAFE := "Navigation.VelocityComputed"
const WORLD_SIGNALS := {"PlayerJoined": "player_joined", "PlayerLeft": "player_left"}   # Simulated's
const ENTITY_SIGNALS := {"Spawned": "spawned", "Destroyed": "destroyed", "Shown": "shown", "Hidden": "hidden"}   # the simulated bases'


# The events the extension holds (_show_here), in order: it emits the signals of a GDScript node's itself, and gives back
# those before the next of these: C#'s whole, for its nodes to hear, and any other as view_step's
func _raise_held() -> void:
	while simulation != null:
		var heard: Array = simulation._next_events(_system_signals, _csharp_hears)
		if heard.is_empty():
			return
		if heard[0] is PackedInt32Array:
			_csharp_globals.call(&"_PurrHear", heard)
		else:
			_raise_step(heard)


func _raise_step(events: Array) -> void:
	var i := 0
	var n := events.size()
	while i < n:
		var ename: String = events[i]
		var flags: int = events[i + 1]
		var birth: int = events[i + 3]
		var lineage: int = events[i + 4]
		var target_slot: int = events[i + 5]
		var fields: Dictionary = events[i + 6]
		i += 7
		var predicted: bool = (flags & PurrPacket.HEARD_PREDICTED) != 0
		var verified: bool = (flags & PurrPacket.HEARD_VERIFIED) != 0
		if ename.begins_with(VIEWS):
			_run_view(ename, fields, predicted, verified)
			continue
		if ename.begins_with("PurrShown_") or ename.begins_with("PurrShownVerified_"):
			var want_ver := ename.begins_with("PurrShownVerified_")
			if (want_ver and verified) or (not want_ver and predicted):
				var shown_self = fields.get("self", {})
				var target_node := _node_of(shown_self)
				var pargs := []
				var ai := 0
				while fields.has("a%d" % ai):
					pargs.append(_convert_val(fields["a%d" % ai]))
					ai += 1
				if target_node != null:
					var played := false
					if target_node.has_method(&"_PurrPlayOnce"):
						played = bool(target_node.call(&"_PurrPlayOnce", int(fields.get("line", 0)), pargs))
					# A View(() => ...) of a C# SimulatedComponent child's, whose `self` is its node's entity (a plain
					# node's too): the one whose class has the line plays it
					for child in target_node.get_children():
						if not (child is Node3D or child is Node2D) and child.has_method(&"_PurrPlayOnce"):
							if bool(child.call(&"_PurrPlayOnce", int(fields.get("line", 0)), pargs)):
								played = true
					# The game was built from other scripts than the assembly Godot loaded: said once for each event
					if not played and not _shown_unplayed.has(ename):
						_shown_unplayed[ename] = true
						push_error("Purr: the game sent line %d of %s for %s, which has no such View. The C# scripts changed since the game or the C# solution was built. Build the solution (Build, at the editor's top right, or `dotnet build`), then run again." % [int(fields.get("line", 0)), ename, target_node.name])
				elif typeof(shown_self) == TYPE_DICTIONARY and int(shown_self.get("birth", 0)) == 0 and int(shown_self.get("lineage", 0)) == 0:
					# A static [ViewCall]'s names no entity: C#'s bridge finds the class that plays its number
					_dispatch_csharp_global(ename, {"line": int(fields.get("line", 0)), "args": pargs}, predicted, verified)
			continue
		if ename.begins_with("Changed<") and _system_signals.has(ename):
			var target = _slot_node[target_slot] if target_slot >= 0 and target_slot < _slot_node.size() else null
			var held := _data.signalled(ename)
			_hear_systems(ename, target, [_heard_value(held, 0, fields.get("old")), _heard_value(held, 1, fields.get("value"))], predicted, verified)
		if WORLD_SIGNALS.has(ename):
			if birth == 0 and lineage == 0:
				var who := [int(fields.get("player", 0))]
				if ename == "PlayerJoined":
					who.append(bool(fields.get("rejoined", false)))
				_emit_heard(Simulated._World.hub(), WORLD_SIGNALS[ename], who, predicted, verified)
				_dispatch_csharp_global(ename, fields, predicted, verified)
			continue
		if not _shared_spaces.is_empty():
			_emit_shared(ename, fields, predicted, verified)
		if birth == 0 and lineage == 0:
			# A destroyed body's side of Parted has no target. Contacts only go to their bodies.
			if CSHARP_CONTACTS.has(ename):
				continue
			if ename.begins_with("Changed<") and ename.ends_with(">"):
				var inner_g := ename.substr(8, ename.length() - 9)
				var gdot := inner_g.rfind(".")
				var gfield := inner_g.substr(gdot + 1) if gdot >= 0 else inner_g
				var gowner := inner_g.substr(0, gdot) if gdot >= 0 else ""
				var gns := gowner.rfind(".")
				if gns >= 0:
					gowner = gowner.substr(gns + 1)
				if gowner.ends_with("Statics"):
					gowner = gowner.substr(0, gowner.length() - 7)
				for raw in _slot_node:
					if raw != null and is_instance_valid(raw):
						_dispatch_gd_changed(raw, gfield, fields, predicted, verified, gowner)
			elif ename.begins_with(SIGNALS):
				var world_sig: String = ename.substr(SIGNALS.length())
				for bus in get_tree().root.get_children():
					if bus is SimulatedEvents and bus.has_signal(world_sig):
						_emit_heard(bus, world_sig, _signal_args(bus, world_sig, fields), predicted, verified)
			_dispatch_csharp_global(ename, fields, predicted, verified)
			continue
		if _csharp_match and not CSHARP_CONTACTS.has(ename) and not CSHARP_AGENT.has(ename) and _csharp() != null:
			_csharp().call(&"_PurrDispatchMatchEvent", ename, fields, predicted, verified)
		var heard = null
		if target_slot >= 0:
			if target_slot < _slot_node.size() and _slot_node[target_slot] != null:
				heard = _slot_node[target_slot]
			elif _leaving.has(target_slot):
				heard = _leaving[target_slot]
		if heard == null or not is_instance_valid(heard):
			continue
		var node: Node = heard
		var comps = _slot_comp_nodes[target_slot] if target_slot < _slot_comp_nodes.size() and _slot_comp_nodes[target_slot] != null else _leaving_comps.get(target_slot)
		var body_signal: String = BODY_SIGNALS.get(ename, "")
		var other := _node_of(fields.get("other", {})) if body_signal != "" else null
		var dispatch := node.has_method(&"_PurrDispatchEvent")
		var cs_name := ename
		var cs_fields := fields
		# Both packages call these Touched, Parted and Hit. Resolve Other once for C# and the Godot signal.
		if (dispatch or comps != null) and CSHARP_CONTACTS.has(ename):
			cs_name = CSHARP_CONTACTS[ename]
			if body_signal != "":
				cs_fields = {"Other": other, "Trigger": fields.get("sensor", false)}
			else:
				cs_fields = {"Other": _node_of(fields.get("other", {})), "Point": fields.get("point"), "Normal": fields.get("normal"), "Speed": fields.get("speed")}
		elif CSHARP_AGENT.has(ename):
			cs_name = CSHARP_AGENT[ename]
			cs_fields = {}
			if fields.has("position"):
				var said := _details(fields)
				for key: String in said:
					cs_fields[key.to_pascal_case()] = said[key]
		if dispatch:
			node.call(&"_PurrDispatchEvent", cs_name, cs_fields, predicted, verified)
		# ...and on its C# SimulatedComponent children, whose entity it is
		if comps != null:
			for comp in comps:
				if comp != null and is_instance_valid(comp) and comp.has_method(&"_PurrDispatchEvent"):
					comp.call(&"_PurrDispatchEvent", cs_name, cs_fields, predicted, verified)
		if ename.begins_with("Changed<") and ename.ends_with(">"):
			var inner_c := ename.substr(8, ename.length() - 9)
			var cdot := inner_c.rfind(".")
			var cfield := inner_c.substr(cdot + 1) if cdot >= 0 else inner_c
			var cowner := inner_c.substr(0, cdot) if cdot >= 0 else ""
			if not _class_scripts.has(cowner):   # (a .purr component's name has its namespace, and a C# class's hasn't)
				cowner = cowner.get_slice(".", cowner.get_slice_count(".") - 1)
			_dispatch_gd_changed(node, cfield, fields, predicted, verified, cowner)
			if comps != null:
				for comp in comps:   # a component's own field, which its own script asked to hear
					if comp != null and is_instance_valid(comp):
						_dispatch_gd_changed(comp, cfield, fields, predicted, verified, cowner)
			continue
		var sig := ""
		var args := []
		if AGENT_SIGNALS.has(ename):   # Its agent sends it, and a static function hears it by its node
			sig = AGENT_SIGNALS[ename]
			if fields.has("position"):
				args.append(_details(fields))
			if _system_signals.has("PurrNavigationAgent3D." + sig):
				_hear_systems("PurrNavigationAgent3D." + sig, node, args, predicted, verified)
			var agent := _agent_of(node)
			if agent != null:
				_emit_on(agent, sig if agent.has_signal(sig) else sig.to_pascal_case(), args, predicted, verified)
			continue
		if ENTITY_SIGNALS.has(ename):
			sig = ENTITY_SIGNALS[ename]
		elif ename.begins_with(SIGNALS):
			sig = ename.substr(SIGNALS.length())
			var of: Object = node
			if comps != null and not node.has_signal(sig):
				for comp in comps:
					if comp != null and is_instance_valid(comp) and comp.has_signal(sig):
						of = comp
			args = _signal_args(of, sig, fields)
		elif body_signal != "":
			sig = body_signal
			if ename == "Box3D.JointBroke":
				args = [other, _convert_val(fields.get("force", Vector3.ZERO)), _convert_val(fields.get("torque", Vector3.ZERO))]
			else:
				if other == null:
					continue
				args = [other]
		if sig == "":
			if comps != null:
				_emit_shared_to(node, comps, ename, fields, predicted, verified)
			continue
		if node.has_signal(sig):
			_emit_heard(node, sig, args, predicted, verified)
			continue
		# A component declares it, and the event is of the entity they're of
		if _system_signals.has(sig):
			_hear_systems(sig, node, args, predicted, verified)
		if comps != null:
			for comp in comps:
				if comp != null and is_instance_valid(comp) and comp.has_signal(sig):
					_emit_on(comp, sig, args, predicted, verified)


func _dispatch_gd_changed(node: Node, field_name: String, fields: Dictionary, predicted: bool, verified: bool, owner_class: String = "") -> void:
	if not node.has_meta(&"_purr_changed"):
		return
	if owner_class != "":
		var chain := _chain_of(node, "")
		if not (owner_class in chain):
			return
	var handlers: Array = node.get_meta(&"_purr_changed")
	for h in handlers:
		if h.field != field_name:
			continue
		if h.verified and not verified:
			continue
		if not h.verified and not predicted:
			continue
		var fn: Callable = h.fn
		if not fn.is_valid():
			continue
		var argc := fn.get_argument_count()
		var script: Script = _class_scripts.get(owner_class, node.get_script())
		var type: String = _data.held_by(script).get(field_name, "")   # a player's, with the script's own number for nobody
		var given := func(v) -> Variant: return _data.made(type, v) if type != "" else _convert_val(v)
		if argc == 0:
			fn.call()
		elif argc == 1:
			fn.call(given.call(fields.get("value")))
		else:
			fn.call(given.call(fields.get("old")), given.call(fields.get("value")))


## The game's C# that is no node's: its handlers of events no entity is named in, its static [ViewCall]s and the
## statics the match keeps. Asked through one object of the game's own assembly (csharp/PurrCSharpGlobals.cs), found
## once, so none of it waits on a simulated C# node being alive; null where the game has no C#.
const CSHARP_GLOBALS := "res://addons/purr/csharp/PurrCSharpGlobals.cs"
var _csharp_globals: Object
var _csharp_globals_found := false


func _is_cs_script(script: Script) -> bool:
	return script != null and script.is_class(&"CSharpScript")


func _csharp() -> Object:
	if not _csharp_globals_found:
		_csharp_globals_found = true
		if ClassDB.class_exists(&"CSharpScript") and ResourceLoader.exists(CSHARP_GLOBALS):
			var script := load(CSHARP_GLOBALS) as Script
			# A project with no C# of its own: can_instantiate says an error where its assembly has no such class
			if script != null and script.get_instance_base_type() != &"" and script.can_instantiate():
				_csharp_globals = script.new()
				_csharp_batch = _csharp_globals != null and _csharp_globals.has_method(&"_PurrApplyFields")
				_csharp_hears = _csharp_batch and _csharp_globals.has_method(&"_PurrHear")
				if _shown_here and simulation != null:
					simulation._events_untold()
	return _csharp_globals


func _dispatch_csharp_global(ename: String, fields: Dictionary, predicted: bool, verified: bool) -> void:
	var csharp := _csharp()
	if csharp != null:
		csharp.call(&"_PurrDispatchGlobalEvent", ename, fields, predicted, verified)


func _sync_csharp_statics(singletons: Dictionary) -> void:
	var csharp := _csharp()
	if csharp != null:
		csharp.call(&"_PurrSyncStatics", singletons)


func _run_view(ename: String, fields: Dictionary, predicted: bool, verified: bool) -> void:
	var script: GDScript = _views_alone.get(ename, _views_script)
	if script == null or not _views_meta.has(ename):
		return
	var info: Dictionary = _views_meta[ename]
	var want_verified: bool = bool(info.get("verified", false))
	if want_verified and not verified:
		return
	if not want_verified and not predicted:
		return
	var self_ent = fields.get("self", {})
	var has_self: bool = typeof(self_ent) == TYPE_DICTIONARY and (int(self_ent.get("birth", 0)) != 0 or int(self_ent.get("lineage", 0)) != 0)
	var node: Node = null if not has_self else _component_of(self_ent, info.component) if info.has("component") else _node_of(self_ent)
	if has_self and node == null:
		return
	var args := [node]
	var held: Dictionary = info.get("held", {})
	var lists: Dictionary = info.get("lists", {})
	for p: String in info.get("params", []):
		args.append(_data.made(held[p], fields.get(p)) if held.has(p) else _convert_val(fields.get(p)))
		if lists.has(p):
			args[-1] = _typed_as(node, lists[p], args[-1])
	script.callv(info.fn, args)


# A list or a dictionary with the type `on`'s variable `named` has: an `Array[int]` takes no plain one
static func _typed_as(on: Object, named: String, value: Variant) -> Variant:
	if typeof(on.get(named)) != typeof(value):
		return value
	var out = on.get(named).duplicate()
	out.assign(value)
	return out


func _convert_val(v):
	if typeof(v) == TYPE_DICTIONARY and v.size() == 2 and v.has("birth") and v.has("lineage"):
		return _node_of(v)
	if v is Array:
		var out := []
		out.resize(v.size())
		for idx in v.size():
			out[idx] = _convert_val(v[idx])
		return out
	if v is Dictionary:
		var out_d := {}
		for k in v:
			out_d[_convert_val(k)] = _convert_val(v[k])
		return out_d
	return v


# A value of a signal's or a change's, `at` its place there, for this machine's code: `held` is what `_data` makes of them
func _heard_value(held: Dictionary, at: int, v: Variant) -> Variant:
	var type: String = held.get(str(at), "")
	return _data.made(type, v) if type != "" else _convert_val(v)


# An event's values as the parameters of `on`'s signal. A handler's `Array[int]` takes no plain Array, and an event's list
# comes with no type, so it is given the one the signal declares. `of`: what `_data` knows the event as
func _signal_args(on: Object, sig: String, fields: Dictionary, of := sig) -> Array:
	var args := []
	var types = null
	var held := _data.signalled(of)
	for v in fields.values():
		var value = _heard_value(held, args.size(), v)
		if value is Array or value is Dictionary:
			if types == null:
				types = _signal_types(on, sig)
			var empty = types[args.size()] if args.size() < types.size() else null
			if typeof(empty) == typeof(value):
				var typed = empty.duplicate()
				typed.assign(value)
				value = typed
		args.append(value)
	return args


var _typed_signals := {}   # a script: by signal, for each parameter an empty container of its type, or null


func _signal_types(on: Object, sig: String) -> Array:
	var script = on.get_script()
	if not _typed_signals.has(script):
		_typed_signals[script] = {}
	var of: Dictionary = _typed_signals[script]
	if not of.has(sig):
		of[sig] = []
		for s in on.get_signal_list():
			if s.name == sig:
				of[sig] = s.args.map(_empty_of)
	return of[sig]


# An empty Array[T] or Dictionary[K, V] of the type a parameter declares, null for any other
func _empty_of(parameter: Dictionary) -> Variant:
	var hint: String = parameter.hint_string
	if parameter.type == TYPE_ARRAY and parameter.hint == PROPERTY_HINT_ARRAY_TYPE:
		var t := _type_named(hint)
		return Array([], t[0], t[1], t[2])
	if parameter.type == TYPE_DICTIONARY and parameter.hint == PROPERTY_HINT_DICTIONARY_TYPE:
		var k := _type_named(hint.get_slice(";", 0))
		var v := _type_named(hint.get_slice(";", 1))
		return Dictionary({}, k[0], k[1], k[2], v[0], v[1], v[2])
	return null


# A type by its name as Godot lists it: [type, class, script]
func _type_named(called: String) -> Array:
	for t in range(1, TYPE_MAX):
		if t != TYPE_OBJECT and type_string(t) == called:
			return [t, &"", null]
	if ClassDB.class_exists(called):
		return [TYPE_OBJECT, StringName(called), null]
	var script: Script = _class_scripts.get(called)
	if script == null:
		for c in ProjectSettings.get_global_class_list():
			if c["class"] == called:
				script = load(c.path)
		if script == null and ResourceLoader.exists(called, "Script"):   # one with no class_name, by its path
			script = load(called)
	if script != null:
		return [TYPE_OBJECT, script.get_instance_base_type(), script]
	return [TYPE_INT, &"", null]   # an enum, whose values are ints


# An event's copies, as heard: the predicted one on `on`'s signal, the verified one on its verified copy, if asked for
func _hear_systems(sig: String, on: Object, args: Array, predicted: bool, verified: bool) -> void:
	var slots: Dictionary = _system_signals[sig]
	if on != null:
		if slots.has(on):
			_call_systems(slots[on], args, predicted, verified, sig.begins_with("Changed<"))
	else:
		for slot in slots:
			if slot is int:
				_call_systems(slots[slot], args, predicted, verified, sig.begins_with("Changed<"))


# Each with as many of the event's values as it takes: the first of them, or of a change the last, what the field became
func _call_systems(handlers: Array, args: Array, predicted: bool, verified: bool, changed: bool) -> void:
	for handler in handlers:
		if (verified if handler[1] else predicted):
			var count := int(handler[2])
			handler[0].callv(args if count == args.size() else args.slice(args.size() - count) if changed else args.slice(0, count))


# How each agent's node is to go, told every frame to what hears it here: a plain script, a `@local` function, a static one
func _hear_safe() -> void:
	var by_node: Dictionary = _system_signals.get("PurrNavigationAgent3D.velocity_computed", {})
	for agent: Node in get_tree().get_nodes_in_group(&"_purr_agents"):
		var sig := &"velocity_computed" if agent.has_signal(&"velocity_computed") else &"VelocityComputed"
		var node := agent.get_parent()
		if not _csharp_safe and not agent.has_connections(sig) and not by_node.has(node):
			continue
		var safe = _agents.safe(agent)
		if safe == null:
			continue
		if by_node.has(node):
			_call_systems(by_node[node], [safe], true, false, false)
		agent.emit_signal(sig, safe)
		if _csharp_safe:
			var comps = _slot_comp_nodes[_slot_of[node.get_instance_id()]]
			for heard: Variant in [node] + (comps if comps != null else []):
				if is_instance_valid(heard) and heard.has_method(&"_PurrDispatchEvent"):
					heard.call(&"_PurrDispatchEvent", "VelocityComputed", {"SafeVelocity": safe}, true, false)


func _emit_heard(on: Object, sig: String, args: Array, predicted: bool, verified: bool) -> void:
	if _system_signals.has(sig):
		_hear_systems(sig, on if on is Node and not on is SimulatedEvents else null, args, predicted, verified)
	_emit_on(on, sig, args, predicted, verified)


func _emit_on(on: Object, sig: String, args: Array, predicted: bool, verified: bool) -> void:
	if predicted:
		on.callv("emit_signal", [sig] + args)
	if verified:
		var copies := Simulated._World.verified_if_any(on)
		if copies != null and copies.has_user_signal(sig):
			copies.callv("emit_signal", [sig] + args)


func _node_of_ids(birth: int, lineage: int) -> Node:
	var key := "%d:%d" % [birth, lineage]
	var node = _by_entity.get(key)
	if node == null:
		node = _leaving_by_entity.get(key)
	return node if node != null and is_instance_valid(node) else null


# The entity a node shows, {} for one that isn't in the match
func _entity_of_node(node: Node) -> Dictionary:
	if "entity" in node and typeof(node.entity) == TYPE_DICTIONARY:
		return node.entity
	var key: Variant = _by_entity.find_key(node)   # C#'s
	return {} if key == null else {"birth": key.get_slice(":", 0).to_int(), "lineage": key.get_slice(":", 1).to_int()}


# The slot of a node in the match, or of the one a SimulatedComponent is under: -1 for none
func _slot_with(node: Node) -> int:
	var s: int = _slot_of.get(node.get_instance_id(), -1)
	var up := node.get_parent()
	while s < 0 and up != null:
		s = _slot_of.get(up.get_instance_id(), -1)
		if s >= 0 and (_slot_comp_nodes[s] == null or not node in _slot_comp_nodes[s]):
			return -1
		up = up.get_parent()
	return s


# A node's variables that the running game has, for the editor's Inspector (purr_inspected.gd): by name, [the class whose it
# is, the place of the type that holds it in the schema, whether it's the match's]. A C# [Local] field is this machine's
func _game_fields(node: Node) -> Dictionary:
	var out := {}
	var s := _slot_with(node) if schema != null else -1
	for cls: String in _chain_of(node, "") if s >= 0 else []:
		var on = _slot_components[s].get(StringName(cls), _slot_node[s]) if _slot_components[s] != null else _slot_node[s]
		if not is_same(on, node):
			continue
		var place := schema.type_named(cls)
		for at: int in [place, int(schema.type_at(place).get("local", -1))]:
			for field: Dictionary in schema.type_at(at).get("fields", []):
				var name := StringName(field.name)
				if name in node and not _lacks(cls, name) and not out.has(name):
					out[name] = [cls, at, at == place]
	return out


# Has the game take what a variable of a node was given: "", or why it doesn't
func _change_field(node: Node, field: StringName, v: Variant) -> String:
	var its: Array = _game_fields(node)[field]
	var ids := _slot_key[_slot_with(node)].split(":")
	var type: String = _data.held_by(node.get_script()).get(field, "")
	return simulation._change_field(int(ids[0]), int(ids[1]), its[1], String(field), [_data._with_nobody(type, _to_match(v))])


# A value of Godot's as the match has it: a node as its entity
func _to_match(v: Variant) -> Variant:
	if v is Array:
		return Array(v).map(_to_match)
	if v is Dictionary:
		var out := {}
		for k in v:
			out[_to_match(k)] = _to_match(v[k])
		return out
	if v is Node:
		return _entity_of_node(v if _slot_of.has(v.get_instance_id()) else v.get_parent())
	return PurrData.values_of(v)


# Gives a variable of a node what the match has of it
func _show_again(node: Node, field: StringName) -> void:
	var its: Array = _game_fields(node).get(field, []) if node != null else []
	if its.is_empty():
		return
	var s := _slot_with(node)
	var ids := _slot_key[s].split(":")
	var now: Array = simulation._shown_field(int(ids[0]), int(ids[1]), schema.type_named(its[0]), String(field))
	if not now.is_empty():
		_write_changes([s, StringName(its[0]), field, now[0]])


func _node_of(e) -> Node:
	if typeof(e) != TYPE_DICTIONARY or not e.has("birth"):
		return null
	return _node_of_ids(int(e.birth), int(e.lineage))


# The SimulatedComponent of the class `cls` that a value of the match names, whose entity is that of the node it's under
func _component_of(e: Variant, cls: StringName) -> Node:
	var node := _node_of(e)
	var s: int = _slot_of.get(node.get_instance_id(), -1) if node != null else -1
	if s >= 0 and _slot_components[s] != null and is_instance_valid(_slot_components[s].get(cls)):
		return _slot_components[s][cls]
	for child in node.get_children() if node != null else []:   # (one that left the match has no slot)
		if child is SimulatedComponent and String(cls) in _chain_of(child, ""):
			return child
	return null


var _chains := {}   # a script: the class names of it and its ancestors


# The classes a node's components are named for: its script's and those it extends
func _chain_of(node: Node, cls: String) -> Array:
	var script := node.get_script() as Script
	if script == null:
		return [cls] if cls != "" else []
	if not _chains.has(script):
		var names := []
		var s := script
		while s:
			var cname := PurrSchema.class_of(s)
			if cname != "" and not (cname in names):
				names.append(cname)
			if cname != "":
				_class_scripts[cname] = s
			s = s.get_base_script()
		if cls != "" and not (cls in names):
			names.insert(0, cls)
		_chains[script] = names
	return _chains[script]


func _object_props_of(script: Script) -> Dictionary:
	if not _object_props.has(script):
		var objects := {}
		if script:
			for p in script.get_script_property_list():
				if p.type == TYPE_OBJECT:
					objects[StringName(p.name)] = p.class_name
					objects[p.name] = p.class_name
				elif p.type == TYPE_ARRAY and p.hint_string.get_slice(":", p.hint_string.get_slice_count(":") - 1) == "PackedScene":
					objects[StringName(p.name)] = "PackedScene"
					objects[p.name] = "PackedScene"
		_object_props[script] = objects
	return _object_props[script]


# What the match has of a collision shape: whether it's disabled and where it is, its node's, and how large, its Shape's
func _show_shape(node: Node, fname: StringName, v) -> void:
	if fname == &"disabled" or fname == &"position":
		node.set(fname, v)
	elif node.shape != null and fname in node.shape and node.shape.get(fname) != v:
		node.shape.set(fname, v)


## What the match has of a link (Navigation.LinkInfo) by a NavigationLink3D's own names
const LINK_MEMBERS := {"enabled": "enabled", "bothWays": "bidirectional", "mask": "navigation_layers", "start": "start_position", "end": "end_position",
	"entering": "enter_cost", "cost": "travel_cost"}


# What the match has of an obstacle (Godot.NavigationObstacle), a region that code switches (Godot.NavigationRegion), a link
# (Navigation.Link) or a TileMapLayer (Godot.TileMapLayer), on the node's own members. C#'s come here too (PurrGodotBridge.Ground)
func _show_ground(node: Node, fname: StringName, v) -> void:
	var its: Dictionary = _convert_val(v) if fname == &"shape" else {fname: v} if fname in [&"enabled", &"collision_enabled", &"navigation_layers", &"process_mode"] else {}
	if fname == &"info":
		for name: String in LINK_MEMBERS:
			its[LINK_MEMBERS[name]] = v[name]
	for name in its:
		var value = PackedVector3Array(its[name]) if name == "vertices" else its[name] & 0xFFFFFFFF if its[name] is int else its[name]
		if node.get(name) != value:
			node.set(name, value)


static func _is_ground(node: Object) -> bool:
	return node is NavigationObstacle3D or node is NavigationRegion3D or node is NavigationLink3D or node is TileMapLayer


func _write_field(node: Object, fname: StringName, v) -> void:
	if _is_ground(node):
		_show_ground(node, fname, v)
		return
	if (node is CollisionShape3D or node is CollisionShape2D) and node.get_script() == null:
		_show_shape(node, fname, v)
		return
	if node.has_method(&"_PurrSetField"):
		var vt := typeof(v)
		if vt == TYPE_DICTIONARY and v.size() == 2 and v.has("birth") and v.has("lineage"):
			node.call(&"_PurrSetEntityField", String(fname), int(v.birth), int(v.lineage), _node_of(v))
		else:
			node.call(&"_PurrSetField", String(fname), _convert_val(v) if vt == TYPE_DICTIONARY or vt == TYPE_ARRAY else v)
		return
	var held := _data.held_by(node.get_script())
	if held.has(fname):
		node.set(fname, _data.made(held[fname], v, node.get(fname)))
		return
	var objects := _object_props_of(node.get_script())
	if objects.has(fname):
		if typeof(v) == TYPE_DICTIONARY and v.has("birth"):
			var named = _by_entity.get("%d:%d" % [v.birth, v.lineage])
			# A field that holds a collision shape's Shape is that node in the match
			if (named is CollisionShape3D or named is CollisionShape2D) and not named.is_class(objects[fname]):
				named = named.shape if named.shape != null and named.shape.is_class(objects[fname]) else null
			node.set(fname, named)
		return
	if typeof(v) >= TYPE_PACKED_BYTE_ARRAY:
		_write_packed(node, fname, v)
		return
	if v is Array:
		var cur = node.get(fname)
		if cur is Array:
			cur.assign(_convert_val(v))
			return
	if v is Dictionary:
		var cur_d = node.get(fname)
		if cur_d is Dictionary:
			cur_d.assign(_convert_val(v))
			return
	node.set(fname, v)


# A list of numbers, vectors or colors, which comes as the packed array of its elements: set whole where the field is
# one, and as the Array any other field has
func _write_packed(on: Object, fname: StringName, v) -> void:
	var cur = on.get(fname)
	if cur is Array:
		cur.assign(v)
	else:
		on.set(fname, v if typeof(cur) == typeof(v) else Array(v))


func _write_script_static(script: Script, fname: StringName, v) -> void:
	var held := _data.held_by(script)
	if held.has(fname):
		script.set(fname, _data.made(held[fname], v, script.get(fname)))
		return
	if typeof(v) >= TYPE_PACKED_BYTE_ARRAY:
		_write_packed(script, fname, v)
		return
	if v is Array:
		var cur = script.get(fname)
		if cur is Array:
			cur.assign(_convert_val(v))
			return
	if v is Dictionary:
		var cur_d = script.get(fname)
		if cur_d is Dictionary:
			cur_d.assign(_convert_val(v))
			return
	script.set(fname, _convert_val(v))


## Sends a pre-resolved command by its Purr name and entity identity (used by C# PurrGodotBridge)
func command_raw(cmd_name: String, birth: int, lineage: int, values: Array = []) -> bool:
	if simulation == null or schema == null:
		push_error("Purr: can't send `%s`. The game isn't running: %s" % [cmd_name, error if error != "" else "it hasn't started yet"])
		return false
	var sent: Variant = _resources.sent(schema.type_at(schema.type_named(cmd_name)).get("fields", []), values) if _resources.any() else values
	if sent == null:
		return false
	if not simulation.send_command(cmd_name, birth, lineage, sent):
		push_error(simulation.last_error())
		return false
	return true


# The player's input a script of this machine sets (C#'s Session.SetInput): its struct's name
# and its fields. The last one set is every tick's: kept here for a game still starting, and by the game itself after that,
# over a build swapped in too
var _given_inputs := {}  # The fields of each input set, by its name
var _input_names := {}   # An input's script: [its name in the game, its fields', those that are a TrackedTransform]
var _inputs_wait := {}   # Those the game hasn't had, as it's still starting: the object set last, null for C#'s
var _input_said := {}    # What was refused, each said once a build


## Sets what this player's input is from now on: an object of the script that extends `SimulatedInput`. Call it in a
## plain script's `_process`, as often as it changes. The last one set is every tick's, and a bool that was true for one
## frame is in the next tick. Its fields are copied, so you can keep one object and set it again. A field with
## `#@accumulate` is added to what was set of it since the last tick, and is 0 (or false) in your object after
## this. A game with several sets each on its own, and the others stay as they are.
##   Purr.set_input(aim)
## False, said once, where it isn't an input of the game's.
func set_input(input: SimulatedInput) -> bool:
	var script := (input.get_script() if input else null) as Script
	if script == null or script.resource_path.ends_with("/simulated_input.gd"):
		return _refuse_input("Purr: Purr.set_input needs an object of your own input: a script with `class_name Aim` and `extends SimulatedInput`, then `Purr.set_input(aim)`.")
	if not _input_names.has(script):
		var named := PackedStringArray()
		var tracked := {}   # (one never set is null, as a node is: told by its declaration)
		for p in script.get_script_property_list():
			if p.get("class_name", &"") == &"TrackedTransform":
				tracked[p.name] = true
			if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE and not p.name.begins_with("_"):
				named.append(p.name)
		_input_names[script] = [PurrSchema.class_of(script), named, tracked]
	var fields := {}
	for name in _input_names[script][1]:
		var v = input.get(name)
		if v is TrackedTransform:
			v = v.values()
		elif v == null and _input_names[script][2].has(name):
			continue   # Its default
		elif typeof(v) == TYPE_OBJECT:
			if v == null:
				v = {"birth": 0, "lineage": 0}
			elif v is Node and is_instance_valid(v) and "entity" in v and not v.entity.is_empty():
				v = v.entity
			else:
				return _refuse_input("Purr: can't set %s.%s: it holds a node that isn't in the match. Give it a simulated node, or null for none." % [_input_names[script][0], name])
		elif v == null:
			v = {"birth": 0, "lineage": 0}
		fields[name] = v
	var input_name: String = _input_names[script][0]
	if not input_raw(input_name, fields):
		return false
	if _inputs_wait.has(input_name):
		_inputs_wait[input_name] = input   # Nothing says yet which of its fields add up
	else:
		_no_movement(input_name, input)
	return true


const _STILL := {TYPE_BOOL: false, TYPE_INT: 0, TYPE_FLOAT: 0.0, TYPE_VECTOR2: Vector2.ZERO, TYPE_VECTOR2I: Vector2i.ZERO, TYPE_VECTOR3: Vector3.ZERO,
	TYPE_VECTOR3I: Vector3i.ZERO, TYPE_VECTOR4: Vector4.ZERO, TYPE_VECTOR4I: Vector4i.ZERO}


# How far something moved (`#@accumulate`) is in what was just set, so it's 0 in what's set or kept after it
func _no_movement(input_name: String, of: Variant) -> void:
	for name in schema.accumulates(input_name) if schema else PackedStringArray():
		var type := typeof(of.get(name))
		if _STILL.has(type):
			of.set(name, _STILL[type])


func _refuse_input(why: String) -> bool:
	if not _input_said.has(why):
		_input_said[why] = true
		push_error(why)
	return false


## Sets this player's input by its struct's name and its fields (used by C#'s Session.SetInput). False, said once, for
## one that isn't the game's input
func input_raw(input_name: String, fields: Dictionary) -> bool:
	_given_inputs[input_name] = fields
	return _give_input(input_name)


func _give_input(input_name: String) -> bool:
	var waited: Variant = _inputs_wait.get(input_name)
	if simulation == null or schema == null or not simulation.is_running():
		_inputs_wait[input_name] = waited
		return true
	if _inputs_wait.has(input_name):   # What moved while the game was starting is in none of its ticks
		_no_movement(input_name, _given_inputs[input_name])
		if waited != null:
			_no_movement(input_name, waited)
	var given: Dictionary = _given_inputs[input_name]
	if _resources.any():
		given = _resources.sent_named(schema.type_at(schema.input_named(input_name)).get("fields", []), given)
	var became: int = simulation.set_input(input_name, given)
	if became == 1:
		_inputs_wait[input_name] = waited
		return true
	_inputs_wait.erase(input_name)
	_no_movement(input_name, _given_inputs[input_name])
	return true if became == 0 else _refuse_input(simulation.last_error())


## Sends a simulated command to a node, with `values` as its parameters in order. Prefer `Simulated.send_command`.
func command(node: Node, method: StringName, values: Array = []) -> bool:
	if simulation == null or schema == null:
		push_error("Purr: can't send `%s`. The game isn't running: %s" % [method, error if error != "" else "it hasn't started yet"])
		return false
	if not ("entity" in node) or node.entity.is_empty():
		push_error("Purr: can't send %s's `%s`. The node isn't in the match yet." % [node.name, method])
		return false
	# The script's own command, or the nearest one it inherits (`extends Enemy`), or a .purr component's
	var script := node.get_script() as Script
	var cls: String = script.get_global_name() if script else ""
	var cmd_name := ""
	while script and cmd_name == "":
		var cname := PurrSchema.class_of(script)
		var shared: Dictionary = script.get_script_constant_map().get("_PURR_COMMANDS", {})
		var of := PurrSchema.node_component(script.resource_path)
		for candidate: String in ["%s_%s" % [cname, method], str(shared.get(String(method), "")), (of.get_basename() + "." if of.contains(".") else "") + method if of != "" else ""]:
			var type := schema.type_named(candidate) if candidate != "" else -1
			if type >= 0 and schema.type_at(type).get("kind", "") == "command":
				cmd_name = candidate
				break
		script = script.get_base_script()
	if cmd_name == "":
		push_error("Purr: %s has no command `%s`. Write `#@command @with_ownership` (its owner sends it) or `#@command @sender` (anyone does) on the line above it, then build again." % [cls, method])
		return false
	return _send(cmd_name, node.entity, _filled(node.get_script(), method, values), cls, method)


## Sends a command of a .purr file that no entity is sent, `Duel.restart`, by its namespace's class
func shared_command(space: Script, method: StringName, values: Array = []) -> bool:
	var cmd_name: String = space.get_script_constant_map().get("_PURR_COMMANDS", {}).get(String(method), "")
	if cmd_name == "":
		push_error("Purr: `%s` isn't a command. Simulated.send_command needs one: a function with #@command above it, or one of a .purr file's." % method)
		return false
	if simulation == null or schema == null:
		push_error("Purr: can't send `%s`. The game isn't running: %s" % [cmd_name, error if error != "" else "it hasn't started yet"])
		return false
	return _send(cmd_name, {"birth": 0, "lineage": 0}, _filled(space, method, values), cmd_name.get_basename(), method)


func _send(cmd_name: String, to: Dictionary, values: Array, cls: String, method: StringName) -> bool:
	var encoded_values := []
	encoded_values.resize(values.size())
	for i in values.size():
		var v = values[i]
		var enc = _encode_cmd_val(v, cls, method)
		if enc is Dictionary and enc.has("_purr_err"):
			return false
		encoded_values[i] = enc
	var type := schema.type_at(schema.type_named(cmd_name))
	if _resources.any():
		var sent: Variant = _resources.sent(type.get("fields", []), encoded_values)
		if sent == null:
			return false
		encoded_values = sent
	encoded_values = schema.with_nobody(type, encoded_values)
	if not simulation.send_command(cmd_name, to.birth, to.lineage, encoded_values):
		push_error(simulation.last_error())
		return false
	return true


# The values of a call, with what its function says of those left out at the end
static func _filled(script: Script, method: StringName, values: Array) -> Array:
	for m: Dictionary in script.get_script_method_list():
		if m.name == method:
			var least: int = m.args.size() - m.default_args.size()
			return values + m.default_args.slice(values.size() - least) if values.size() >= least and values.size() < m.args.size() else values
	return values


func _encode_cmd_val(v, cls: String, method: StringName):
	if v is Node:
		if "entity" in v and v.alive:
			return v.entity
		push_error("Purr: can't send %s's `%s` with %s. That node isn't in the match." % [cls, method, v.name])
		return {"_purr_err": true}
	if v is Array:
		var out := []
		out.resize(v.size())
		for j in v.size():
			var item = _encode_cmd_val(v[j], cls, method)
			if item is Dictionary and item.has("_purr_err"):
				return item
			out[j] = item
		return out
	if v is Resource:   # (its row's number, as _send has the command's fields for)
		return v
	if v is RefCounted and v.get_script() is GDScript:   # an object of a .purr struct, or of a data class
		var fields := {}
		for p: Dictionary in v.get_script().get_script_property_list():
			if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
				var item = _encode_cmd_val(v.get(p.name), cls, method)
				if item is Dictionary and item.has("_purr_err"):
					return item
				fields[p.name] = item
		return fields
	return v


func _reset_clock() -> void:
	_guest_frame_us = -1
	clock = {"time_scale": 1.0, "lost": 0.0, "missed": 0, "level_at": 0.0}


# What to delete when the project holds the addon's extension more than once (a copy unpacked into
# res://addons/purr/purr/, say): Godot loads both and refuses the second's classes, with an error for each. "" for one.
static func other_copies() -> String:
	var listed := FileAccess.get_file_as_string("res://.godot/extension_list.cfg").split("\n", false)
	var others := PackedStringArray()
	for path in listed:
		path = path.strip_edges()
		# (by its folder: a dedicated server's build brings every file a reached script names whole)
		if path.get_file() == "purr.gdextension" and path.get_base_dir() != "res://addons/purr":
			others.append(path.get_base_dir())
	if others.is_empty():
		return ""
	return ("Purr: the project holds the Cheetah addon more than once, so Godot loads its extension twice (the errors that " +
		"try to register PurrSimulation and its methods again). Keep res://addons/purr and delete %s, " +
		"then restart the editor.") % ", ".join(others)


# ---------------------------------------------------------------------------
# Workers: the game's `[Embed] local worker`s, long work on its worker threads that this machine's code waits for.
# GDScript's `Simulated.worker` and `Simulated.start_worker` (runtime/simulated_task.gd) and C#'s `[Worker]` methods
# start one here.

const WorkerQueue = _WorkerQueue
class _WorkerQueue extends RefCounted:
	var simulation: Object
	var independent := false

	func _pump() -> void:
		simulation.workers_frame()
		_finish_work()
		if _work_done.is_empty():
			Engine.get_main_loop().process_frame.disconnect(_pump)

	var _work_done := {}       # a work's number: what to call when it stops being pending (work_start)
	var _worker_places := {}   # a worker's name: its number in the running game, until another build of it is loaded


	## Whether the running game has the worker `worker` (the name its code has in the game: `<Class>_<function>`).
	func has_worker(worker: String) -> bool:
		return _worker_place(worker) >= 0


	func _worker_place(worker: String) -> int:
		if simulation == null or not simulation.is_running():
			return -1
		var place: int = _worker_places.get(worker, -1)
		if place < 0:
			place = simulation.worker(worker)
			if place >= 0:
				_worker_places[worker] = place
		return place


	## Starts the worker `worker` at `priority` (0 normal, 1 urgent, 2 background) with `values`, one for each of its
	## parameters in their order: the work's number, or 0 where the game has no such worker, or didn't take the values
	## (an error says which and why). `done.call(state, value)` is called once, in the frame the work stops being pending, after
	## that frame's ticks and before its views and handlers: 2 with what the worker returned, 3 with why the game refused
	## it, 4 where the game stopped (one built again starts it again). The work is ended by then.
	## `lists` is what a list it returned is given as: packed (-1; -2, C#'s, with a struct's lists of bools as bytes), an
	## Array (0), or an Array of that type.
	func work_start(worker: String, priority: int, values: Array, done: Callable, lists := -1) -> int:
		var place := _worker_place(worker)
		if place < 0:
			return 0
		var work: int = simulation.work(place, priority, values)
		if work != 0:
			_work_done[work] = [done, lists]
			if independent and not Engine.get_main_loop().process_frame.is_connected(_pump):
				Engine.get_main_loop().process_frame.connect(_pump)
		else:
			push_error(simulation.last_error())
		return work


	## Abandons `work`: its `done` is never called, and its worker's result is thrown away.
	func work_end(work: int) -> void:
		if _work_done.erase(work) and simulation != null:
			simulation.work_end(work)


	## Another priority (0 normal, 1 urgent, 2 background) for `work` while it waits for a thread.
	func work_priority(work: int, priority: int) -> void:
		if _work_done.has(work) and simulation != null:
			simulation.work_priority(work, priority)


	# Each work that stopped being pending since the last frame, said to what waits for it. Only called while something
	# does: a frame with no work asks the game nothing.
	func _finish_work() -> void:
		while simulation != null and not _work_done.is_empty():
			var work: int = simulation.work_next()
			if work == 0:
				return
			var waits = _work_done.get(work)
			var result: Array = simulation.work_result(work, waits[1] if waits != null else -1)
			simulation.work_end(work)
			if waits == null:
				continue
			_work_done.erase(work)
			var state := int(result[0])
			var done: Callable = waits[0]
			if done.is_valid():   # what waited may be gone with its node
				done.call(state if state == 2 or state == 3 else 4, result[1])


	# The game stopped: what still waits hears that its work was dropped
	func _drop_work() -> void:
		_worker_places.clear()
		var waiting := _work_done
		_work_done = {}
		for work in waiting:
			var done: Callable = waiting[work][0]
			if done.is_valid():
				done.call(4, null)


var _jobs := WorkerQueue.new()


func has_worker(worker: String) -> bool:
	_jobs.simulation = simulation
	return _jobs.has_worker(worker)


func work_start(worker: String, priority: int, values: Array, done: Callable, lists := -1) -> int:
	_jobs.simulation = simulation
	return _jobs.work_start(worker, priority, values, done, lists)


func work_end(work: int) -> void:
	_jobs.work_end(work)


func work_priority(work: int, priority: int) -> void:
	_jobs.work_priority(work, priority)


func _fail(why: String) -> void:
	error = why
	push_error(why)
	failed.emit(why)


func _process(delta: float) -> void:
	if _finder.listening():
		var heard := _finder.poll()
		for room: String in heard[0]:
			host_found.emit(room)
		for room: String in heard[1]:
			host_gone.emit(room)
	if simulation == null or not simulation.is_running():
		return
	PurrStarts.keep()
	if separate_thread and simulation.has_method("frame_begin"):
		_process_beside(delta)
		return
	if _stepping:   # Turned off with one on its way
		simulation.frame_ready(true)
		_stepping = false
		_frame_after(_step_shown, _step_poll_us)
		return
	var sampled := _frame_before(delta)
	# Where the match's ticks take long, this player's inputs go out before they run
	if _network and simulation.frame_first(sampled[0], sampled[1].x, sampled[1].y):
		_network.flush(simulation)
	simulation.frame(sampled[0], sampled[1].x, sampled[1].y)
	_frame_after(delta, sampled[2])


# separate_thread: this frame shows the step that ended, and _begin_step starts the next once every other node had its
# _process. One that isn't ready leaves what is shown as it is, until the match is STEP_BEHIND_MOST behind: that is waited for
const STEP_BEHIND_MOST := 0.1
var _stepping := false
var _step_owed := 0.0    # Seconds since the last step was started
var _step_shown := 0.0   # ...and since one was last shown
var _step_poll_us := -1
var _step_last: Node


func _process_beside(delta: float) -> void:
	if _step_last == null:
		_step_last = _StepLast.new()
		_step_last.runner = self
		add_child(_step_last, false, Node.INTERNAL_MODE_BACK)
	_step_owed += delta
	_step_shown += delta
	if not _stepping:
		return
	if not simulation.frame_ready(_step_owed > STEP_BEHIND_MOST):
		return
	_stepping = false
	var shown := _step_shown
	_step_shown = 0.0
	_frame_after(shown, _step_poll_us)
	if simulation != null and simulation.is_running():
		var _now := status   # Read once here, so asking for it later doesn't wait for the step


func _begin_step() -> void:
	if not separate_thread or simulation == null or not simulation.is_running():
		return
	if _stepping:   # What happens in this frame is the next step's
		_sample_actions(_console and _console.opened)
		_actions_kept = true
		return
	var sampled := _frame_before(_step_owed)
	_step_owed = 0.0
	_step_poll_us = sampled[2]
	_stepping = simulation.frame_begin(sampled[0], sampled[1].x, sampled[1].y)
	if not _stepping:   # No thread to be had
		simulation.frame(sampled[0], sampled[1].x, sampled[1].y)
		_step_shown = 0.0
		_frame_after(sampled[0], sampled[2])


class _StepLast extends Node:
	var runner: Node

	func _init() -> void:
		process_priority = 0x7FFFFFFF

	func _process(_delta: float) -> void:
		runner._begin_step()


# What a frame is given: [seconds, the screen's size, when a guest's network was read (-1 for none)]
func _frame_before(delta: float) -> Array:
	# On Web, WASM compiles asynchronously after open(); parse the schema once Purr.exports() becomes ready
	if schema == null:
		var late_schema: String = simulation.schema()
		if late_schema != "":
			schema = PurrSchema.parse(late_schema)
			if schema != null:
				_sync_view_want()
	# An autoload is ready before the main scene is there: find nodes and configure view_want before the first frame
	if _folder != "" and _scene_ready():
		_find_nodes(_folder)
		_folder = ""
		_sync_view_want()
	var want_all := (_nodes.is_empty() and _scenes.is_empty()) or frame_shown.get_connections().size() > 0
	if want_all != _want_all_last:
		_sync_view_want()
	_scene_changed_by_hand()
	_say_waits()
	var viewport := get_viewport()
	var size := viewport.get_visible_rect().size
	var mouse := viewport.get_mouse_position()
	_sample_camera(viewport, size)
	if not _action_reads.is_empty():
		_give_actions(_console and _console.opened)
	if _console and _console.opened:
		simulation.input_mouse(0, 0, 0, false)
		simulation.input_gamepad(false, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0)
	else:
		var held := int(Input.get_mouse_button_mask())
		_mouse_let_go &= held
		simulation.input_mouse(mouse.x, mouse.y, held & ~_mouse_let_go, Input.mouse_mode == Input.MOUSE_MODE_CAPTURED)
		if _screen_script != null:
			_sample_screen(viewport, mouse)
		_send_gamepad()
	for waiting in _inputs_wait.keys():
		_give_input(waiting)
	if _network:
		_network.before_frame(simulation)
	# A stall before this poll can be missing from Godot's delta or show up
	# capped in the next one. Date guest inputs at the actual network poll.
	var poll_us := Time.get_ticks_usec() if _guest_frame_us >= 0 else -1
	var seconds := (poll_us - _guest_frame_us) * 0.000001 if poll_us >= 0 else delta
	return [seconds, size, poll_us]


# A newer build taken in while the match plays has other numbers for its scenes where a scene file came or went before
# them, and the match's own were changed with it: what is shown is still of the same scene, so it stays the node it is
func _renumber() -> void:
	var data = JSON.parse_string(FileAccess.get_file_as_string(map_file(game_folder())))
	if typeof(data) != TYPE_DICTIONARY:
		return   # (_find_nodes says so)
	var scenes := PackedInt32Array()
	var parts := PackedInt32Array()
	var now := {}
	var built: Array = data.get("scenes", [])
	for i in built.size():
		now[built[i].path] = i
	for was in _scenes.size():
		var to: int = now.get(_scenes[was].path, -1)
		if to < 0:
			continue
		scenes.append_array([was, to])
		var places := {}
		var its: Array = built[to].get("parts", [])
		for i in its.size():
			places[its[i].path] = i
		for i in _scenes[was].parts.size():
			var place: int = places.get(_scenes[was].parts[i].path, -1)
			if place >= 0:
				parts.append_array([was * PART_SCENE + i, to * PART_SCENE + place])
	simulation._renumber(scenes, parts)


# A packet the game sends once this frame's datagrams went goes at the frame's end, not with the next one's. (A step that
# runs beside the frame has them until it ends)
var _flushes := false


func _flush_soon() -> void:
	if _network and not _flushes:
		_flushes = true
		_flush.call_deferred()


func _flush() -> void:
	_flushes = false
	if _network and not _stepping and simulation != null and simulation.is_running():
		_network.flush(simulation)


# What a frame left is taken and shown
func _frame_after(delta: float, poll_us: int) -> void:
	if _network:
		_network.after_frame(simulation)
	_authentication.frame()
	_status_dirty = true
	if not _left.is_empty():
		_find_lost()
	if simulation._rebuilt():
		_renumber()
	var step: Array = simulation.view_step()
	_animators.next_frame()
	_agents.next_frame()
	if step.is_empty() or not bool(step[0]):
		_fail(simulation.last_error())
		_packets.end()
		simulation.close()
		_jobs._drop_work()
		_end_asked()
		return
	if step[24]:
		_guest_frame_us = poll_us if poll_us >= 0 else Time.get_ticks_usec()
	else:
		_guest_frame_us = -1
	if step[19] != null:
		_drain_log_records(step[19])
	if not _jobs._work_done.is_empty():
		_jobs._finish_work()
	if packet == null:
		packet = PurrPacket.new()
	packet._set_header(simulation, schema, int(step[2]), int(step[3]), float(step[4]), bool(step[5]))
	if bool(step[1]):
		_apply_step(step)
	if not _asked_early.is_empty() and schema != null:
		var early := _asked_early
		_asked_early = []
		for one: Array in early:
			if one[3].is_valid():
				ask(one[0], one[1], one[2], one[3], one[4])
			else:
				request(one[0], one[1], one[2], one[4])
	if step[23]:
		_hear_session()
	_packets.frame()
	_hear_safe()
	for slot in _frame_views:
		for view in _frame_views[slot]:
			if view[1]:
				view[0].call(delta)
			else:
				view[0].call()
	if frame_shown.get_connections().size() > 0:
		frame_shown.emit(packet)
	if bool(step[7]):
		get_tree().quit()


# What became of this machine's session since the last frame, each thing once and in order (purr_embed_session_next)
func _hear_session() -> void:
	while simulation != null:   # What hears one may end the runner
		var told: Array = simulation.session_next()
		if told.is_empty():
			return
		match int(told[0]):
			_Told.CONNECTED:
				_count_match()
				connected.emit()
			_Told.DISCONNECTED:
				if not told[4]:   # Else an open was refused, and the match goes on with who is in it
					_match_counted = false
				disconnected.emit(told[1], told[2])
			_Told.ROOM:
				_count_match()
				room_changed.emit(told[2])
			_Told.JOINED:
				_count_match()
				player_joined.emit(told[1])
			_Told.LEFT: player_left.emit(told[1])
			_Told.HOST: host_changed.emit(told[1] != 0)
			_Told.ASKED:
				var heard: Callable = _asked.get(told[3], Callable())
				_asked.erase(told[3])
				if heard.is_valid():
					heard.call(told[4], told[1], told[2], told[5])


# The match this machine is in was told to the telemetry
var _match_counted := false


# Once a match, from when it has a room or others in it
func _count_match() -> void:
	if _match_counted:
		return
	var here := players.size()
	var transport := Telemetry.transport_of(godot_network, int(status.get("consensus", 0)), bool(status.get("server", false)), here, str(status.get("room", "")))
	if transport == "":
		return
	_match_counted = true
	Telemetry.connection(self, transport, here)


# The game stopped: what still waits for a request hears that
func _end_asked() -> void:
	var waiting := _asked.values()
	for one in _asked_early:
		waiting.append(one[3])
	_asked = {}
	_asked_early = []
	for heard: Callable in waiting:
		if heard.is_valid():
			heard.call(false, Session.Reason.FAILED, "This machine's game ended first.", "")


# The gamepad the match has: the first device Godot's joypad events came from, its axes raw (an action's deadzone is
# the match's to apply, as Godot's Input does) and its buttons as Godot numbers them. Taken from the events, as keys
# are, so a pad Godot's Input is handed (parse_input_event) counts as one plugged in
var _pad := -1
var _pad_axes := PackedFloat32Array([0, 0, 0, 0, 0, 0])
var _pad_buttons := 0
var _pad_sent := false
# The keys the match was told are down: Godot sends no release for a key let go in another window
var _keys_down := {}
# ...and the mouse's buttons that were held as the game lost the focus (Godot's mask), let go till they're pressed again
var _mouse_let_go := 0


func _send_gamepad() -> void:
	if _pad < 0:
		if _pad_sent:
			simulation.input_gamepad(false, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0)
			_pad_sent = false
		return
	simulation.input_gamepad(true, _pad_axes[0], _pad_axes[1], _pad_axes[2], _pad_axes[3], _pad_axes[4], _pad_axes[5], _pad_buttons)
	_pad_sent = true


func _joypad(event: InputEvent) -> bool:
	var motion := event as InputEventJoypadMotion
	var button := event as InputEventJoypadButton
	if motion == null and button == null:
		return false
	if _pad < 0:
		_pad = event.device
	if event.device != _pad:
		return true
	if motion and motion.axis >= 0 and motion.axis < _pad_axes.size():
		_pad_axes[motion.axis] = motion.axis_value
	elif button and button.button_index >= 0 and button.button_index < 32:
		if button.pressed:
			if not _pad_buttons & 1 << button.button_index:
				simulation.input_pad_press(button.button_index)
			_pad_buttons |= 1 << button.button_index
		else:
			_pad_buttons &= ~(1 << button.button_index)
	return true


func _pad_connection(device: int, connected: bool) -> void:
	if not connected and device == _pad:
		_pad = -1
		_pad_axes = PackedFloat32Array([0, 0, 0, 0, 0, 0])
		_pad_buttons = 0


## The keys the match holds down, as [physical keycode, location] pairs.
func held_keys() -> Array:
	return _keys_down.keys()


var _console: Variant
var _console_key := console_key()
var _console_opening := false   # The press that opened the console isn't let go yet: its repeats aren't typed


# A key the console types or edits with only opens it, and Esc closes it then
static func _closes_console(key: int) -> bool:
	return key in [KEY_QUOTELEFT, KEY_INSERT, KEY_PAGEUP, KEY_PAGEDOWN] or (key >= KEY_F1 and key <= KEY_F35)


func _input(event: InputEvent) -> void:
	if simulation == null:
		return
	if OS.is_debug_build() and event is InputEventKey:
		var stroke := event as InputEventKey
		var opener := _console_key != KEY_NONE and stroke.physical_keycode == _console_key
		if opener and _console_opening:
			_console_opening = stroke.echo
			if stroke.echo:
				get_viewport().set_input_as_handled()
				return
		var toggle: bool = opener and stroke.pressed and not stroke.echo and (not _console or not _console.opened or _closes_console(_console_key))
		var shortcut := stroke.physical_keycode >= KEY_F1 and stroke.physical_keycode <= KEY_F12 and stroke.pressed
		if not _console and (toggle or (shortcut and FileAccess.file_exists("user://cheetah-console-v1.txt"))):
			_console = load("res://addons/purr/runtime/dev_console.gd").new()
			add_child(_console)
			_console.setup(simulation, _console_key)
		if shortcut and not opener and _console and not _console.opened and _console.shortcut(stroke):
			get_viewport().set_input_as_handled()
			return
		if toggle:
			_console.toggle()
			_console_opening = _console.opened
			for held: Array in _keys_down:
				simulation.input_key(held[0], held[1], false)
			_keys_down.clear()
			get_viewport().set_input_as_handled()
			return
	if _console and _console.opened:
		if _console.call("capture", event):
			get_viewport().set_input_as_handled()
		return
	if _joypad(event):
		return
	var key := event as InputEventKey
	if key:
		if not key.echo and simulation.input_key(key.physical_keycode, key.location, key.pressed):
			if key.pressed:
				_keys_down[[key.physical_keycode, key.location]] = true
			else:
				_keys_down.erase([key.physical_keycode, key.location])
		if key.pressed and key.unicode > 0:
			simulation.input_text(key.unicode)
		return
	var motion := event as InputEventMouseMotion
	if motion:
		simulation.input_motion(motion.relative.x, motion.relative.y, 0, 0)
		return
	var button := event as InputEventMouseButton
	if button and button.pressed:
		match button.button_index:
			MOUSE_BUTTON_WHEEL_UP: simulation.input_motion(0, 0, 0, button.factor if button.factor > 0 else 1.0)
			MOUSE_BUTTON_WHEEL_DOWN: simulation.input_motion(0, 0, 0, -(button.factor if button.factor > 0 else 1.0))
			MOUSE_BUTTON_WHEEL_LEFT: simulation.input_motion(0, 0, -(button.factor if button.factor > 0 else 1.0), 0)
			MOUSE_BUTTON_WHEEL_RIGHT: simulation.input_motion(0, 0, button.factor if button.factor > 0 else 1.0, 0)
			_:
				_mouse_let_go &= ~(1 << (button.button_index - 1))
				simulation.input_mouse_press(button.button_index)


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_FOCUS_OUT or what == NOTIFICATION_WM_WINDOW_FOCUS_OUT: # A web page sends the second
		# What is let go in another window never says so here: let go of every key and button the match holds
		if simulation != null:
			for key: Array in _keys_down:
				simulation.input_key(key[0], key[1], false)
		_keys_down.clear()
		_mouse_let_go = Input.get_mouse_button_mask()
		_pad_buttons = 0
	elif what == NOTIFICATION_APPLICATION_PAUSED or what == NOTIFICATION_APPLICATION_RESUMED:
		if simulation != null:
			simulation.background(what == NOTIFICATION_APPLICATION_PAUSED)
	elif what == NOTIFICATION_PREDELETE:
		if _csharp_globals != null:
			if _csharp_batch:
				_csharp_globals.call(&"_PurrClearSlots")
			_csharp_globals.call(&"_PurrDrainFinalizers")
		_packets.free()
		_restore_authored_nodes()
		if simulation != null and EngineDebugger.has_profiler(PurrProfile.NAME):   # (a second runner, refused, has none of its own)
			EngineDebugger.unregister_profiler(PurrProfile.NAME)
			EngineDebugger.unregister_message_capture(PurrProfile.NAME)
		if _monitors:
			_monitors.remove()
		_finder.stop()
		if _network:
			_network.close()
		_jobs._work_done.clear()   # the game is going with the runner: nothing that waits for a worker is run again
		if simulation != null:
			simulation.close()
			simulation.free()
			simulation = null
		_reset_clock()


## Reads the live match clock for Godot C# plain code (`PurrGodotBridge`).
func match_clock_value(which: String) -> Variant:
	match which:
		"time_scale": return Match.time_scale
		"delta_time": return Match.delta_time
		"fixed_delta_time", "unscaled_delta_time", "dt": return Match.fixed_delta_time
		"time": return Match.time
		"fixed_time": return Match.fixed_time
		"unscaled_time", "t": return Match.unscaled_time
		"time_since_level_load": return Match.time_since_level_load
		"tick": return Match.tick
	return 0.0


## A request of local code's Session: start, join a room, open the match to others, leave. False where it does nothing,
## which the match says itself, as a warning with what to do
func request(kind: Request, text := "", number := 0, scene := "") -> bool:
	if _too_early():
		_asked_early.append([kind, text, number, Callable(), scene])
		return true
	var problem := _select_scene(kind, scene)
	if problem != "":
		push_error(problem)
		return false
	return _request(kind, text, number) != 0


## The same, and `told.call(ok, reason, message, room)` once it's known how it went: what Session.join_async waits for, and
## C#'s. A request that does nothing is told at once.
func ask(kind: Request, text: String, number: int, told: Callable, scene := "") -> void:
	if kind != Request.OPEN and text.strip_edges() == "":
		told.call(false, Session.Reason.FAILED, "Enter the match's code." if kind == Request.JOIN else "Enter the match's address.", "")
		return
	if _too_early():
		_asked_early.append([kind, text, number, told, scene])
		return
	var problem := _select_scene(kind, scene)
	if problem != "":
		told.call(false, Session.Reason.FAILED, problem, "")
		return
	var asked := _request(kind, text, number)
	if asked != 0:
		_asked[asked] = told
		return
	var why: String = simulation.last_error() if simulation != null and simulation.is_running() else error
	told.call(false, Session.Reason.FAILED, why.trim_prefix("Purr: ") if why != "" else "The game hasn't started yet.", "")


func _select_scene(kind: Request, scene: String) -> String:
	if kind not in [Request.START, Request.OPEN, Request.JOIN, Request.CONNECT]:
		return ""
	if _menu_paths.is_empty() and scene == "":
		return ""
	var level := _menu_paths.find(scene) if scene != "" else maxi(1, _level)
	if level < 1:
		return "Purr: %s isn't a gameplay scene in this build. Save the scene with simulated nodes and rebuild." % scene
	if simulation == null or not simulation.has_method("menu_level"):
		return "Purr: update the Cheetah extension to start from a menu."
	simulation.menu_level(level)
	return ""


# Whether the game is still to run: its autoload isn't ready, as in the _initialize of a script run with --script and in
# an autoload above it, or it's a page whose program is on its way. What is asked then is done as it runs
func _too_early() -> bool:
	return schema == null and error == "" and (simulation == null or simulation.is_running() or not _menu_paths.is_empty())


# A request's number, which session_next says how it went by: 0 where it does nothing
func _request(kind: Request, text: String, number: int) -> int:
	if simulation == null or not simulation.is_running():
		push_error("Purr: the game isn't running, so this did nothing: %s" % (error if error != "" else "it hasn't started yet"))
		return 0
	var here: Dictionary = simulation.status()
	var asked: int = simulation.request(kind, text, number)
	if asked == 0:
		return 0
	# The match this game runs with no player of its own is one it can join, by its room or by this computer's own address
	# (purr_run_joins_own): it hosts on, under the room it has. Any other it joins has it leave that one
	var hosts_on: bool = here.get("server", false) and here.get("open", false) and here.get("player", 0) == 0 and (
			(kind == Request.JOIN and text.nocasecmp_to(here.get("room", "")) == 0)
			or (kind == Request.CONNECT and simulation.status().get("server", false)))
	if kind in [Request.START, Request.JOIN, Request.CONNECT, Request.LEAVE, Request.CLOSE, Request.END] and not hosts_on:
		PurrStarts.left()
	if kind == Request.JOIN and not hosts_on:
		_joined_room = text
	elif kind == Request.START or kind == Request.CONNECT or kind == Request.LEAVE or kind == Request.END:
		_joined_room = ""
	if kind == Request.LEAVE or kind == Request.START:
		_status_dirty = true # Session.leave can follow a read of the guest's status in this frame.
	return asked


## Everyone in the match this machine is in, lowest number first, as player_joined and player_left tell of them.
var players: Array[int]:
	get:
		var here: Array[int] = []
		if simulation != null and simulation.is_running():
			while true:
				var player: int = simulation.player_at(here.size())
				if player == 0:
					break
				here.append(player)
		return here


## Turns the desync check on or off.
func set_desync_check(on: bool) -> void:
	if simulation != null:
		simulation.desync_check(on)


## Saves the host's world in memory, including solo play. Returns an empty array on a guest or on failure.
func save_checkpoint() -> PackedByteArray:
	if simulation == null:
		return PackedByteArray()
	var saved: PackedByteArray = simulation.save_checkpoint()
	if saved.is_empty():
		push_warning(simulation.last_error())
	return saved


## Restores the match from the bytes of `save_checkpoint()`. Works after code changes too.
func load_checkpoint(bytes: PackedByteArray) -> bool:
	if simulation == null:
		return false
	var loaded: bool = simulation.load_checkpoint(bytes)
	if loaded:
		_saved_loaded = true
	else:
		push_warning(simulation.last_error())
	return loaded


## Keeps the last `seconds` of ticks for time travel and recording. 0 turns it off.
func set_time_travel(seconds: float) -> void:
	if simulation != null:
		simulation.travel_keep(seconds)


## Pauses the match or recording, to look at earlier ticks.
func pause() -> bool:
	return simulation != null and simulation.pause(true)


## Resumes the match from its latest tick, or the recording.
func resume() -> bool:
	return simulation != null and simulation.pause(false)


## While paused, moves one tick forward.
func step() -> bool:
	return simulation != null and simulation.step_tick()


## While paused or replaying, shows the world after `tick` ticks.
func show_tick(tick: int) -> bool:
	return simulation != null and simulation.show_tick(tick)


## While paused on an earlier tick, continues the match from there.
func continue_from_here() -> bool:
	return simulation != null and simulation.continue_from_here()


## Returns the match recording (`.purrrec`), or nothing if there is none.
func recording() -> PackedByteArray:
	return simulation.recording() if simulation != null else PackedByteArray()


## Saves the match recording to `path` (e.g. `user://match.purrrec`).
func save_recording(path: String) -> bool:
	var bytes := recording()
	if bytes.is_empty():
		return false
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		return false
	f.store_buffer(bytes)
	return true


## Replays a `.purrrec` recording from its first tick, paused.
func replay(bytes: PackedByteArray) -> bool:
	return simulation != null and simulation.replay(bytes)


## Stops the replay and returns to the match.
func end_replay() -> void:
	if simulation != null:
		simulation.replay_end()


## The time travel state: `{ state, first, kept, last, shown, tick_rate, paused, replaying, playing, hash, ... }`.
func travel() -> Dictionary:
	return simulation.travel_status() if simulation != null else {}


## The full state at the shown tick, for debuggers and inspectors.
func inspect_packet() -> PackedByteArray:
	return simulation.inspect_packet() if simulation != null else PackedByteArray()


# An error of the game's code, said at its line in the scripts, which Godot's Errors opens: with no place where the
# build's map says nothing of it (an export's), or a package's own code said it
func _error_of(record: Dictionary, says: String) -> void:
	var at := {}
	if (record.file as String).ends_with("game.purr"):
		at = PurrLineMap.read(PurrLineMap.res_path(record.file) + ".map").at(record.line)
	if at.is_empty():
		push_error(says)
	else:
		simulation._error_at(says, at.file, at.line)


func _drain_log() -> void:
	_drain_log_records(simulation.take_log())


func _drain_log_records(records: Array) -> void:
	for record in records:
		var kind: int = record.kind
		var text: String = record.text
		var says := text if kind == Log.GAME or kind == Log.GAME_ERROR else "Purr: " + text.trim_prefix("purr: ")
		match int(record.weight):
			_Weight.LINE: print(says)
			_Weight.WARNING: push_warning(says)
			_Weight.ERROR: _error_of(record, says)
		if kind == Log.RELOADED or kind == Log.STARTED_OVER:
			_reset_clock()
			_jobs._worker_places.clear()   # another build numbers its workers anew
			Simulated._forget_workers()
			# A newer build swapped in while the game runs (a save in the editor builds it): its types may be laid out anew
			var again := PurrSchema.parse(simulation.schema())
			if again != null:
				schema = again
			_slot_bone_map.clear()   # its rigs may have as many bones, others or in another order
			_input_said.clear()
			# ...and its list of the main scene's nodes, which a save of the scene changes (Godot_Refill spawns the nodes
			# added, and destroys those removed)
			if _scene_root != null:
				_find_nodes(game_folder())
			_sync_view_want()
		logged.emit(kind, text)
