## The result of checking a joining player, from MatchAuthenticator.validate_client_payload:
##   return AuthenticationResult.accept(steam_id)                      # let in as this player
##   return AuthenticationResult.deny("Steam didn't recognise you.")   # not let in, and why
class_name AuthenticationResult
extends RefCounted

## True if the player can join.
var accepted := false
## The player's account, if they can join.
var account := ""
## What the player is told, if they can't join.
var message := ""
var _broke := false   # accepted as nobody


## Lets the player in. `who` must be unique to the player and never change, like a Steam ID. A player who joins again
## with the same account gets their place back while the slot is still theirs.
static func accept(who: String) -> AuthenticationResult:
	var result := new()
	if who == "":
		push_error("Purr: AuthenticationResult.accept() needs the player's account, like a Steam ID. If the check found no one, return AuthenticationResult.deny(\"why\").")
		result._broke = true
		return result
	result.accepted = true
	result.account = who
	return result


## Refuses the player and shows them `why`, up to 255 bytes.
static func deny(why: String) -> AuthenticationResult:
	var result := new()
	result.message = why
	return result
