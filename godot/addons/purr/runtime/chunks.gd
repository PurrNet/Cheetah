## Endless worlds, streamed in chunks around each player.
##   Chunks.size = 16.0
##   Chunks.linger = 60
##   Chunks.set_viewer(self, owner_id, Vector3i(2, 1, 2))
##   #@on(Chunks.loading)      # above `func _fill(chunk: Vector3i)`
##   #@on(Chunks.unloading)    # above `func _save(chunk: Vector3i)`
class_name Chunks
extends Object

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")


## A loaded chunk.
const Chunk = _Chunk
# (the class itself is _Chunk: Godot refuses an inner class named like a game's own class_name)
class _Chunk:
	extends RefCounted
	## Which chunk it is: its coordinate, counted in chunks.
	var at: Vector3i = Vector3i.ZERO
	## The world it is in. Players see only the chunks of their own dimension.
	var dimension: int = 0
	## The last tick a player was near it.
	var seen: int = 0
	## Whether it is about to unload. It stays if a player comes back in time.
	var unloading: bool = false
	## The chunk's center in world space.
	var center: Vector3 = Vector3.ZERO
	## A stable key for saving this chunk, made from its coordinate and dimension.
	var key: String = ""


class _Hub:
	extends RefCounted
	@warning_ignore("unused_signal")
	signal loading(chunk: _Chunk)
	@warning_ignore("unused_signal")
	signal unloading(chunk: _Chunk)


## Side length of a chunk in meters.
static var size: float = 16.0
## How many ticks a chunk with no viewer near it stays loaded.
static var linger: int = 60


# Kept by the main loop, not a static var, which would leak it and this script at exit
static func _get_hub() -> _Hub:
	var loop := Engine.get_main_loop()
	var made: _Hub = loop.get_meta(&"_purr_chunks_hub") if loop.has_meta(&"_purr_chunks_hub") else null
	if made == null:
		made = _Hub.new()
		loop.set_meta(&"_purr_chunks_hub", made)
	return made


## Emitted for a chunk on the tick it is created. Handle it with `#@on(Chunks.loading)`, and fill the chunk there.
static var loading: Signal:
	get:
		return Signal(_get_hub(), &"loading")

## Emitted for a chunk after no viewer has been near it for `Chunks.linger` ticks. Save it there.
static var unloading: Signal:
	get:
		return Signal(_get_hub(), &"unloading")


## The coordinate of the chunk that contains a position.
static func chunk_at(pos: Vector3, chunk_size: float) -> Vector3i:
	return Vector3i(floori(pos.x / chunk_size), floori(pos.y / chunk_size), floori(pos.z / chunk_size))


## Loads the chunks around `target`, `radius` chunks each way, and sends them to `player`. Simulated code only.
static func set_viewer(_target: Node, _player: int, _radius: Vector3i = Vector3i(2, 1, 2), _dimension: int = 0) -> void:
	_Only.say("Chunks.set_viewer")


## Stops `target` from loading chunks. Simulated code only.
static func remove_viewer(_target: Node) -> void:
	_Only.say("Chunks.remove_viewer")


## Sends `target` only to players who can see `chunk`. Simulated code only.
static func attach(_target: Node, _chunk: _Chunk) -> void:
	_Only.say("Chunks.attach")
