class_name ChunkVault
extends SimulatedIdentity


func _ready() -> void:
	Simulated.on(Chunks.loading, _fill)


func _fill(chunk: Chunks.Chunk) -> void:
	Visibility.set_component(self, ChunkVault, Audience.none)
	Chunks.attach(self, chunk)
	var group := Visibility.create_group(Audience.all)
	var a := preload("res://chunk_vault.tscn").instantiate() as ChunkVault
	Visibility.set_group(a, group)
	if chunk.at.x == 0:
		Chunks.attach(a, chunk)
	add_child(a)
	var b := preload("res://chunk_vault.tscn").instantiate() as ChunkVault
	Chunks.attach(b, chunk)
	Visibility.set_group(b, group)
	add_child(b)
	Chunks.attach(b, chunk)
