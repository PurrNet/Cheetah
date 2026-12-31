class_name RigBridge
extends SimulatedIdentity

# Test-only: the short way over a gap, which is shut for a while, and a longer one that code makes

@export var shuts := 40
@export var opens := 400
@export var detour: Vector3   # where that begins, from here

var ticks := 0


#@on(spawned)
func _start() -> void:
	var way := Navigation.Link.new()
	way.start_position = detour
	way.end_position = detour + Vector3(5, 0, 0)
	Navigation.set_links(self, [way])


#@simulate
func _swing(_delta: float) -> void:
	ticks += 1
	$Way.enabled = ticks < shuts or ticks >= opens
