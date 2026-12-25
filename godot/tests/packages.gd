## The PurrNet Packages window (addons/purrnet) in a project that hasn't the framework, against the purrnet.dev that
## Godot's and Unreal's are both held to (tools/packages_site.mjs, which packages.mjs starts): versions in order, only
## Godot packages listed, and its steps, each an install or a removal and what is there then; the window itself listing,
## installing a package with what it needs, and removing it; signing in as Unity's window does (the browser hands the key
## to a listener on 127.0.0.1), the key sent to purrnet.dev's API alone, Sign Out, a pasted key checked, a sign-in nobody
## finishes stopped.
extends SceneTree

const Kit := preload("test_kit.gd")

const FOLDER := "user://packages-test/addons"

var expected := {}              # the site's, from packages.mjs: {folders, versions, steps}
var failures := PackedStringArray()
var done := false
var started := false
var began := 0                  # When, on the engine's clock: it was minutes in starting on a busy machine


func _initialize() -> void:
	var said = JSON.parse_string(FileAccess.get_file_as_string(OS.get_environment("PURRNET_EXPECTED")))
	if typeof(said) != TYPE_DICTIONARY:
		printerr("FAIL: run it with node godot/tests/packages.mjs, which starts the purrnet.dev it asks")
		quit(1)
		return
	expected = said


func _process(_delta: float) -> bool:
	if not started and not expected.is_empty():
		started = true   # on the first frame, when what is added to the root is in the tree
		began = Time.get_ticks_msec()
		_run()
	if started and not done and Time.get_ticks_msec() - began > 100000:
		for f in failures:
			printerr("FAIL: " + f)
		printerr("FAIL: the test didn't finish in 100 s: a script error above stopped it, or an answer never came")
		done = true
		quit(1)
	return done


func _run() -> void:
	_semver()
	_reset()
	var client := PurrNetClient.new()
	root.add_child(client)

	# The list: Godot's two, newest first, the version that isn't one dropped
	var got := await client.fetch_catalog()
	_check(got.error == "", "the catalog came: %s" % got.error)
	var names: Array = got.packages.map(func(p) -> String: return p.addon)
	_check(names == expected.folders, "the Godot packages listed, Core first: %s, and it lists %s" % [expected.folders, names])
	var purr: Dictionary = got.packages[0] if got.packages.size() > 0 else {}
	var order: Array = purr.get("versions", []).map(func(v) -> String: return v.version)
	_check(order == expected.versions, "purr's versions newest first, without the one that isn't a version: %s" % str(order))

	# What every engine's window does with a zip, good or bad, and with what is in its place
	for step in expected.steps:
		await _step(client, purr, step)
	var why := await client.install(purr, _find(purr, "0.3.0"), FOLDER)
	var next := PurrNetCatalog.update_of(purr, FOLDER)
	_check(why == "" and next.get("version") == "0.4.0", "0.3.0 updates to the newest release, 0.4.0, and the window would offer %s" % next.get("version"))
	await _held(client, purr)
	why = await client.install(purr, _find(purr, "9.9.6"), FOLDER)
	_check("membership" in why and "403" in why, "a download refused (403) says a membership is needed: %s" % why)

	# The window: lists two, installs Extra with the purr it needs already there, then removes it
	PurrNetCatalog.remove("purr", FOLDER)
	var editor := FakeEditor.new()
	var window := PurrNetPackagesWindow.new()
	window.editor = editor
	window.addons = FOLDER
	window.visible = false
	root.add_child(window)
	_holds(await Kit.until("the window's list", func() -> bool: return not window._loading))
	_check(window.shown() == 2, "the window lists 2 packages, and lists %d" % window.shown())
	window.pick(1)
	await window._on_install(window._packages[1], PurrNetCatalog.newest(window._packages[1], "release"))
	_check(window.last_problem() == "", "the window installed Extra: %s" % window.last_problem())
	_check(PurrNetCatalog.installed_version("extra", FOLDER) == "1.0.0", "Extra 1.0.0 is installed")
	_check(PurrNetCatalog.installed_version("purr", FOLDER) == "0.4.0", "purr, which Extra needs, came with it, its newest release")
	_check(editor.turned.has("extra:true") and editor.turned.has("purr:true") and editor.scans > 0,
		"the editor was told to scan and turn both plugins on: %s, %d scans" % [str(editor.turned), editor.scans])
	window._on_remove(window._packages[1])
	_check(not DirAccess.dir_exists_absolute(FOLDER + "/extra") and editor.turned.has("extra:false"), "Extra removed, its plugin off")

	# Signed out, nothing carries a key, and a 401 says to sign in
	_check(window.account() == "", "signed out: no account shown")
	why = await client.install(purr, _find(purr, "9.9.7"), FOLDER)
	_check("Sign In" in why and "401" in why, "a download refused (401) while signed out says to sign in: %s" % why)

	# Sign In: the browser hands the key to a listener on 127.0.0.1, as purrnet.dev/auth/unity does for Unity
	var auth: PurrNetAuth = window.auth
	var url := auth.sign_in(false)
	var origin := PurrNetCatalog.api().trim_suffix("/api")   # The site's own page
	var site := origin + "/auth/unity?port="
	_check(url.begins_with(site), "Sign In opens %s<port>, and it opens %s" % [site, url])
	var at := int(url.get_slice("port=", 1))
	var answer := await Kit.ask(at, "GET /?key=pk_theirs HTTP/1.1\r\nHost: localhost:%d\r\nOrigin: https://example.com\r\n\r\n" % at)
	_check(answer.begins_with("HTTP/1.1 403") and PurrNetAuth.api_key() == "" and auth.signing_in(), "another page can't sign this machine in: %s" % answer.get_slice("\r\n", 0))
	answer = await Kit.ask(at, "OPTIONS /?key=x HTTP/1.1\r\nHost: localhost:%d\r\nOrigin: %s\r\nAccess-Control-Request-Method: GET\r\nAccess-Control-Request-Private-Network: true\r\n\r\n" % [at, origin])
	_check(answer.begins_with("HTTP/1.1 204") and "Access-Control-Allow-Origin: " + origin in answer and "Access-Control-Allow-Private-Network: true" in answer,
		"the browser's preflight is answered 204 with the CORS headers: %s" % answer.get_slice("\r\n", 0))
	_check(PurrNetAuth.api_key() == "", "a preflight signs nobody in")
	answer = await Kit.ask(at, "GET /?key=pk_good%%2B1 HTTP/1.1\r\nHost: localhost:%d\r\nOrigin: %s\r\n\r\n" % [at, origin])
	_check(answer.begins_with("HTTP/1.1 200") and answer.ends_with("ok") and "Access-Control-Allow-Origin: " + origin in answer, "the key's call is answered ok: %s" % answer.get_slice("\r\n", 0))
	_check(PurrNetAuth.api_key() == "pk_good+1", "the key is kept, decoded: %s" % PurrNetAuth.api_key())
	_check(not auth.signing_in(), "the listener stopped once the key came")
	_holds(await Kit.until("who is signed in", func() -> bool: return window.account() != "" and not window._loading))
	_check(window.account() == "Tester", "the window shows who is signed in (/api/me): '%s'" % window.account())

	# Signed in, purrnet.dev's API gets the key and the download's own host doesn't
	why = await client.install(window._packages[1], PurrNetCatalog.newest(window._packages[1], "release"), FOLDER)
	_check(why == "", "installed signed in: %s" % why)
	# packages.mjs reads who was sent the key: the API alone, not the zip's host or one purrnet.dev sends this one on to
	why = await client.install(purr, _find(purr, "9.9.2"), FOLDER)
	_check(PurrNetCatalog.installed_version("purr", FOLDER) == "0.4.0", "a download purrnet.dev sends on to another host: %s" % why)
	why = await client.install(purr, _find(purr, "9.9.7"), FOLDER)
	_check("Sign Out" in why and "401" in why, "a 401 while signed in says the sign-in is no longer good: %s" % why)

	# Sign Out forgets the key; a pasted key the site refuses isn't kept, a good one is
	window.sign_out()
	_check(PurrNetAuth.api_key() == "" and window.account() == "", "signed out: the key is gone")
	var problem := await window.paste_key("pk_wrong")
	_check("isn't valid" in problem and PurrNetAuth.api_key() == "", "a pasted key purrnet.dev refuses isn't kept: %s" % problem)
	problem = await window.paste_key("  pk_good+1 ")
	_check(problem == "" and PurrNetAuth.api_key() == "pk_good+1" and window.account() == "Tester", "a good pasted key signs in: %s" % problem)
	window.sign_out()

	# A sign-in nobody finishes stops by itself
	auth.wait = 0.2
	url = auth.sign_in(false)
	_holds(await Kit.until("the sign-in's end", func() -> bool: return not auth.signing_in()))
	_check(not auth.signing_in() and "Sign In again" in auth.problem, "a sign-in the browser never finished stopped and says so: %s" % auth.problem)

	window.queue_free()
	_reset()
	if failures.is_empty():
		print("ok: packages listed (Godot's alone), versions ordered, %d steps of installs and removals, the window's install with what it needs and its removal, sign-in" % expected.steps.size())
	else:
		for f in failures:
			printerr("FAIL: " + f)
	done = true
	quit(0 if failures.is_empty() else 1)


func _semver() -> void:
	for pair in [["1.10.0", "1.9.0"], ["1.0.0", "1.0.0-beta.2"], ["1.0.0-beta.10", "1.0.0-beta.9"], ["1.0.0-beta.1", "1.0.0-alpha.5"],
			["1.0.0-beta", "1.0.0-1"], ["v2.0.0", "1.99.99"], ["0.0.1", "nonsense"]]:
		_check(PurrNetCatalog.Semver.compare(pair[0], pair[1]) > 0 and PurrNetCatalog.Semver.compare(pair[1], pair[0]) < 0,
			"%s is newer than %s" % pair)
	_check(PurrNetCatalog.Semver.compare("1.2.3", "v1.2.3") == 0, "v1.2.3 is 1.2.3")


class FakeEditor:
	var turned := PackedStringArray()
	var scans := 0
	func plugin(addon: String, on: bool) -> void: turned.append("%s:%s" % [addon, on])
	func rescan() -> void: scans += 1
	func base_color() -> Color: return Color(0.2, 0.2, 0.2)


func _holds(late: String) -> void:
	_check(late == "", late)


func _check(ok: bool, what: String) -> void:
	if not ok:
		failures.append(what)


func _find(package: Dictionary, version: String) -> Dictionary:
	for v in package.versions:
		if v.version == version:
			return v
	return {}


# One of the site's steps: what is written and deleted by hand, what the window does, and what is there then
func _step(client: PurrNetClient, package: Dictionary, step: Dictionary) -> void:
	for path in step.get("write", {}):
		DirAccess.make_dir_recursive_absolute(FOLDER.path_join(path).get_base_dir())
		var file := FileAccess.open(FOLDER.path_join(path), FileAccess.WRITE)
		file.store_string(step.write[path])
		file.close()
	for path in step.get("delete", []):
		_delete(FOLDER.path_join(path))
	var said := ""
	if step.has("install"):
		said = await client.install(package, _find(package, step.install), FOLDER)
	elif step.has("remove"):
		said = PurrNetCatalog.remove(package.addon, FOLDER)
	elif step.has("clean"):
		PurrNetCatalog.clean_old(FOLDER)
	var wrong := PackedStringArray()
	for words in step.get("says", []):
		if not words in said:
			wrong.append("it doesn't say \"%s\"" % words)
	if not step.has("says") and said != "":
		wrong.append("it was refused")
	var has := PurrNetCatalog.installed_version(package.addon, FOLDER)
	if has != step.has:
		wrong.append("the version there is \"%s\", not \"%s\"" % [has, step.has])
	for path in step.files:
		var at := FOLDER.path_join(path)
		var there := FileAccess.file_exists(at) or DirAccess.dir_exists_absolute(at)
		if step.files[path] == null:
			if there:
				wrong.append(path + " is there")
		elif not FileAccess.file_exists(at) or FileAccess.get_file_as_string(at) != step.files[path]:
			wrong.append("%s isn't \"%s\"" % [path, str(step.files[path]).left(20)])
	_check(wrong.is_empty(), "%s: %s (%s)" % [step.what, ", ".join(wrong), said])


# 0.4.0 over a file of 0.3.0's that a program runs, as Godot has the extension it loaded
func _held(client: PurrNetClient, package: Dictionary) -> void:
	var windows := OS.get_name() == "Windows"
	var held := FOLDER + "/purr/Source/held.txt"
	DirAccess.copy_absolute(OS.get_environment("SystemRoot").path_join("System32/PING.EXE") if windows else "/bin/sleep", held, 493)   # 0755
	var program := OS.create_process(ProjectSettings.globalize_path(held), ["-n", "100", "127.0.0.1"] if windows else ["100"])
	_check(program > 0, "a program runs from the addon's folder")
	var why := await client.install(package, _find(package, "0.4.0"), FOLDER)
	_check(why == "" and FileAccess.get_file_as_string(held) == "new", "a file held open is set aside for the new one: %s" % why)
	_check(OS.is_process_running(program), "...and what holds it goes on")
	OS.kill(program)   # Windows lets go of its file some time after
	_holds(await Kit.until("the file set aside goes once nothing holds it", func() -> bool:
		PurrNetCatalog.clean_old(FOLDER)
		return not FileAccess.file_exists(held + PurrNetCatalog.OLD)))


func _delete(path: String) -> void:
	var dir := DirAccess.open(path)
	if dir != null:
		dir.include_hidden = true
		for name in dir.get_files() + dir.get_directories():
			_delete(path.path_join(name))
		dir = null
	DirAccess.remove_absolute(path)


func _reset() -> void:
	_delete(FOLDER)
	PurrNetAuth.clear()
