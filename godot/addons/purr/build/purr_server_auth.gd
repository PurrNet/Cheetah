## Puts the project's authenticator (Project Settings > Cheetah > Authenticator, or a C# game's
## [assembly: Settings(authenticator = ...)]) beside a dedicated server, which has no Godot and no .NET in it:
## `<server>.auth/` with the program that runs the check, and `<server>.authenticator`, which the server starts it by
## (platform/src/authenticator.h). A GDScript's is this Godot, with no window, and what the script reaches of the project
## (runtime/purr_authenticator_server.gd runs there). A server for Linux built elsewhere has Linux' own Godot or .NET of
## this one's version, which `purr runtime` fetches once a machine. A C# one's is csharp/Authenticator/purr-auth.dll's to publish.
@tool
class_name PurrServerAuth
extends RefCounted

const SERVER := "res://addons/purr/runtime/purr_authenticator_server.gd"
const TOOL := "res://addons/purr/csharp/Authenticator/purr-auth.dll"
const EXTENSION := "res://addons/purr/purr.gdextension"
const Program := preload("res://addons/purr/build/purr_program.gd")
## Settings that name files a program with no window has no use for
const NOT_SETTINGS := ["application/run/main_scene", "application/config/icon", "application/config/windows_native_icon",
	"application/config/macos_native_icon", "application/boot_splash/image"]
## Of .godot, what Godot finds the project's classes and files by
const KEPT := ["global_script_class_cache.cfg", "uid_cache.bin"]

## What's wrong, each as PurrBuild.diagnostics has it
var problems: Array[Dictionary] = []

var _to := ""            # The copied project's folder
var _seen := {}          # path: true
var _left: Array[String] = []
var _classes := {}       # class name: path
var _system := ""        # The server's: "windows", "linux", "macos"
var _purr := ""          # What has Linux' programs, for a server built for it elsewhere; "" where this system's own do


## Puts the check beside the built `server` (its path with no extension on any system), where the project names one.
## `system` is the server's ("" for this one) and `purr` the one that built it, which took an older build's away and
## starts this one as the server will. False with `problems` where it can't be made; one that doesn't start here is a
## warning among them.
func publish(server: String, release: bool, system: String, purr: String) -> bool:
	_system = system if system != "" else PurrTargets.here()
	if _system == "linux" and not (PurrTargets.here() == "linux" and Engine.get_architecture_name() == "x86_64"):
		_purr = purr
	var stem := ProjectSettings.globalize_path(server)
	var path := script_asked()
	if path == "":
		return _csharp(stem, release) and (not FileAccess.file_exists(stem + ".authenticator") or _tried(stem, purr, "dotnet"))
	var why := PurrAuthentication.problem(path)
	if why != "":
		return _problem(why)
	if ClassDB.class_exists(&"CSharpScript"):
		return _problem("Purr: %s can't run beside a server built with Godot's .NET version. Build the server with the standard Godot. Or write the authenticator in C# (class SteamAuth : MatchAuthenticator<string>), name it with [assembly: Settings(authenticator = typeof(SteamAuth))] and clear the setting." % path)
	return _gdscript(stem, path) and _tried(stem, purr, OS.get_executable_path())


# Has purr start the check as the server will, and warns where it can't. Linux' programs run there alone, so a server built elsewhere is
# tried with this system's own, `with`
func _tried(stem: String, purr: String, with: String) -> bool:
	var ran := Program.run(purr, ["server-check", stem] + (["--with", with] if _purr != "" else []))
	if ran.code == 0:
		return true
	# It may need what the server's own machine has alone
	_problem("Purr: the authenticator doesn't start here, beside the server:\n%s" % _said(ran).replace("purr: error: ", "").strip_edges())
	problems[-1].severity = "warning"
	return true


func _problem(message: String, file := "", line := 0, col := 0, code := "") -> bool:
	problems.append({"file": file, "line": line, "col": col, "severity": "error", "code": code, "message": message, "notes": []})
	return false


# ---- A GDScript's: this Godot, and what the script reaches ----

func _gdscript(stem: String, path: String) -> bool:
	var folder := stem + ".auth"
	_to = folder.path_join("game")
	DirAccess.make_dir_recursive_absolute(_to.path_join(".godot"))
	var program := _copy_godot(folder)
	if program == "":
		return false
	for c in ProjectSettings.get_global_class_list():
		_classes[str(c["class"])] = str(c.path)
	_reach(path)
	_reach(SERVER)
	for p in ProjectSettings.get_property_list():
		var name: String = p.name
		if name in NOT_SETTINGS or name.begins_with("editor_plugins/") or name.begins_with("editor/") or not ProjectSettings.has_setting(name):
			continue
		_reach_value(ProjectSettings.get_setting(name))   # Its autoloads, its theme, its translations
	while not _left.is_empty():
		if not _bring(_left.pop_back()):
			return false
	if not _copy("res://project.godot"):
		return false
	if FileAccess.file_exists("res://override.cfg") and not _copy("res://override.cfg"):
		return false
	for kept in KEPT:
		if FileAccess.file_exists("res://.godot/" + kept) and not _copy("res://.godot/" + kept):
			return false
	if not _extensions():
		return false
	var there := folder.get_file()
	return _write(stem + ".authenticator", "\n".join(["./%s/%s" % [there, program], "--headless", "--path", there + "/game",
		"--script", SERVER]) + "\n")


# This Godot, as <folder>/<what it answers>
func _copy_godot(folder: String) -> String:
	var from := OS.get_executable_path() if _purr == "" else _linux_godot()
	if from == "":
		return ""
	var program := "godot.exe" if _system == "windows" else "godot"
	if _system == "macos" and ".app/Contents/MacOS/" in from:
		# Whole, as its signature has it
		var app := from.get_slice(".app/Contents/MacOS/", 0) + ".app"
		var ran := Program.run("cp", ["-R", app, folder.path_join("Godot.app")])
		if ran.code != 0:
			_problem("Purr: can't copy Godot (%s) next to the server, where it runs the authenticator: %s" % [app, _said(ran).strip_edges()])
			return ""
		program = "Godot.app/Contents/MacOS/" + from.get_file()
	else:
		var err := DirAccess.copy_absolute(from, folder.path_join(program))
		if err != OK:
			_problem("Purr: can't copy Godot (%s) next to the server, where it runs the authenticator: %s." % [from, error_string(err)])
			return ""
		if OS.get_name() != "Windows":
			FileAccess.set_unix_permissions(folder.path_join(program), 0x1ED)   # rwxr-xr-x
	# Godot's licence asks that it goes where Godot does
	var text := Engine.get_license_text() + "\n\nGodot includes:\n"
	for part in Engine.get_copyright_info():
		for of in part.parts:
			text += "\n%s: %s\nLicense: %s\n" % [part.name, "; ".join(PackedStringArray(of.copyright)), of.license]
	var licences := Engine.get_license_info()
	for name in licences:
		text += "\n---- %s ----\n%s\n" % [name, licences[name]]
	return program if _write(folder.path_join("GODOT_LICENSE.txt"), text) else ""


# What a program printed, or why it couldn't start
static func _said(ran: Dictionary) -> String:
	return ran.output if ran.why == "" else ran.why


# Linux' own Godot of this one's version, or "" after saying why there's none
func _linux_godot() -> String:
	var of := Engine.get_version_info()
	var version := "%d.%d%s-%s" % [of.major, of.minor, ".%d" % of.patch if of.patch > 0 else "", of.status]
	var ran := Program.run(_purr, ["runtime", "godot", version])
	var lines := _said(ran).strip_edges().split("\n", false)
	if ran.code == 0 and not lines.is_empty():
		return lines[-1].strip_edges().path_join("godot")
	_problem("Purr: couldn't get Godot %s for Linux, which the server's authenticator needs:\n%s" % [version, "\n".join(lines)])
	return ""


# The files a setting names, wherever in it
func _reach_value(value: Variant) -> void:
	match typeof(value):
		TYPE_STRING, TYPE_STRING_NAME:
			var text := str(value).trim_prefix("*")   # An autoload that's a singleton
			if text.begins_with("res://") or text.begins_with("uid://"):
				_reach(text)
		TYPE_ARRAY, TYPE_PACKED_STRING_ARRAY:
			for each in value:
				_reach_value(each)
		TYPE_DICTIONARY:
			for key in value:
				_reach_value(value[key])


func _reach(path: String) -> void:
	if path.begins_with("uid://"):
		var id := ResourceUID.text_to_id(path)
		if not ResourceUID.has_id(id):
			return
		path = ResourceUID.get_id_path(id)
	if not path.begins_with("res://"):
		return
	path = path.simplify_path()
	if _seen.has(path) or path.begins_with("res://addons/purr/build/") or path.begins_with("res://.godot/"):
		return
	_seen[path] = true
	if FileAccess.file_exists(path):
		_left.append(path)


# Copies a file the check reaches, and finds what that one does
func _bring(path: String) -> bool:
	if not _copy(path):
		return false
	if FileAccess.file_exists(path + ".uid") and not _copy(path + ".uid"):
		return false
	if FileAccess.file_exists(path + ".import"):   # An imported one's what it became
		var made := ConfigFile.new()
		if not _copy(path + ".import") or made.load(path + ".import") != OK:
			return _problem("Purr: can't read %s.import, which the authenticator uses. Open the project in the editor to import it again." % path)
		for file in made.get_value("deps", "dest_files", []):
			if FileAccess.file_exists(file) and not _copy(file):
				return false
			if FileAccess.file_exists(str(file).get_basename() + ".md5") and not _copy(str(file).get_basename() + ".md5"):
				return false
	if path.get_extension() == "gd":
		_reach_script(path, FileAccess.get_file_as_string(path))
	elif ResourceLoader.exists(path):
		for dependency in ResourceLoader.get_dependencies(path):   # "uid://...::::res://..." or the path alone
			var last := dependency.get_slice("::", dependency.get_slice_count("::") - 1)
			_reach(last if last != "" else dependency.get_slice("::", 0))
	return true


# The project's files a script names: each class of the project's, and each text that is a file's path
func _reach_script(path: String, text: String) -> void:
	for word in _words.search_all(text):
		if word.get_string("name") != "":
			var of: String = _classes.get(word.get_string("name"), "")
			if of != "":
				_reach(of)
			continue
		var said := word.get_string("text") + word.get_string("single")
		if said.begins_with("res://") or said.begins_with("uid://"):
			_reach(said)
		elif said.get_extension() != "" and not "\\" in said and not ":" in said:
			var beside := path.get_base_dir().path_join(said)   # preload("ticket.gd"), extends "base.gd"
			if FileAccess.file_exists(beside):
				_reach(beside)


# A comment, a text in either quotes, or a name
var _words := RegEx.create_from_string("#[^\\n]*|\"\"\"[\\s\\S]*?\"\"\"|\"(?<text>(?:[^\"\\\\\\n]|\\\\.)*)\"|'(?<single>(?:[^'\\\\\\n]|\\\\.)*)'|(?<name>[A-Za-z_]\\w*)")


# The other extensions the project has (a store's), whose classes the check may use: the server's system's libraries of each.
# Purr's own has nothing to do there
func _extensions() -> bool:
	var list := PackedStringArray()
	for line in FileAccess.get_file_as_string("res://.godot/extension_list.cfg").split("\n", false):
		var path := line.strip_edges()
		if path == EXTENSION or not FileAccess.file_exists(path):
			continue
		list.append(path)
		var of := ConfigFile.new()
		if not _copy(path) or of.load(path) != OK:
			return _problem("Purr: can't read the extension %s. Install it again, then build the server." % path)
		if FileAccess.file_exists(path + ".uid") and not _copy(path + ".uid"):
			return false
		var base := path.get_base_dir()
		if of.has_section("libraries"):
			for key in of.get_section_keys("libraries"):
				if _system in key.split("."):
					var library := _under(base, str(of.get_value("libraries", key)))
					if not _copy_library(library):
						return false
					# A library its own calls, where the extension doesn't say so, is beside it
					for other in DirAccess.get_files_at(library.get_base_dir()):
						if (other.get_extension() in ["dll", "so", "dylib"] or ".so." in other) and not _copy_library(library.get_base_dir().path_join(other)):
							return false
		if of.has_section("dependencies"):
			for key in of.get_section_keys("dependencies"):
				var files: Variant = of.get_value("dependencies", key)
				if _system in key.split(".") and typeof(files) == TYPE_DICTIONARY:
					for file in files:
						if not _copy_library(_under(base, str(file))):
							return false
	return _write(_to.path_join(".godot/extension_list.cfg"), "\n".join(list) + "\n")


static func _under(base: String, path: String) -> String:
	return path if path.begins_with("res://") else base.path_join(path)


func _copy_library(path: String) -> bool:
	if FileAccess.file_exists(path):
		return _copy(path)
	for file in DirAccess.get_files_at(path):   # macOS's .framework is a folder
		if not _copy(path.path_join(file)):
			return false
	for sub in DirAccess.get_directories_at(path):
		if not _copy_library(path.path_join(sub)):
			return false
	return true


func _copy(path: String) -> bool:
	var to := _to.path_join(path.trim_prefix("res://"))
	DirAccess.make_dir_recursive_absolute(to.get_base_dir())
	var err := DirAccess.copy_absolute(ProjectSettings.globalize_path(path), to)
	if err != OK:
		return _problem("Purr: can't copy %s to %s: %s." % [path, to, error_string(err)])
	return true


func _write(path: String, text: String) -> bool:
	var file := FileAccess.open(path, FileAccess.WRITE)
	if file == null:
		return _problem("Purr: can't write %s: %s." % [path, error_string(FileAccess.get_open_error())])
	file.store_string(text)
	file.close()
	return true


# ---- A C# one's: the game's assembly on a .NET of its own ----

func _csharp(stem: String, release: bool) -> bool:
	if not ClassDB.class_exists(&"CSharpScript"):
		return true
	var name := str(ProjectSettings.get_setting("dotnet/project/assembly_name", ""))
	if name == "":
		name = str(ProjectSettings.get_setting("application/config/name", ""))
	var project := ProjectSettings.globalize_path("res://").path_join(name + ".csproj")
	if not FileAccess.file_exists(project) or not names_authenticator("res://"):
		return true
	var kind := "ExportRelease" if release else "ExportDebug"
	var out := ProjectSettings.globalize_path("res://.godot/purr/authenticator")
	var args: PackedStringArray = ["build", project, "-c", kind, "-o", out, "-v", "quiet", "-nologo", "--nodeReuse:false"]
	if _purr != "":
		args.append("-p:GodotTargetPlatform=linuxbsd")   # GODOT_LINUXBSD is the server's, and not this system's
	var ran := Program.run("dotnet", args)
	if ran.code != 0:
		return _failed(_said(ran), "the game's C# doesn't compile for the server (dotnet build %s -c %s)" % [project, kind])
	args = ["exec", ProjectSettings.globalize_path(TOOL), "--publish", stem, "--assembly", out.path_join(name + ".dll")]
	if _purr != "":
		args.append_array(["--linux", _purr])
	ran = Program.run("dotnet", args)
	if ran.code != 0:
		return _failed(_said(ran), "purr-auth couldn't copy the authenticator next to the server")
	return true


## Whether a class of the game's C# checks who joins: `[assembly: Settings(authenticator = ...)]` names it. It goes before a
## script Project Settings names, as the attribute's other settings do before theirs
static func in_csharp() -> bool:
	return ClassDB.class_exists(&"CSharpScript") and names_authenticator("res://")


## The script that checks who joins, by its path: the one Project Settings names, "" for none or where a C# class does
static func script_asked() -> String:
	var path := PurrAuthentication.named()
	return path if path == "" or not in_csharp() else ""


## C# that names an authenticator, but in a comment
const NAMES := "(?m)^(?:(?!(?<!:)//).)*\\bauthenticator\\s*=\\s*typeof\\b"


# Whether any of the game's C# names an authenticator at all: without one its C# isn't built again
# (A static var keeping the RegEx, read here, would tie this script to itself and leak it at exit: it's made per look)
static func names_authenticator(dir: String, naming: RegEx = null) -> bool:
	if naming == null:
		naming = RegEx.create_from_string(NAMES)
	for file in DirAccess.get_files_at(dir):
		if file.get_extension() == "cs" and naming.search(FileAccess.get_file_as_string(dir.path_join(file))):
			return true
	for sub in DirAccess.get_directories_at(dir):
		if not sub.begins_with(".") and not (dir == "res://" and sub == "addons") and names_authenticator(dir.path_join(sub), naming):
			return true
	return false


# What a compiler or purr-auth said, each problem at its line
func _failed(said: String, what: String) -> bool:
	var at := RegEx.create_from_string("^\\s*(.+?)\\((\\d+),(\\d+)\\):\\s+error\\s+([A-Z]+\\d+):\\s+(.+?)(?:\\s+\\[[^\\]]+proj\\])?$")
	var root := ProjectSettings.globalize_path("res://")
	var once := {}
	for line in said.split("\n", false):
		line = line.strip_edges()
		var m := at.search(line)
		if m == null:
			if line.begins_with("purr-auth: error: "):
				_problem("Purr: " + line.trim_prefix("purr-auth: error: "))
			continue
		if once.has(line):
			continue
		once[line] = true
		var file := m.get_string(1).replace("\\", "/")
		_problem(m.get_string(5), "res://" + file.substr(root.length()) if file.begins_with(root) else file, int(m.get_string(2)), int(m.get_string(3)), m.get_string(4))
	if problems.is_empty():
		_problem("Purr: %s:\n%s" % [what, said.strip_edges()])
	return false
