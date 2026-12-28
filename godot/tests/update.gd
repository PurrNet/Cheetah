## The Cheetah panel's Update button, against the releases update.mjs serves: shown only for a release newer than the
## project's addon, both addons put in place and the restart offered, and nothing of addons/purr changed where a
## download fails.
extends SceneTree

const Row := preload("purr_update_row.gd")
const FOLDER := "user://update-test/addons"

var failures := PackedStringArray()
var restarts := 0


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	for quiet: Array in [["same", "0.5.0"], ["older", "0.5.0"], ["odd", "0.5.0"], ["none", "0.5.0"], ["newer", "0.0.0"]]:
		_project(quiet[1])
		var no := _row(quiet[0])
		await no.look()
		_check(not no.visible and no.newer == "", "nothing is said of %s for an addon of %s: %s" % [quiet[0], quiet[1], no.text.text])
		no.queue_free()

	_project("0.5.0")
	DirAccess.make_dir_recursive_absolute(FOLDER + "/purr/.git")
	var cloned := _row("newer")
	await cloned.look()
	_check(not cloned.visible, "an addon that Git keeps is told nothing")
	cloned.queue_free()

	_project("0.5.0")
	var row := _row("newer")
	await row.look()
	_check(row.visible and row.newer == "0.10.0", "0.10.0 is newer than 0.5.0: %s" % row.newer)
	_check("0.10.0" in row.text.text and "0.5.0" in row.text.text and row.button.text == "Update", "it says both versions, with Update: %s [%s]" % [row.text.text, row.button.text])
	await row.press()
	for name in ["purr", "purrnet"]:
		_check(_version(name) == "0.10.0" and FileAccess.get_file_as_string("%s/%s/plugin.gd" % [FOLDER, name]) == "# 0.10.0\n", "addons/%s is 0.10.0's: %s" % [name, _version(name)])
	_check(not FileAccess.file_exists(FOLDER + "/purr/old.gd"), "a file only the old version had is gone")
	_check(row.button.text == "Restart" and restarts == 0, "the restart is offered: %s" % row.button.text)
	await row.look()
	_check(row.visible and row.button.text == "Restart", "and stays offered when it looks again")
	await row.press()
	_check(restarts == 1, "Restart restarts: %d" % restarts)
	row.queue_free()

	_project("0.5.0")
	var half := _row("half")
	await half.look()
	await half.press()
	_check(_version("purr") == "0.5.0" and _version("purrnet") == "0.5.0" and FileAccess.file_exists(FOLDER + "/purr/old.gd"), "a release that lacks one of the zips changes neither addon")
	_check("404" in half.text.text and half.button.text == "Update" and not half.button.disabled, "it says why, and Update can be pressed again: %s" % half.text.text)
	half.queue_free()

	for f in failures:
		printerr("FAIL: " + f)
	if failures.is_empty():
		print("ok: the Update button")
	quit(1 if failures.size() > 0 else 0)


func _row(repository: String) -> Row:
	var row := Row.new()
	row.releases = "%s/%s/releases" % [OS.get_environment("PURR_UPDATE_SITE"), repository]
	row.addons = FOLDER
	row.restart = func() -> void: restarts += 1
	root.add_child(row)
	return row


# Both addons of a version, as a project has them
func _project(version: String) -> void:
	_remove(FOLDER)
	for name in ["purr", "purrnet"]:
		DirAccess.make_dir_recursive_absolute(FOLDER.path_join(name))
		var config := ConfigFile.new()
		config.set_value("plugin", "version", version)
		config.save("%s/%s/plugin.cfg" % [FOLDER, name])
		FileAccess.open("%s/%s/old.gd" % [FOLDER, name], FileAccess.WRITE).store_string("# old\n")


func _version(name: String) -> String:
	var config := ConfigFile.new()
	config.load("%s/%s/plugin.cfg" % [FOLDER, name])
	return str(config.get_value("plugin", "version", ""))


func _remove(folder: String) -> void:
	if not DirAccess.dir_exists_absolute(folder):
		return
	var dir := DirAccess.open(folder)
	dir.include_hidden = true
	for name in dir.get_files():
		dir.remove(name)
	for name in dir.get_directories():
		_remove(folder.path_join(name))
		dir.remove(name)


func _check(holds: bool, what: String) -> void:
	if not holds:
		failures.append(what)
