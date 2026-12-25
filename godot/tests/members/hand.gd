extends RefCounted

# Test-only: the reads a plain script makes of the crowd (Hand.cs has C#'s), apart from play.gd since a C# project has
# no Member of GDScript's. Each returns microseconds.

var members: Array = []
var sum := 0.0


# One field of each member, from an array of them
func read() -> float:
	var began := Time.get_ticks_usec()
	for member: Member in members:
		sum += member.health
	return Time.get_ticks_usec() - began


# ...and found again each frame
func find() -> float:
	var began := Time.get_ticks_usec()
	for member: Member in Simulated.find_all(Member):
		sum += member.health
	return Time.get_ticks_usec() - began
