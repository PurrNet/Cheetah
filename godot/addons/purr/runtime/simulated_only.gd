## What a function that only simulated code can call says when this machine's own code calls it: the build makes a call in
## simulated code the match's, so one that gets here did nothing. The same for each, with where to write it instead.
extends Object


static func say(what: String) -> void:
	push_error("Purr: %s only works in simulated code: a function given to Simulated.on or Simulated.command, or one those call." % what)
