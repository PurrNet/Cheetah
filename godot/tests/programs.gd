## The programs the addon starts (addons/purr/build/purr_program.gd), with Node as the program: programs.mjs runs it.
extends SceneTree

const Program := preload("res://addons/purr/build/purr_program.gd")
const THREADS := 4
const EACH := 40
const DEEP := "res://a_folder_of_a_longer_name_than_the_projects/with_more/in_it"

var _node := ""
var _failed := 0


func _init() -> void:
	_node = OS.get_cmdline_user_args()[0]
	_as_folders_open()
	_arguments()
	_not_there()
	_all_it_says()
	_talks()
	quit(1 if _failed else 0)


func _check(is_so: bool, what: String) -> void:
	print("%s %s" % ["ok  " if is_so else "FAIL", what])
	_failed += 0 if is_so else 1


func _js(script: String, args := PackedStringArray(), errors := true) -> Dictionary:
	return Program.run(_node, PackedStringArray(["-e", script, "--"]) + args, errors)


## Godot moves the process into each folder it opens: a program that starts meanwhile still runs in the project's
func _as_folders_open() -> void:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(DEEP))
	var threads: Array[Thread] = []
	for i in THREADS:
		var thread := Thread.new()
		thread.start(func() -> Array:
			var ran := []
			for n in EACH:
				ran.append(_js("process.stdout.write(process.cwd())"))
			return ran)
		threads.append(thread)
	var opened := 0
	while threads.any(func(thread: Thread) -> bool: return thread.is_alive()):
		DirAccess.open(DEEP)
		opened += 1
	var here := ProjectSettings.globalize_path("res://").trim_suffix("/").to_lower()
	var unstarted := 0
	var elsewhere := {}
	for thread in threads:
		for ran: Dictionary in thread.wait_to_finish():
			if ran.code != 0:
				unstarted += 1
			elif ran.output.replace("\\", "/").to_lower() != here:
				elsewhere[ran.output] = elsewhere.get(ran.output, 0) + 1
	_check(opened > 100 and unstarted == 0, "%d programs start while %d folders are opened (%d didn't)" % [THREADS * EACH, opened, unstarted])
	# Elsewhere it's Godot that starts them, which never fails so there
	if OS.get_name() == "Windows":
		_check(elsewhere.is_empty(), "...each in the project's folder %s" % (elsewhere if elsewhere else ""))


func _arguments() -> void:
	var given := PackedStringArray(["plain", "with a space", "", 'a "quoted" word', "ends in a slash\\", 'a\\"b', "größe 猫", "%PATH%", "a&b|c>d", "My$HOME", "`date`"])
	var ran := _js("process.stdout.write(JSON.stringify(process.argv.slice(1)))", given)
	var got: Variant = JSON.parse_string(ran.output)
	_check(ran.code == 0 and got is Array and PackedStringArray(got) == given, "each argument arrives as it's given: %s" % ran.output)


func _not_there() -> void:
	if OS.get_name() != "Windows":
		return   # Godot starts it there, and says an error of its own
	var exe := ProjectSettings.globalize_path("res://nothing/here.exe")
	var ran := Program.run(exe, [])
	_check(ran.code == -1 and ran.output == "" and ran.why.contains("Windows error"), "one that isn't there: %s" % ran.why)
	var file := FileAccess.open("res://text.exe", FileAccess.WRITE)
	file.store_string("no program")
	file.close()
	ran = Program.run(ProjectSettings.globalize_path("res://text.exe"), [])
	_check(ran.code == -1 and ran.why.contains("Windows error") and not ran.why.contains("%1"), "one that's no program: %s" % ran.why)
	var program := Program.new()
	_check(not program.start(exe, []) and program.why.contains("Windows error"), "...nor to be talked to: %s" % program.why)


func _all_it_says() -> void:
	const MUCH := "const w = (s, c) => s.write(c.repeat(300000)); w(process.stdout, 'o'); w(process.stderr, 'e'); process.exitCode = 7"
	var ran := _js(MUCH)
	_check(ran.code == 7 and ran.output.count("o") == 300000 and ran.output.count("e") == 300000, "all of 600 KB, its errors too, and what it ended with (%d)" % ran.code)
	ran = _js(MUCH, [], false)
	_check(ran.code == 7 and ran.output.length() == 300000 and ran.output.count("o") == 300000, "...and without its errors")


func _talks() -> void:
	var program := Program.new()
	var started := program.start(_node, ["-e", "process.stdin.on('data', d => { process.stdout.write('heard ' + d); if (`${d}`.includes('end')) { console.error('bye'); process.exit(3); } })"])
	_check(started and program.running(), "one runs to be talked to")
	program.write("größe\n")
	var said := program.read().get_string_from_utf8()
	_check(said == "heard größe\n", "it hears and answers: %s" % said.strip_edges())
	program.write("end\n")
	var errors := program.read_all(true)
	said = program.read_all()
	_check(said == "heard end\n" and errors.strip_edges() == "bye" and program.code() == 3 and not program.running(), "its end, its last words and its errors apart: %s, %s, %d" % [said.strip_edges(), errors.strip_edges(), program.code()])
	program = Program.new()
	program.start(_node, ["-e", "setInterval(() => {}, 1000)"])
	program.kill()
	_check(program.code() != 0 and not program.running(), "one that would run on is ended")
