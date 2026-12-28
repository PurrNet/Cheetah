class_name WorldStreamer
extends SimulatedIdentity

static var loaded_count: int = 0
static var last_key: String = ""


#@on(early_spawned)
func _setup() -> void:
	Chunks.size = 32.0
	Chunks.linger = 30
	Chunks.set_viewer(self, owner_id, Vector3i(2, 1, 2))


#@on(Chunks.loading)
func _fill(chunk: Chunks.Chunk) -> void:
	loaded_count += 1
	last_key = chunk.key
	var c := chunk.center
	var idx := Chunks.chunk_at(c, Chunks.size)
	if idx.x == chunk.at.x:
		loaded_count += 0


#@on(Chunks.unloading)
func _save(chunk: Chunks.Chunk) -> void:
	if chunk.unloading:
		loaded_count -= 1
