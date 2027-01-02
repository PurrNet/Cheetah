## An export of the project brings its game: built by purr as an export has it (optimized, no DEBUG, in a folder of its
## own), staged, and added to the exported player for desktop (Windows, Linux, macOS), Android, iOS, or Web.
## - Desktop: embed, game.<ext>, pack, made-by in `purr/` beside the executable, or in a Mac's app in
##   Contents/Resources/purr, plus godot.json in `res://.purr-export/`: it has the game's names and some of its code.
## - Android: per-ABI `libpurr_game.so` (and any game extern libs) as shared objects, plus metadata in `res://.purr-export/`.
## - iOS: generated C sources + `sources.txt` beside the Xcode project, `NSLocalNetworkUsageDescription` plist entry,
##   frameworks (`Security`, `CoreFoundation`), plus metadata and optional `pack` in `res://.purr-export/`.
## - Web: `purr-game.js` beside the exported `.html`, `<script src="purr-game.js"></script>` injected before `</head>`,
##   plus metadata in `res://.purr-export/`.
@tool
class_name PurrExport
extends EditorExportPlugin

## Where purr puts what a desktop player ships (`purr unity --staged`), in the build's folder
const SHIPS := "ships"
const ANDROID_OUT := "res://.godot/purr-export/android"
const IOS_OUT := "res://.godot/purr-export/ios"
const WEB_OUT := "res://.godot/purr-export/web"
const LINUX_OUT := "res://.godot/purr-export/linux"
## What a Windows game brings beside its libraries (_apart). Its last part is the folder it's in there
const WINDOWS_DATA := "res://.godot/purr-export/windows/purr"
## The folder beside a desktop exported executable the game's files go in
const TARGET := "purr"
## ...and a Mac app's, which Godot takes from the .app itself: a signed app has nothing outside its Contents, and its
## Frameworks holds only libraries, where the game's folder has its pack too
const MAC_TARGET := "Contents/Resources/purr"
## Virtual resource folder bundled inside PCK archives via add_file()
const BUNDLED := "res://.purr-export"
## Filename of the generated WebAssembly + purr.js runtime placed beside the exported .html
const WEB_SCRIPT := "purr-game.js"
## The library a failed export is told to bring, or the template of an Android one, which is never there (_fail)
const NO_MATCH := "this export has no match, see the Purr error above"
## An Android preset's option: purr may download Google's NDK where the machine has none, which is to accept its license
const ACCEPT_LICENSE := "cheetah/accept_android_license"
const LICENSE_NOTE := "to accept the license, turn on Cheetah > Accept Android License in the preset's options and export again. Or install the NDK from Android Studio's SDK Manager"
## Info.plist fragment added to iOS exports for LAN/local peer networking
const IOS_PLIST := "<key>NSLocalNetworkUsageDescription</key>\n<string>Local network access for multiplayer matches.</string>\n"

## The systems as people name them, by PurrTargets' names
const SYSTEMS := {"windows": "Windows", "linux": "Linux", "macos": "macOS", "android": "Android", "ios": "iOS", "web": "Web"}
## A desktop preset's architectures, as their feature tags name them
const DESKTOP_CPUS := ["universal", "x86_64", "x86_32", "arm64", "arm32", "rv64", "ppc64", "ppc32", "loongarch64"]

var _dev := false
var _export_path := ""
var _export_platform := ""
var _web_script_src := ""
var _ios_sources_dir := ""
var _authenticator := ""   # The project's, until it's seen going in
var _built := ""           # Where purr built this export's game, for Consensus rooms to take it (_register)
var _replay := {}          # ...and what makes the file its matches are watched with (PurrBuild.replay_source)
var _refused := false      # Whether this Android export is failing (_refuse_android)
var _brings: Array[Callable] = []   # Adds each file and library of this export, once Godot takes files (_export_file)
## The editor's (plugin.gd), called before the export builds the game and once it's over
var before := Callable()
var after := Callable()


func _get_name() -> String:
	return "Purr"


# Where Godot asks this plugin for the preset's options too (_get_export_options_overrides)
func _supports_platform(platform: EditorExportPlatform) -> bool:
	return platform.get_os_name() == "Android"


func _get_export_options(platform: EditorExportPlatform) -> Array[Dictionary]:
	if platform.get_os_name() != "Android":
		return []
	return [{"option": {"name": ACCEPT_LICENSE, "type": TYPE_BOOL}, "default_value": false, "update_visibility": true}]


# A match reaches its server, its room's relay and the other players over the network, which an Android app may only with
# this permission, off in a new preset. Godot adds it by itself to what it runs on a connected phone, so a game would
# play there and open no room once exported.
func _get_export_options_overrides(platform: EditorExportPlatform) -> Dictionary:
	if platform.get_os_name() != "Android":
		return {}
	var options := {"permissions/internet": true}
	if _refused:
		# The last two for an export that is by Gradle all the same, as another plugin says
		options.merge({"custom_template/debug": NO_MATCH, "custom_template/release": NO_MATCH, "gradle_build/use_gradle_build": false,
			"gradle_build/gradle_build_directory": "res://.godot/purr-export".path_join(NO_MATCH), "gradle_build/android_source_template": NO_MATCH})
	return options


func _export_begin(features: PackedStringArray, _is_debug: bool, path: String, _flags: int) -> void:
	if before.is_valid():
		before.call()
	_dev = _is_debug
	_export_path = path
	_export_platform = platform_of(features)
	_web_script_src = ""
	_ios_sources_dir = ""
	_built = ""
	_replay = {}
	_brings.clear()
	_authenticator = PurrServerAuth.script_asked()
	if PurrServerAuth.in_csharp():
		# Without it the game would ask nobody who they are, and a preset that picks what it exports doesn't know it
		_bring_file(PurrAuthentication.CSHARP, FileAccess.get_file_as_bytes(PurrAuthentication.CSHARP))
	var addon := PurrRunner.Telemetry.ADDON
	_bring_file(addon, FileAccess.get_file_as_bytes(addon))   # Its version
	var refused := refusal(features)
	if refused != "":
		_fail(refused)
		return
	var preset := get_export_preset()
	var staged := stage_for(features, _is_debug, preset != null and preset.get(ACCEPT_LICENSE) == true)
	if staged.error != "":
		_fail(staged.error)
		return
	var missing := _loaded_left_out()
	if not missing.is_empty():
		_fail("Purr: simulated code can load these files by their paths, and this preset leaves them out: %s. In its Resources tab, export all resources, or select them." % ", ".join(missing))
		return
	_built = str(staged.get("built", ""))
	_replay = staged.get("replay", {})
	match _export_platform:
		"android":
			for item in staged.get("shared_objects", []):
				var so: Dictionary = item
				_bring_library(str(so.path), so.tags as PackedStringArray, str(so.target))
			_add_bundled_files(staged.get("bundled_files", {}))
		"ios":
			_add_bundled_files(staged.get("bundled_files", {}))
			add_ios_plist_content(str(staged.get("plist", IOS_PLIST)))
			_ios_sources_dir = str(staged.get("sources_dir", ""))
			for framework in ios_frameworks(str(staged.get("sources_manifest", ""))):
				add_ios_framework(framework)
		"web":
			_add_bundled_files(staged.get("bundled_files", {}))
			_web_script_src = str(staged.get("web_script", ""))
		_:
			_add_bundled_files(staged.get("bundled_files", {}))
			var windows := _export_platform == "windows"
			for file in _beside(staged.folder):
				if not windows or file.get_extension() == "dll":
					_bring_library(staged.folder.path_join(file), PackedStringArray(), MAC_TARGET if _export_platform == "macos" else TARGET)
			if windows:
				var wrong := _apart(staged.folder)
				if wrong != "":
					_fail(wrong)
					return
				_bring_library(ProjectSettings.globalize_path(WINDOWS_DATA), PackedStringArray(), "")


# What the export brings is added as Godot takes the first of its files, not as the export begins: Godot clears a
# plugin's only there, so those of an export that ended before it would be in the editor's next one too, whatever it's for
func _bring_library(path: String, tags: PackedStringArray, target: String) -> void:
	_brings.append(add_shared_object.bind(path, tags, target))


func _bring_file(path: String, bytes: PackedByteArray) -> void:
	_brings.append(add_file.bind(path, bytes, false))


# The scenes and Resources code may load by a path that the preset leaves out. Godot sees no scene that holds them
func _loaded_left_out() -> Array:
	var shown: Variant = JSON.parse_string(FileAccess.get_file_as_string(PurrBuild.OUT.path_join("godot.json")))
	var preset := get_export_preset()
	if not shown is Dictionary or preset == null:
		return []
	return left_out(loaded_in(shown), preset.get_export_filter(), Array(preset.get_files_to_export()), preset.get_include_filter(), preset.get_exclude_filter())


## The files the match's code may load by their paths, as a build's godot.json (`shown`) has them
static func loaded_in(shown: Dictionary) -> Array:
	return shown.get("scenes", []).filter(func(s: Dictionary) -> bool: return s.get("found", false) and not s.get("unfit", false)) \
		.map(func(s: Dictionary) -> String: return s.path) + shown.get("rows_loaded", [])


## Those of `scenes` (or Resources) that a preset leaves out: `filter` (EditorExportPreset.ExportFilter), the files chosen in it, and its filters
## of what's added and left out
static func left_out(scenes: Array, filter: int, chosen: Array, include: String, exclude: String) -> Array:
	var within := func(path: String, filters: String) -> bool:
		return Array(filters.split(",", false)).any(func(f: String) -> bool:
			return path.matchn(f.strip_edges()) or path.trim_prefix("res://").matchn(f.strip_edges()))
	var had := {}   # what is exported with the chosen files
	if filter in [EditorExportPreset.EXPORT_SELECTED_SCENES, EditorExportPreset.EXPORT_SELECTED_RESOURCES]:
		var left := chosen.duplicate()
		while not left.is_empty():
			var path: String = left.pop_back()
			if not had.has(path):
				had[path] = true
				if ResourceLoader.exists(path):
					left.append_array(Array(ResourceLoader.get_dependencies(path)).map(PurrBuild._path_of))
	return scenes.filter(func(path: String) -> bool:
		if within.call(path, exclude):
			return true
		match filter:
			EditorExportPreset.EXPORT_SELECTED_SCENES, EditorExportPreset.EXPORT_SELECTED_RESOURCES:
				return not had.has(path) and not within.call(path, include)
			EditorExportPreset.EXCLUDE_SELECTED_RESOURCES:
				return path in chosen
		return false)


# The staged files that go beside a desktop player: all but what says the game's names in plain text, which it reads from its
# pack (godot.json) or not at all (schema.json)
static func _beside(staged: String) -> Array:
	return Array(DirAccess.get_files_at(staged)).filter(func(file: String) -> bool: return file.get_extension() != "json")


# A preset's Codesign signs every file a plugin brings, and says of the pack that signtool isn't there. What's in a
# folder that's brought whole it only copies, so all but the libraries go in one. What went wrong, or ""
static func _apart(staged: String) -> String:
	var to := ProjectSettings.globalize_path(WINDOWS_DATA)
	var err := DirAccess.make_dir_recursive_absolute(to)
	for file in DirAccess.get_files_at(to): # The last export's
		DirAccess.remove_absolute(to.path_join(file))
	for file: String in _beside(staged):
		if err == OK and file.get_extension() != "dll":
			err = DirAccess.copy_absolute(staged.path_join(file), to.path_join(file))
	return "" if err == OK else "Purr: can't write %s for the export (%s). Check that the disk has room, and export again." % [to, error_string(err)]


# Ends the export as failed. Godot gives a plugin no way to say so, and an export that goes on leaves a game that
# starts with no match; but it fails by itself, with an exit code a build machine reads, when a library it's told to
# bring isn't there. So it's told of one, named for what's wrong: the reason is the error before it, and is in the
# export window's own list where Godot has one for plugins (4.4).
func _fail(why: String) -> void:
	push_error(why)
	var platform: Object = call("get_export_platform") if has_method("get_export_platform") else null
	if platform != null and platform.has_method("add_message"):
		platform.call("add_message", 3, "Purr", why.trim_prefix("Purr: "))   # Godot writes the category before it; EditorExportPlatform.EXPORT_MESSAGE_ERROR
	_export_platform = ""
	if platform is EditorExportPlatform and platform.get_os_name() == "Android":
		_refuse_android(true)
	else:
		_bring_library(ProjectSettings.globalize_path("res://.godot/purr-export").path_join(NO_MATCH), PackedStringArray(), TARGET)


# Godot 4.5 and later forget that an Android app's library wasn't there, and leave an app with no match as done. What
# they still fail for is the template APK it's made from. So while the export fails, it's told to be one that says why,
# and not to be by Gradle, over the preset's own options, which stay as they are.
func _refuse_android(refused: bool) -> void:
	_refused = refused
	# Godot asks for the overrides again when this option is set, here to what it is (its update_visibility)
	var preset := get_export_preset()
	preset.set(ACCEPT_LICENSE, preset.get(ACCEPT_LICENSE))


func _export_end() -> void:
	if _refused:
		_refuse_android(false)
	if not _brings.is_empty():   # It ended before its files were looked at
		_brings.clear()
		_authenticator = ""
		_built = ""
		_export_platform = ""
	if _authenticator != "":
		push_error("Purr: the authenticator %s isn't in this export, so no one can join its matches. In the preset's Resources tab, export all resources or select it." % _authenticator)
	_authenticator = ""
	if _export_platform == "web" and _web_script_src != "" and _export_path != "":
		var out_dir := _export_path.get_base_dir()
		var dst_script := out_dir.path_join(WEB_SCRIPT)
		var copy_err := DirAccess.copy_absolute(_web_script_src, dst_script)
		if copy_err != OK:
			push_error("Purr: can't copy %s to %s (%s)." % [_web_script_src, dst_script, error_string(copy_err)])
		elif FileAccess.file_exists(_export_path):
			var html := FileAccess.get_file_as_string(_export_path)
			var injected := inject_web_script(html, WEB_SCRIPT)
			if injected == "":
				push_error("Purr: %s has no </head> tag, so %s can't be added to the web page." % [_export_path, WEB_SCRIPT])
			else:
				var f := FileAccess.open(_export_path, FileAccess.WRITE)
				if f == null:
					push_error("Purr: can't update %s (%s)." % [_export_path, error_string(FileAccess.get_open_error())])
				else:
					f.store_string(injected)
					f.close()
	elif _export_platform == "ios" and _ios_sources_dir != "" and _export_path != "":
		var dst_purr := _export_path.get_base_dir().path_join("Purr")
		var err := _copy_dir_recursive(_ios_sources_dir, dst_purr)
		if err != "":
			push_error(err)
	elif _export_platform in ["windows", "linux"] and not _export_path.get_extension() in ["zip", "pck"]:
		# An export to the same place by an older version of the addon left these beside the player
		for file in ["godot.json", "schema.json"]:
			var old := _export_path.get_base_dir().path_join(TARGET).path_join(file)
			if FileAccess.file_exists(old):
				DirAccess.remove_absolute(old)
	if _built != "":
		_register(_built, _export_platform, _replay)
	_built = ""
	_replay = {}
	_export_path = ""
	_export_platform = ""
	_web_script_src = ""
	_ios_sources_dir = ""
	if after.is_valid():
		after.call()


# This export's Consensus rooms take it once it's registered with the linked project. A
# warning, not a failed export: the game may open no room at all
func _register(built: String, platform: String, replay: Dictionary) -> void:
	var project := PurrRunner.project_key()
	if runners_mode() != PurrRunner.HostingMode.CONSENSUS or runners(&"godot_network", false):
		return
	if project == "":
		_warn("this export has no PurrNet project, so Session.open() and Session.join() will be refused in it. Rooms without one work only while you play from the editor, and in a web export published to a temporary link. Link a free project at the top of the Cheetah panel, at the bottom of the editor, and export again. If the game doesn't use Consensus, set Project Settings > Cheetah > Hosting Mode to Player Hosted.")
		return
	var publisher := DisplayServer.get_name() == "headless" and OS.get_environment(PurrRegistration.PUBLISHER) != ""
	var said := PurrRegistration.register(str(replay.purr), PackedStringArray([built, "--platform", platform, "--project", project]) + replay.args, publisher)
	if said.word == "replay":
		_warn(said.why)
	elif said.word != "":
		_warn("this export isn't registered for Consensus, so Session.open() will be refused in it. %s If the game doesn't use Consensus, set Project Settings > Cheetah > Hosting Mode to the mode it uses." % said.why)


func _warn(why: String) -> void:
	push_warning("Purr: " + why)
	var exporter: Object = call("get_export_platform") if has_method("get_export_platform") else null
	if exporter != null and exporter.has_method("add_message"):
		exporter.call("add_message", 2, "Purr", why)   # EditorExportPlatform.EXPORT_MESSAGE_WARNING


## The Hosting Mode the project's runner has
static func runners_mode() -> PurrRunner.HostingMode:
	return PurrRunner.hosting_of(runners(&"hosting_mode", PurrRunner.HostingMode.PROJECT_SETTING))


## A property of the project's runner: Session's is the `Purr` autoload, a scene where a project set its own on it
static func runners(property: StringName, otherwise: Variant) -> Variant:
	var runner := load(str(ProjectSettings.get_setting("autoload/Purr", "")).trim_prefix("*")) as PackedScene if ProjectSettings.has_setting("autoload/Purr") else null
	if runner:
		var state := runner.get_state()
		for i in state.get_node_property_count(0):
			if state.get_node_property_name(0, i) == property:
				return state.get_node_property_value(0, i)
	return otherwise


# The editor's side of the addon (the build, the lowering, this) extends editor classes an export doesn't have
func _export_file(path: String, _type: String, _features: PackedStringArray) -> void:
	for bring in _brings:
		bring.call()
	_brings.clear()
	if path == "res://addons/purr/runtime/dev_console.gd" and not _dev:
		skip()
		return
	if path == _authenticator:
		_authenticator = ""
	if path.begins_with("res://addons/purr/build/") or path == "res://addons/purr/plugin.gd":
		skip()


func _add_bundled_files(files: Dictionary) -> void:
	for rel_name in files:
		var src_path := str(files[rel_name])
		var bytes := FileAccess.get_file_as_bytes(src_path)
		if bytes.is_empty() and not FileAccess.file_exists(src_path):
			push_error("Purr: can't read %s for the export." % src_path)
			continue
		_bring_file(BUNDLED.path_join(str(rel_name)), bytes)


## Target export platform inferred from Godot's export feature tags:
## "android", "ios", "web", or desktop ("windows", "linux", "macos").
static func platform_of(features: PackedStringArray) -> String:
	if "android" in features:
		return "android"
	if "ios" in features:
		return "ios"
	if "web" in features:
		return "web"
	for system in ["windows", "linux", "macos"]:
		if system in features:
			return system
	return str({"Windows": "windows", "Linux": "linux", "macOS": "macos"}.get(OS.get_name(), ""))


## Android NDK ABIs requested by `features` ("arm64-v8a", "x86_64").
## Defaults to ["arm64-v8a"] when no architecture tag is specified; returns empty when only unsupported 32-bit ABIs
## (such as armeabi-v7a / arm32 / x86) are selected.
static func android_abis(features: PackedStringArray) -> PackedStringArray:
	var abis := PackedStringArray()
	if "arm64" in features or "arm64-v8a" in features:
		abis.append("arm64-v8a")
	if "x86_64" in features:
		abis.append("x86_64")
	if not abis.is_empty():
		return abis
	for unsupported in ["armeabi-v7a", "arm32", "armeabi", "x86", "x86_32"]:
		if unsupported in features:
			return PackedStringArray()
	return PackedStringArray(["arm64-v8a"])


## Injects `<script src="purr-game.js"></script>` before `</head>` idempotently.
## Returns "" if `html` has no `</head>` tag.
static func inject_web_script(html: String, script_name := WEB_SCRIPT) -> String:
	var tag := "<script src=\"%s\"></script>" % script_name
	if tag in html or ("src=\"%s\"" % script_name) in html:
		return html
	var idx := html.findn("</head>")
	if idx < 0:
		return ""
	return html.substr(0, idx) + "\t" + tag + "\n" + html.substr(idx)


## Why an export for `features` can't bring the game, "" when it can, by the list every engine's package has
## (PurrTargets): desktop exports purr doesn't build on this system, CPUs it builds no game for, and 32-bit-only
## Android presets are refused.
static func refusal(features: PackedStringArray) -> String:
	var plat := platform_of(features)
	if plat == "android":
		if android_abis(features).is_empty():
			return "Purr: this Android export has no supported architecture. Enable arm64 (arm64-v8a) or x86_64 in the Android export preset."
		return ""
	if plat == "ios" or plat == "web":
		return ""
	if plat != "" and not PurrTargets.builds(plat):
		return "Purr: can't build the game for %s from %s. Export it on a %s machine. This one can build for %s." % [
			SYSTEMS[plat], OS.get_name(), SYSTEMS[plat], ", ".join(SYSTEMS.keys().filter(func(s: String) -> bool: return PurrTargets.builds(s)).map(func(s: String) -> String: return SYSTEMS[s]))]
	var ours := PurrTargets.cpus(plat)
	for cpu in DESKTOP_CPUS:
		if cpu in features and not cpu in ours:
			return "Purr: this %s export is for %s, but purr builds %s games only for %s. In Project > Export, set the preset's Binary Format > Architecture to %s." % [
				SYSTEMS[plat], cpu, SYSTEMS[plat], " and ".join(ours), ours[0]]
	return ""


## Builds and stages the desktop export's game (default host platform): {folder, error}
static func stage() -> Dictionary:
	return _stage_desktop(PurrTargets.here())


## Builds and stages the export's game for `features` (desktop, Android, iOS, or Web). `licensed`: an Android preset's
## ACCEPT_LICENSE
static func stage_for(features: PackedStringArray, dev := false, licensed := false) -> Dictionary:
	var plat := platform_of(features)
	var refused := refusal(features)
	if refused != "":
		return {"platform": plat, "folder": "", "error": refused}
	match plat:
		"android":
			return _stage_android(features, dev, licensed)
		"ios":
			return _stage_ios(dev)
		"web":
			return _stage_web(dev)
		_:
			var res := _stage_desktop(plat, dev)
			res["platform"] = plat
			return res


static func _stage_desktop(system: String, dev := false) -> Dictionary:
	var here := system == PurrTargets.here()
	var out := ProjectSettings.globalize_path(PurrBuild.RELEASE_OUT if here else LINUX_OUT)
	var staged := out.path_join(SHIPS)
	var replay := {}
	if here:
		var build := PurrBuild.new()
		build.waits = true
		build.dev_export = dev
		build.ships = staged
		if not build.run(true, true):
			return {"folder": "", "error": _build_error(build)}
		replay = build.replay_source(dev)
	else:
		var res := _run_target_build(PurrTargets.flag(system), LINUX_OUT, dev, staged)
		if res.error != "":
			return {"folder": "", "error": res.error}
		replay = res.replay
	# What the editor's build wrote of the main scene's nodes: the same lowering, so the same nodes
	var godot_json := ProjectSettings.globalize_path(PurrBuild.OUT.path_join("godot.json"))
	if not FileAccess.file_exists(godot_json):
		return {"folder": "", "error": "Purr: the export needs %s, which is missing. Build the game again." % godot_json}
	return {"folder": staged, "built": out, "replay": replay, "bundled_files": {"godot.json": godot_json}, "error": ""}


static func _stage_android(features: PackedStringArray, dev: bool, licensed: bool) -> Dictionary:
	var abis := android_abis(features)
	var built := _run_target_build("--android", ANDROID_OUT, dev, "", _android_variables(licensed))
	if built.error != "":
		return {"platform": "android", "folder": "", "abis": abis, "shared_objects": [], "bundled_files": {}, "error": built.error}
	var out := str(built.out)
	var shared_objects: Array[Dictionary] = []
	for abi in abis:
		var abi_dir := out.path_join("android").path_join(abi)
		var game_so := abi_dir.path_join("libpurr_game.so")
		if not FileAccess.file_exists(game_so):
			return {"platform": "android", "folder": "", "abis": abis, "shared_objects": [], "bundled_files": {},
				"error": "Purr: the Android build didn't produce %s. Check that the Android NDK is installed (ANDROID_NDK_HOME) and build again." % game_so}
		var abi_tag := "arm64" if abi == "arm64-v8a" else "x86_64"
		var tags := PackedStringArray(["android", abi_tag])
		shared_objects.append({"path": game_so, "tags": tags, "target": ""})
		# Any extra extern shared libraries purr copied beside libpurr_game.so for this ABI
		for f in DirAccess.get_files_at(abi_dir):
			if f != "libpurr_game.so" and f.ends_with(".so"):
				shared_objects.append({"path": abi_dir.path_join(f), "tags": tags, "target": ""})
	var bundled := _collect_bundled(out)
	if bundled.error != "":
		return {"platform": "android", "folder": "", "abis": abis, "shared_objects": [], "bundled_files": {}, "error": bundled.error}
	return {"platform": "android", "folder": out, "built": out, "replay": built.replay, "abis": abis, "shared_objects": shared_objects, "bundled_files": bundled.files, "error": ""}


# What an Android build's purr is told in its environment: that Google's license is accepted, and where Godot's Android
# SDK is, which may have the NDK
static func _android_variables(licensed: bool) -> Dictionary:
	var variables := {}
	if licensed:
		variables["PURR_ACCEPT_ANDROID_LICENSE"] = "1"
	const SDK := "export/android/android_sdk_path"
	if Engine.is_editor_hint() and EditorInterface.get_editor_settings().has_setting(SDK):
		var sdk := str(EditorInterface.get_editor_settings().get_setting(SDK))
		for name: String in ["ANDROID_HOME", "ANDROID_SDK_ROOT"]:
			if sdk != "" and OS.get_environment(name) == "":
				variables[name] = sdk
				break
	return variables


static func _stage_ios(dev := false) -> Dictionary:
	var built := _run_target_build("--ios", IOS_OUT, dev)
	if built.error != "":
		return {"platform": "ios", "folder": "", "sources_dir": "", "sources_manifest": "", "plist": IOS_PLIST, "bundled_files": {}, "error": built.error}
	var out := str(built.out)
	var sources_dir := out.path_join("ios").path_join("Purr")
	var manifest := sources_dir.path_join("sources.txt")
	if not FileAccess.file_exists(manifest):
		return {"platform": "ios", "folder": "", "sources_dir": "", "sources_manifest": "", "plist": IOS_PLIST, "bundled_files": {},
			"error": "Purr: the iOS build didn't produce %s. Check that purr is fully installed and build again." % manifest}
	var bundled := _collect_bundled(out)
	if bundled.error != "":
		return {"platform": "ios", "folder": "", "sources_dir": "", "sources_manifest": "", "plist": IOS_PLIST, "bundled_files": {}, "error": bundled.error}
	var files: Dictionary = bundled.files
	var pack_path := out.path_join("ios").path_join("pack")
	if FileAccess.file_exists(pack_path):
		files["pack"] = pack_path
	return {
		"platform": "ios",
		"folder": out,
		"built": out,
		"replay": built.replay,
		"sources_dir": sources_dir,
		"sources_manifest": manifest,
		"plist": IOS_PLIST,
		"bundled_files": files,
		"error": "",
	}


## The frameworks the C sources of an iOS build need, by purr's list of them (sources.txt)
static func ios_frameworks(manifest: String) -> PackedStringArray:
	var out := PackedStringArray()
	for line in FileAccess.get_file_as_string(manifest).split("\n"):
		if line.begins_with("framework\t"):
			out.append(line.get_slice("\t", 1).strip_edges() + ".framework")
	return out


static func _stage_web(dev := false) -> Dictionary:
	var built := _run_target_build("--web", WEB_OUT, dev)
	if built.error != "":
		return {"platform": "web", "folder": "", "web_script": "", "bundled_files": {}, "error": built.error}
	var out := str(built.out)
	var script_path := out.path_join(WEB_SCRIPT)
	if not FileAccess.file_exists(script_path):
		return {"platform": "web", "folder": "", "web_script": "", "bundled_files": {},
			"error": "Purr: the web build didn't produce %s. Check that purr is fully installed and build again." % script_path}
	var bundled := _collect_bundled(out)
	if bundled.error != "":
		return {"platform": "web", "folder": "", "web_script": "", "bundled_files": {}, "error": bundled.error}
	return {"platform": "web", "folder": out, "built": out, "replay": built.replay, "web_script": script_path, "bundled_files": bundled.files, "error": ""}


# Lowers the project once and invokes `purr unity <src> -o <out> --release <target_flag>`, with --staged where
# it says what a player ships. `variables`: what its environment has meanwhile
static func _run_target_build(target_flag: String, out_res: String, dev := false, staged := "", variables := {}) -> Dictionary:
	var build := PurrBuild.new()
	build.waits = true
	var plan := build.prepare(true, true)
	if not plan.get("ok", false):
		return {"out": "", "error": _build_error(build)}
	var src := ProjectSettings.globalize_path(PurrBuild.SOURCE)
	var out := ProjectSettings.globalize_path(out_res)
	DirAccess.make_dir_recursive_absolute(out)
	var args := PackedStringArray(["unity", src, "-o", out, "--release", target_flag])
	if dev:
		args.append("--dev")
	if staged != "":
		args.append_array(["--staged", staged])
	args.append_array(build.shared.project_args())
	var had := {}
	for name: String in variables:
		had[name] = OS.get_environment(name)
		OS.set_environment(name, variables[name])
	var res := PurrBuild.invoke_purr(str(plan.purr_path), args)
	for name: String in had:
		if had[name] == "":
			OS.unset_environment(name)
		else:
			OS.set_environment(name, had[name])
	if not build.finish(res, plan.lower, args):
		return {"out": "", "error": _build_error(build)}
	return {"out": out, "replay": build.replay_source(dev), "error": ""}


static func _collect_bundled(out: String) -> Dictionary:
	var files := {}
	var godot_json := ProjectSettings.globalize_path(PurrBuild.OUT.path_join("godot.json"))
	if not FileAccess.file_exists(godot_json):
		return {"files": {}, "error": "Purr: the export needs %s, which is missing. Build the game again." % godot_json}
	files["godot.json"] = godot_json
	var made_by := out.path_join("made-by")
	if FileAccess.file_exists(made_by):
		files["made-by"] = made_by
	var schema_json := out.path_join("schema.json")
	if not FileAccess.file_exists(schema_json):
		schema_json = ProjectSettings.globalize_path(PurrBuild.OUT.path_join("schema.json"))
	if FileAccess.file_exists(schema_json):
		files["schema.json"] = schema_json
	return {"files": files, "error": ""}


static func _build_error(build: PurrBuild) -> String:
	var lines := PackedStringArray()
	for d in build.diagnostics:
		# purr's own says to set the variable
		d.notes = d.notes.map(func(note: String) -> String: return LICENSE_NOTE if "PURR_ACCEPT_ANDROID_LICENSE" in note else note)
		lines.append(PurrDock.line_of(d))
	return "Purr: the game failed to build, so the export doesn't include it:\n" + "\n".join(lines)


static func _copy_dir_recursive(src: String, dst: String) -> String:
	var err := DirAccess.make_dir_recursive_absolute(dst)
	if err != OK:
		return "Purr: can't create %s (%s)." % [dst, error_string(err)]
	var dir := DirAccess.open(src)
	if dir == null:
		return "Purr: can't open %s (%s)." % [src, error_string(DirAccess.get_open_error())]
	for sub in dir.get_directories():
		var sub_err := _copy_dir_recursive(src.path_join(sub), dst.path_join(sub))
		if sub_err != "":
			return sub_err
	for file in dir.get_files():
		var copy_err := DirAccess.copy_absolute(src.path_join(file), dst.path_join(file))
		if copy_err != OK:
			return "Purr: can't copy %s to %s (%s)." % [src.path_join(file), dst.path_join(file), error_string(copy_err)]
	return ""
