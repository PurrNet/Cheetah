## Who joins, where the game names an authenticator: the match asks this machine for a proof as it joins, and for a check
## of each proof as it hosts (purr/embed.h, "Who the players are"), and the game's script answers both over as many
## frames as it takes: the C# class its assembly's settings name (csharp/PurrCSharpAuthenticator.cs), or else the
## MatchAuthenticator script the project's do. With none named nothing here runs.
class_name PurrAuthentication
extends RefCounted

const SETTING := "cheetah/authenticator"
const CSHARP := "res://addons/purr/csharp/PurrCSharpAuthenticator.cs"

var simulation: Object
var _script: MatchAuthenticator
var _csharp: Object
var _proof := 0   # The join a proof is being made for, counted: a later one's answer isn't an earlier one's


## The game's script that checks who joins, by its path, "" for none
static func named() -> String:
	return str(ProjectSettings.get_setting(SETTING, "")).strip_edges()


## Why the script at `path` can't check who joins, "" when it can
static func problem(path: String) -> String:
	if path.get_extension() == "cs":
		return "Purr: Project Settings > Cheetah > Authenticator only takes a GDScript, not %s. For C#, use [assembly: Settings(authenticator = typeof(%s))] in the game's code and clear the setting." % [path, path.get_file().get_basename()]
	if not ResourceLoader.exists(path):
		return "Purr: Project Settings > Cheetah > Authenticator names %s, which doesn't exist. Choose a script that extends MatchAuthenticator, or clear the setting to let anyone join." % path
	var script := load(path) as GDScript
	# (The editor runs no script of the game's, so there it can't be made, however whole it is)
	if script == null or script.get_instance_base_type() == &"" or not (Engine.is_editor_hint() or script.can_instantiate()):
		return "Purr: the authenticator %s has errors, so no one can join. Fix them." % path
	var base: Script = script
	while base != null and base.get_global_name() != &"MatchAuthenticator":
		base = base.get_base_script()
	if base == null:
		return "Purr: %s isn't an authenticator. Make it extend MatchAuthenticator, with get_client_payload() and validate_client_payload(), or change Project Settings > Cheetah > Authenticator." % path
	return ""


static func file_of(authenticator: MatchAuthenticator) -> String:
	var script := authenticator.get_script() as Script
	return script.resource_path if script else "the authenticator"


## Before the game's first frame: what the project names, and that the match asks it
func start(of: Object) -> void:
	simulation = of
	if ClassDB.class_exists(&"CSharpScript") and ResourceLoader.exists(CSHARP):
		var script := load(CSHARP) as Script
		# (A project with no C# of its own has no such class, and can_instantiate would say an error of it)
		if script != null and script.get_instance_base_type() != &"" and script.can_instantiate():
			var found: Object = script.new()
			if bool(found.call(&"Named")):
				_csharp = found
	var path := named()
	if path != "" and _csharp == null:
		var why := problem(path)
		if why == "":
			_script = load(path).new()
		else:
			push_error(why)
	# With a script that can't run, no one is let in rather than anyone
	if path != "" or _csharp != null:
		simulation.authenticates(true)
	else:
		simulation = null


## After the game's frame: what it asks now, and the answers that came
func frame() -> void:
	if simulation == null:
		return
	if simulation.proof_wanted():
		_prove()
	while true:
		var check: Array = simulation.check_next()
		if check.is_empty():
			break
		_check(check[0], check[1])
	if _csharp == null:
		return
	var proven: Array = _csharp.call(&"Proven")
	if not proven.is_empty():
		if str(proven[1]) != "":
			simulation.prove_failed(str(proven[1]))
		else:
			simulation.prove(proven[0])
	for answer: Array in _csharp.call(&"Checked"):
		if answer[2] == null:
			simulation.check_failed(answer[0])
		else:
			simulation.check_answer(answer[0], answer[1], answer[2])


func _prove() -> void:
	if _csharp != null:
		_csharp.call(&"Prove")
		return
	if _script == null:
		simulation.prove_failed("")   # which the embed has words for
		return
	_proof += 1
	var mine := _proof
	_script.error = ""
	var payload = await _script.get_client_payload()
	if mine != _proof or not simulation.is_running():
		return   # It went on to another join, or the game ended
	if typeof(payload) != TYPE_STRING or payload == "":
		simulation.prove_failed(_script.error)
	else:
		simulation.prove((payload as String).to_utf8_buffer())


func _check(id: int, proof: PackedByteArray) -> void:
	if _csharp != null:
		_csharp.call(&"Check", id, proof)
		return
	var result: AuthenticationResult = null
	if _script != null:
		result = await _script.validate_client_payload(proof.get_string_from_utf8())
	if not simulation.is_running():
		return
	if result == null or result._broke:   # what broke is in the Output: the player is told that it did
		simulation.check_failed(id)
	else:
		simulation.check_answer(id, result.account if result.accepted else "", result.message)
