## Checks who can join a match, like with a Steam ticket, a login token or a password. Set it once in Project
## Settings > Cheetah > Authenticator. On each join, get_client_payload() runs on the joining machine, then
## validate_client_payload() on the host. The player is in the match only once it accepts. Both can `await` for up to
## 30 seconds. With a dedicated server, the check runs in its own Godot without a window.
##   class_name SteamAuth extends MatchAuthenticator
##
##   func get_client_payload() -> String:
##       return await SteamTickets.web_ticket("mygame")
##
##   func validate_client_payload(ticket: String) -> AuthenticationResult:
##       var steam_id := await SteamTickets.check(ticket)
##       return AuthenticationResult.accept(steam_id) if steam_id != "" else AuthenticationResult.deny("Steam didn't recognise you.")
class_name MatchAuthenticator
extends RefCounted

## Why this machine can't join. To cancel a join, set it and return "" from get_client_payload().
var error := ""


## Runs on the joining machine. Returns proof of who the player is, up to 4,096 bytes. "" cancels the join with `error`.
func get_client_payload() -> String:
	push_error("Purr: %s has no get_client_payload(), so this machine can't join. Add `func get_client_payload() -> String:` and return proof of who the player is." % _purr_file())
	return ""


## Runs on the host. Checks `_payload` and returns who sent it. Don't trust anything in it until you've checked it.
func validate_client_payload(_payload: String) -> AuthenticationResult:
	push_error("Purr: %s has no validate_client_payload(), so no one can join. Add `func validate_client_payload(payload: String) -> AuthenticationResult:` and return AuthenticationResult.accept(account) or .deny(\"why\")." % _purr_file())
	return null


# This script's file, for a message (PurrAuthentication.file_of: not called, as that class names this one, and a cycle of
# names leaks both at exit)
func _purr_file() -> String:
	var script := get_script() as Script
	return script.resource_path if script else "the authenticator"
