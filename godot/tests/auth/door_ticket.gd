## A class of the project's that its authenticator uses by name: it goes beside a dedicated server with it
class_name DoorTicket
extends "door_paper.gd"


static func write(said_: String, of_: String) -> String:
	return JSON.stringify({"said": said_, "of": of_})


static func read(text: String) -> DoorTicket:
	var ticket := DoorTicket.new()
	var parsed: Variant = JSON.parse_string(text)
	if typeof(parsed) == TYPE_DICTIONARY:
		ticket.said = str(parsed.get("said", ""))
		ticket.of = str(parsed.get("of", ""))
	return ticket
