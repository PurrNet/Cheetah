class_name MoreRules
extends Rules


#@should_predict
static func more(guest: Guest, player: int) -> bool:
	return guest.target == player
