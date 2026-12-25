## Who may join the 2D playground, as a game writes it (Project Settings > Cheetah > Authenticator): what the machine that
## joins says, and what the one that hosts thinks of it, over a few frames each, as a store's answer takes.
class_name DoorAuth
extends MatchAuthenticator

static var account := "host"
static var word := "open"      # What this machine's player says at the door
static var asked: Array[String] = []   # ...and what was said at this one's


func _init() -> void:
	var shut := OS.get_environment("DOOR_SHUT")   # As one that needs a key the machine hasn't
	if shut != "":
		printerr(shut)
		Engine.get_main_loop().quit(3)


func get_client_payload() -> String:
	await Doorman.later()
	if word == "none":
		error = "The store isn't running: start it, then join."
		return ""
	return DoorTicket.write(word, account)


func validate_client_payload(payload: String) -> AuthenticationResult:
	var ticket := DoorTicket.read(payload)
	asked.append(ticket.said)
	await Doorman.later()
	if ticket.said == "crash":
		return null   # As a script that broke answers
	if ticket.said != Doorman.word():
		return AuthenticationResult.deny("Not with “%s”." % ticket.said)
	return AuthenticationResult.accept(ticket.of)
