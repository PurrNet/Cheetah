## What the PurrNet Packages window knows and does apart from the editor, so it runs the same in a test: the Godot
## packages purrnet.dev lists, their versions in order, what this project has, and a package's zip put in place.
@tool
class_name PurrNetCatalog
extends RefCounted

## purrnet.dev's API; PURRNET_API names another (a test's server)
const API := "https://purrnet.dev/api"
## The project's addons, where a package's addons/<name>/ goes
const ADDONS := "res://addons"
## What a file that couldn't be replaced while Godot held it open is renamed to, and removed at the next start
const OLD := ".purrnet-old"
## The folder in an addon's own where a zip's files are written, all of them, before any goes in its place
const NEW := ".purrnet-new"

const _NAME := "^[A-Za-z0-9_][A-Za-z0-9_.-]*$"


static func api() -> String:
	var other := OS.get_environment("PURRNET_API")
	return other.trim_suffix("/") if other != "" else API


## The packages for Godot in purrnet.dev's answer to /packages?engine=godot, each as the API says it, with "addon"
## (the folder under res://addons) added. A site that doesn't say a package's engine lists none here: it would be
## Unity's. {packages: Array[Dictionary], error: String}
static func parse(text: String) -> Dictionary:
	var answer = JSON.parse_string(text)
	if typeof(answer) != TYPE_DICTIONARY or typeof(answer.get("packages")) != TYPE_ARRAY:
		return {"packages": [], "error": "Couldn't read the package list from purrnet.dev. Press Refresh. If it stays, update the PurrNet addon."}
	var packages: Array[Dictionary] = []
	for p in answer.packages:
		if typeof(p) != TYPE_DICTIONARY or p.get("engine") != "godot" or p.get("is_hidden", false):
			continue
		var addon := str(p.get("upm_package_name", ""))
		if not _addon_name(addon):
			continue
		var versions: Array = []
		for v in p.get("versions", []):
			if typeof(v) == TYPE_DICTIONARY and Semver.parse(str(v.get("version", ""))).size() > 0:
				versions.append(v)
		versions.sort_custom(func(a, b) -> bool: return Semver.compare(str(a.version), str(b.version)) > 0)
		var package: Dictionary = p.duplicate()
		package.addon = addon
		package.versions = versions
		packages.append(package)
	packages.sort_custom(func(a, b) -> bool:
		var ca := str(a.get("category", "")) if a.get("category") != null else ""
		var cb := str(b.get("category", "")) if b.get("category") != null else ""
		if ca != cb:
			return ca < cb
		if int(a.get("display_order", 0)) != int(b.get("display_order", 0)):
			return int(a.get("display_order", 0)) < int(b.get("display_order", 0))
		return str(a.get("display_name", "")) < str(b.get("display_name", "")))
	return {"packages": packages, "error": ""}


static func _addon_name(name: String) -> bool:
	return name != "" and name != "." and name != ".." and RegEx.create_from_string(_NAME).search(name) != null


## The newest version of a channel ("release" or "dev"), {} with none
static func newest(package: Dictionary, channel: String) -> Dictionary:
	for v in package.get("versions", []):
		if v.get("channel") == channel:
			return v
	return {}


## The versions of a channel, newest first
static func channel_versions(package: Dictionary, channel: String) -> Array:
	return package.get("versions", []).filter(func(v) -> bool: return v.get("channel") == channel)


## The version this project has of an addon (its plugin.cfg's), "" when it hasn't it
static func installed_version(addon: String, addons := ADDONS) -> String:
	var config := ConfigFile.new()
	if config.load(addons.path_join(addon).path_join("plugin.cfg")) != OK:
		return ""
	return str(config.get_value("plugin", "version", "0.0.0"))


## The version an installed package would update to: the newest of the channel it has (a version with a "-" is dev),
## when newer than what it has; {} otherwise
static func update_of(package: Dictionary, addons := ADDONS) -> Dictionary:
	var have := installed_version(package.addon, addons)
	if have == "":
		return {}
	var target := newest(package, "dev" if "-" in have else "release")
	if target.is_empty() and "-" in have:
		target = newest(package, "release")
	if target.is_empty() or Semver.compare(str(target.version), have) <= 0:
		return {}
	return target


## Puts a package's zip in place as addons/<addon>. Every file in it is addons/<addon>/... and undamaged, and the disk
## takes all of them, or nothing changes. Then each is renamed to its place, the plugin.cfg last, as it says the version:
## an install that stopped half way isn't taken for whole. A file of the old version that the new one hasn't is removed.
## "" or why it failed. Unreal's window does the same (FPurrNetCatalog::Install); tools/packages_site.mjs tests both.
static func install_zip(zip_path: String, addon: String, addons := ADDONS) -> String:
	if not _addon_name(addon):
		return "\"%s\" isn't a valid addon folder name. Report this to PurrNet." % addon
	var why := kept_by_git(addon, addons)
	if why != "":
		return why
	var zip := ZIPReader.new()
	if zip.open(zip_path) != OK:
		return "The download isn't a zip Godot can open. Try again."
	var own := "addons/%s/plugin.cfg" % addon
	var names := PackedStringArray()
	for entry in zip.get_files():
		if not entry.ends_with("/") and entry != own:
			names.append(entry)
	if zip.file_exists(own):
		names.append(own)   # Last
	var beside := addons.path_join(addon).path_join(NEW)
	_remove_tree(beside)
	why = _write_beside(zip, names, _sizes(zip_path), addon, beside)
	zip.close()
	if why == "":
		why = _put_in_place(names, addon, addons)
	_remove_tree(beside)
	_remove_empty(addons.path_join(addon))
	return why


## Removes addons/<addon>: what Godot holds open is renamed aside, and removed at the next start. "" or why.
static func remove(addon: String, addons := ADDONS) -> String:
	if not _addon_name(addon):
		return "\"%s\" isn't an addon folder." % addon
	var why := kept_by_git(addon, addons)
	if why != "":
		return why
	var target := addons.path_join(addon)
	for path in _files_in(target, true):
		if not path.ends_with(OLD) and not _remove_file(path):
			return "Couldn't remove %s. Check that no other program has it open, and remove it again." % path
	_remove_empty(target)
	return ""


## Removes what an install or a removal renamed aside, now nothing holds it, and what a killed one left
static func clean_old(addons := ADDONS) -> void:
	for name in DirAccess.get_directories_at(addons):
		if kept_by_git(name, addons) != "":
			continue   # Nothing in it is an install's, and Git needs its own empty folders
		var target := addons.path_join(name)
		var some := DirAccess.dir_exists_absolute(target.path_join(NEW))
		_remove_tree(target.path_join(NEW))
		for path in _files_in(target):
			if path.ends_with(OLD):
				DirAccess.remove_absolute(path)
				some = true
		if some:
			_remove_empty(target)


## Why an addon isn't written over or removed, "" where it may be. One cloned with Git has its history and changes of the
## developer's own, which no zip has; .git is a file in a worktree and a submodule
static func kept_by_git(addon: String, addons := ADDONS) -> String:
	var git := addons.path_join(addon).path_join(".git")
	if not DirAccess.dir_exists_absolute(git) and not FileAccess.file_exists(git):
		return ""
	return "addons/%s was installed with Git, so nothing in it was changed. Update it with git pull in that folder, or delete the folder and install it here." % addon


# Checks each file of the zip and writes it as beside/<its place in names>. "" or why
static func _write_beside(zip: ZIPReader, names: PackedStringArray, sizes: Dictionary, addon: String, beside: String) -> String:
	var prefix := "addons/%s/" % addon
	for entry in names:
		var parts := entry.split("/")
		if not entry.begins_with(prefix) or "\\" in entry or ":" in entry or parts.has("..") or parts.has(".") or parts.has(""):
			return "\"%s\" in the zip isn't inside %s. Nothing was installed. Report this to PurrNet." % [entry, prefix]
	if not names.has(prefix + "plugin.cfg"):
		return "The zip has no %splugin.cfg. Nothing was installed. Report this to PurrNet." % prefix
	DirAccess.make_dir_recursive_absolute(beside)
	for i in names.size():
		var bytes := zip.read_file(names[i])
		if bytes.size() != sizes.get(names[i], -1):
			return "\"%s\" in the zip is damaged. Nothing was installed. Try again." % names[i]
		var path := beside.path_join(str(i))
		var file := FileAccess.open(path, FileAccess.WRITE)
		if file != null:
			file.store_buffer(bytes)
			file.close()
		# A disk that ran out may say so only as the file closes: what is there is what counts
		file = FileAccess.open(path, FileAccess.READ)
		if file == null or file.get_length() != bytes.size():
			return _unwritten(path)
	return ""


# Each file's size by the zip's own list. ZIPReader gives nothing for a damaged file, as for an empty one
static func _sizes(zip_path: String) -> Dictionary:
	var bytes := FileAccess.get_file_as_bytes(zip_path)
	var sizes := {}
	var end := bytes.size() - 22
	while end >= 0 and bytes.decode_u32(end) != 0x06054b50:
		end -= 1
	if end < 0:
		return sizes
	var at := bytes.decode_u32(end + 16)
	for i in bytes.decode_u16(end + 10):
		if at + 46 > bytes.size() or bytes.decode_u32(at) != 0x02014b50:
			break
		var letters := bytes.decode_u16(at + 28)
		sizes[bytes.slice(at + 46, at + 46 + letters).get_string_from_utf8()] = bytes.decode_u32(at + 24)
		at += 46 + letters + bytes.decode_u16(at + 30) + bytes.decode_u16(at + 32)
	return sizes


static func _put_in_place(names: PackedStringArray, addon: String, addons: String) -> String:
	var target := addons.path_join(addon)
	var keep := {}
	for i in names.size():
		var path := addons.path_join(names[i].trim_prefix("addons/"))
		if not _put(target.path_join(NEW).path_join(str(i)), path, target):
			return _unwritten(path)
		keep[path] = true
	for path in _files_in(target, true):
		if not keep.has(path) and not path.ends_with(OLD):
			_remove_file(path)
	return ""


# Renames a file that is written whole to its place. Written there instead, a library that Linux has loaded would change
# under the editor, and a disk that ran out would leave a part of one
static func _put(from: String, path: String, target: String) -> bool:
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	if DirAccess.rename_absolute(from, path) == OK:
		return true
	# The old version may have a file where the new one has a folder, and the other way round
	var above := path.get_base_dir()
	while above.length() > target.length():
		if FileAccess.file_exists(above):
			_remove_file(above)
		above = above.get_base_dir()
	if DirAccess.dir_exists_absolute(path):
		_remove_tree(path)
	DirAccess.make_dir_recursive_absolute(path.get_base_dir())
	if DirAccess.rename_absolute(from, path) == OK:
		return true
	# Held open (Windows doesn't let a loaded library be replaced): it's set aside first, and put back if that didn't help
	if not FileAccess.file_exists(path):
		return false
	DirAccess.remove_absolute(path + OLD)
	if DirAccess.rename_absolute(path, path + OLD) != OK:
		return false
	if DirAccess.rename_absolute(from, path) == OK:
		DirAccess.remove_absolute(path + OLD)
		return true
	DirAccess.rename_absolute(path + OLD, path)
	return false


static func _unwritten(path: String) -> String:
	return "Couldn't write %s. Check that the disk has room and no other program has it open, and install again." % path


# Removed, or renamed aside where it's held open
static func _remove_file(path: String) -> bool:
	if DirAccess.remove_absolute(path) == OK:
		return true
	DirAccess.remove_absolute(path + OLD)
	return DirAccess.rename_absolute(path, path + OLD) == OK


static func _remove_tree(folder: String) -> void:
	for path in _files_in(folder, true):
		_remove_file(path)
	_remove_empty(folder)


static func _files_in(folder: String, hidden := false) -> PackedStringArray:
	var found := PackedStringArray()
	var dir := DirAccess.open(folder) if DirAccess.dir_exists_absolute(folder) else null
	if dir == null:
		return found
	dir.include_hidden = hidden
	for name in dir.get_files():
		found.append(folder.path_join(name))
	for name in dir.get_directories():
		found.append_array(_files_in(folder.path_join(name), hidden))
	return found


static func _remove_empty(folder: String) -> void:
	var dir := DirAccess.open(folder) if DirAccess.dir_exists_absolute(folder) else null
	if dir == null:
		return
	dir.include_hidden = true
	for name in dir.get_directories():
		_remove_empty(folder.path_join(name))
	if dir.get_files().is_empty() and dir.get_directories().is_empty():
		DirAccess.remove_absolute(folder)


## Semantic versions, as purrnet.dev and PurrNet's releases write them ("1.2.3", "1.2.3-beta.4")
class Semver:
	## [major, minor, patch, [pre-release parts]], [] when it isn't one
	static func parse(text: String) -> Array:
		var core := text.trim_prefix("v").get_slice("+", 0)
		var pre := ""
		if "-" in core:
			pre = core.substr(core.find("-") + 1)
			core = core.substr(0, core.find("-"))
		var parts := core.split(".")
		if parts.size() != 3:
			return []
		for p in parts:
			if not p.is_valid_int() or int(p) < 0:
				return []
		return [int(parts[0]), int(parts[1]), int(parts[2]), pre.split(".") if pre != "" else PackedStringArray()]

	## <0, 0 or >0 as a is older than, the same as or newer than b; one that isn't a version is the oldest
	static func compare(a: String, b: String) -> int:
		var x := parse(a)
		var y := parse(b)
		if x.is_empty() or y.is_empty():
			return int(not x.is_empty()) - int(not y.is_empty())
		for i in 3:
			if x[i] != y[i]:
				return 1 if x[i] > y[i] else -1
		var px: PackedStringArray = x[3]
		var py: PackedStringArray = y[3]
		# A release is newer than any of its pre-releases
		if px.is_empty() or py.is_empty():
			return int(px.is_empty()) - int(py.is_empty())
		for i in mini(px.size(), py.size()):
			if px[i] == py[i]:
				continue
			var nx := px[i].is_valid_int()
			var ny := py[i].is_valid_int()
			if nx and ny:
				return 1 if int(px[i]) > int(py[i]) else -1
			if nx != ny:
				return -1 if nx else 1   # numbers come before words
			return 1 if px[i] > py[i] else -1
		return px.size() - py.size()
