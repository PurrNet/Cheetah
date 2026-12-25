## The addon's own purr (PurrToolchain) held to C10_fetch_faults, as every engine's fetch is: fetch.mjs starts the server
## (tools/fetch_conformance.mjs, on 127.0.0.1), whose cases this runs, each to its phase and words, and checks there what
## was asked. Then a build and an export whose purr can't be fetched, a purr the developer names, and an extension that
## can't fetch.
extends SceneTree

const VERSION := "0.0.1"
const WAIT_MS := 200   # The first wait before asking again, in place of 2 s; the others and the silence go by it

var cases := []
var kept_in := ""      # the folder fetched purrs go in
var failures := PackedStringArray()


func _process(_delta: float) -> bool:
	var said = JSON.parse_string(FileAccess.get_file_as_string(OS.get_environment("PURR_FETCH_SERVER")))
	if typeof(said) != TYPE_DICTIONARY:
		printerr("FAIL: run it with node godot/tests/fetch.mjs, which starts the server it asks")
		quit(1)
		return true
	cases = said.cases
	kept_in = ProjectSettings.globalize_path("user://fetch-test/purrs of Zoë 猫")
	OS.set_environment("PURR_TOOLCHAINS", kept_in)
	for case: Dictionary in cases:
		_run(case)
	_check_builds()
	_remove(kept_in)
	for f in failures:
		printerr("FAIL: " + f)
	if failures.is_empty():
		print("ok: the addon's purr is fetched in each of %d cases as in every engine, and a build that needs it waits, and says why there's none" % cases.size())
	quit(0 if failures.is_empty() else 1)
	return true


func _run(case: Dictionary) -> void:
	if not case.kept:
		_remove(kept_in)
	OS.set_environment("PURR_RELEASES", case.source)
	var own := PurrToolchain.new()
	own.configure(case.release, VERSION, WAIT_MS)
	own.begin()
	var until := Time.get_ticks_msec() + 60000
	while own.phase == PurrToolchain.Phase.FETCHING and Time.get_ticks_msec() < until:
		OS.delay_msec(5)
	var wrong := PackedStringArray()
	var phase: String = PurrToolchain.Phase.keys()[own.phase].to_lower()
	if phase != case.phase:
		wrong.append("it's %s, not %s" % [phase, case.phase])
	for words: String in case.says:
		if not words in own.words():
			wrong.append("it doesn't say \"%s\"" % words)
	if case.says.is_empty() and own.words() != "":
		wrong.append("it says something")
	var there := FileAccess.file_exists(own.command()) and own.folder().get_file().begins_with(VERSION + "-")
	if there != (case.phase == "ready"):
		wrong.append("purr is%s there" % ("" if there else "n't"))
	var beside := _names(kept_in)
	if beside.size() != (1 if there else int(case.leaves)) or (case.leaves and not beside[0].ends_with(".part")):
		wrong.append("there is %s" % beside)
	if not wrong.is_empty():
		failures.append("%s: %s (%s)" % [case.what, ", ".join(wrong), own.words()])
	own.stop()


func _names(folder: String) -> PackedStringArray:
	return DirAccess.get_directories_at(folder) + DirAccess.get_files_at(folder) if DirAccess.dir_exists_absolute(folder) else PackedStringArray()


func _remove(path: String) -> void:
	if not DirAccess.dir_exists_absolute(path):
		return
	for d in DirAccess.get_directories_at(path):
		_remove(path.path_join(d))
	for f in DirAccess.get_files_at(path):
		DirAccess.remove_absolute(path.path_join(f))
	DirAccess.remove_absolute(path)


# A build made by a script, and an export, with the addon's purr not fetched and a source it can't be fetched from: each
# waits for the fetch and then says why it failed, once. (A source that fails at once: a port nothing listens on takes
# Godot 30 seconds to give up on Windows, each time)
func _check_builds() -> void:
	var named := OS.get_environment("PURR")
	OS.set_environment("PURR", "")
	OS.set_environment("PURR_COMMAND", "")
	OS.set_environment("PURR_RELEASES", "ftp://127.0.0.1/{name}")
	_remove(kept_in)
	var release := str(cases[0].release)   # good.zip's
	var usual: PurrToolchain = PurrToolchain.the()
	var away := PurrToolchain.new()
	away.configure(release, VERSION, 1)
	Engine.get_main_loop().set_meta(&"_purr_toolchain", away)   # what PurrToolchain.the() gives
	var build := PurrBuild.new()
	var said := "" if build.run(true) or build.diagnostics.is_empty() else str(build.diagnostics[0].message)
	if not said.contains("purr %s, which builds the game, couldn't be downloaded" % VERSION) or build.diagnostics.size() != 1:
		failures.append("a script's build whose purr can't be fetched should say so once, and said: '%s' (%d problems)" % [said, build.diagnostics.size()])
	var exported: Dictionary = PurrExport._stage_desktop(PurrTargets.here())
	if not str(exported.error).contains("purr %s, which builds the game, couldn't be downloaded" % VERSION):
		failures.append("an export whose purr can't be fetched should say so, and said: '%s'" % exported.error)
	# A purr the developer names is held to the addon's version, and the environment's comes before the setting's
	OS.set_environment("PURR", named)
	build = PurrBuild.new()
	said = "" if build.run(true) or build.diagnostics.is_empty() else str(build.diagnostics[0].message)
	if not said.contains("The environment variable PURR names %s (purr " % named) or not said.contains("but the addon needs purr %s. Set a purr %s there" % [VERSION, VERSION]):
		failures.append("a named purr of another version should be refused, and the build said: '%s'" % said)
	OS.set_environment("PURR", named + "-gone")
	build = PurrBuild.new()
	said = "" if build.run(true) or build.diagnostics.is_empty() else str(build.diagnostics[0].message)
	if not said.contains("The environment variable PURR names %s-gone, which isn't there. Set" % named):
		failures.append("a named purr that isn't there should be refused, and the build said: '%s'" % said)
	OS.set_environment("PURR_COMMAND", "elsewhere")
	if PurrBuild.named_purr() != PackedStringArray(["elsewhere", "PURR_COMMAND"]):
		failures.append("PURR_COMMAND should come before PURR, and the purr is %s" % [PurrBuild.named_purr()])
	OS.set_environment("PURR_COMMAND", "")
	# An extension that can't fetch, as the one before an update: nothing till it's needed, then what to do
	var older := PurrToolchain.new()
	older._old = true
	older.configure(release, VERSION)
	if older.phase != PurrToolchain.Phase.IDLE:
		failures.append("without its extension the toolchain should wait for it, and is in phase %d" % older.phase)
	older.begin()
	if older.phase != PurrToolchain.Phase.FAILED or not older.words().contains("Restart the editor"):
		failures.append("without its extension the toolchain should say to restart the editor, and says: %s" % older.words())
	away.stop()
	Engine.get_main_loop().set_meta(&"_purr_toolchain", usual)
	OS.set_environment("PURR", named)
