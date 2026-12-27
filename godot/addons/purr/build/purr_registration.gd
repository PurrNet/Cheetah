## Registers a build of a simulation with the project's PurrNet project, by `purr register`, which every engine's builds
## are registered by: Consensus rooms take only registered builds. purr is handed the key of the account signed in here
## (PurrNetAuth) on its input, where no other program of the machine reads it. On a build machine it takes the publisher
## token from its environment itself.
@tool
class_name PurrRegistration
extends RefCounted

## A build machine's own credential, from the project's Relay page. Read in a headless editor's exports alone
const PUBLISHER := "PURR_CONSENSUS_PUBLISHER_TOKEN"
const ACCOUNT := "res://addons/purrnet/purrnet_auth.gd"
const Said := preload("res://addons/purr/build/purr_said.gd")

## What to do where a setting of the project's is what's wrong, by purr's word for it
const SETTINGS := {
	"sign-in": "Sign in to PurrNet as a member of this project, from the Cheetah panel or Project > Tools > PurrNet > PurrNet Packages, and try again.",
	"project": "Link a PurrNet project in the Cheetah panel. Its public key starts with pk_pub_.",
	"players": "Consensus takes 2 to 64 players. Set Project Settings > Cheetah > Max Players to a number from 2 to 64 and build again, or set Hosting Mode to Player Hosted.",
}


## Registers what `what` names, as `purr register` takes it. It waits for purrnet.dev, so the editor calls it off its main
## thread or while it exports. {word, why}: "" and "" once it's registered, or purr's word for why not and what to do.
static func register(purr: String, what: PackedStringArray, publisher := false) -> Dictionary:
	if not publisher and not ResourceLoader.exists(ACCOUNT):
		return {"word": "sign-in", "why": "The PurrNet addon, which signs in, isn't in this project. Copy addons/purrnet from the Cheetah zip (https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip) into this project's addons folder, beside addons/purr, and reload the project."}
	var args := PackedStringArray(["register"]) + what + PackedStringArray(["--messages", "json"])
	if not publisher:
		args.append("--token-stdin")
	var started := OS.execute_with_pipe(purr, args) if purr != "" else {}
	if started.is_empty():
		return {"word": "purr", "why": "Couldn't start purr (%s). Open the project in the editor, which gets it, and try again." % purr}
	var pipe: FileAccess = started.stdio
	if not publisher:
		pipe.store_string(load(ACCOUNT).api_key() + "\n")
		pipe.flush()
	var said := _all_of(started.stderr) + _all_of(pipe)   # stderr has what it says, which would fill its pipe unread
	while OS.is_process_running(started.pid):
		OS.delay_msec(5)
	var code := OS.get_process_exit_code(started.pid)
	if code == 0:
		return {"word": "", "why": ""}
	var heard := Said.read(code, said)
	for why in heard.messages:
		if why.severity == "error" and why.has("code"):
			return {"word": why.code, "why": SETTINGS.get(why.code, "\n".join([why.text] + why.get("notes", [])))}
	return {"word": "purr", "why": "purr register ended with exit code %d:\n%s\n" % [code, heard.output.strip_edges()]}


static func _all_of(pipe: FileAccess) -> String:
	var bytes := PackedByteArray()
	while true:
		var part := pipe.get_buffer(4096)   # What is there, once something is: nothing once purr has ended
		if part.is_empty():
			return bytes.get_string_from_utf8()
		bytes.append_array(part)
	return ""
