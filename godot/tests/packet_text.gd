## Exercise the same lazy packet across frames. Handle 1 belongs only to its own packet.
extends SceneTree

var frame := PackedByteArray()


func is_running() -> bool:
	return true


func view() -> PackedByteArray:
	return frame


func _initialize() -> void:
	var numbers := PackedInt32Array([2, 3, 7, 5])
	for type in ["List<int>", "List<PlayerID>"]:
		var slots := PackedInt32Array([-1, 0, 0] if type == "List<int>" else [1, 0, 0])
		var cases := [numbers, PackedInt32Array([2, 7, 5]), slots, PackedInt32Array(), numbers, null]
		var field := {"name": "readers", "kind": "list", "type": type, "offset": 0, "size": 8, "element": 4, "shape": 1}
		if not _check(field, cases):
			quit(1)
			return
	var note := {"name": "note", "kind": "text", "type": "string", "offset": 0, "size": 8, "shape": 0}
	quit(0 if _check(note, ["sealed", "café", "", null]) else 1)


func _check(field: Dictionary, cases: Array) -> bool:
	var schema := PurrSchema.new()
	schema.shapes = [{"type": "string", "kind": "text", "size": 8}] if field.kind == "text" else [
		{"type": "int", "kind": "int", "dim": 1, "size": 4} if field.type == "List<int>" else {"type": "PlayerID", "kind": "player", "size": 4},
		{"type": field.type, "kind": "list", "size": 8, "item": 0}]
	schema.types = [{"name": "Vault", "fields": [field]}]
	var packet := PurrPacket.new()
	for expected in cases:
		frame = _frame(expected)
		packet._set_header(self, schema, 1, 1, 0.0, true)
		var components: Dictionary = packet.entities[0].components
		if expected == null:
			if components.has("Vault"):
				push_error("Hidden vault survived the frame change")
				return false
		else:
			var value: Variant = components.Vault[field.name]
			if field.type == "List<PlayerID>":   # An Array, as Godot has no packed array of players
				expected = Array(expected)
			if typeof(value) != typeof(expected) or value != expected:
				push_error("%s expected %s, got %s" % [field.type, str(expected), str(value)])
				return false
	return true


# One entity, optionally a component with one handle, then its STRINGS table.
func _frame(value: Variant) -> PackedByteArray:
	var bytes := PackedByteArray()
	var at := PurrPacket.HEADER + PurrPacket.ENTITY
	bytes.resize(at)
	bytes.encode_u32(0, PurrPacket.MAGIC)
	bytes.encode_u32(4, PurrPacket.VERSION)
	bytes.encode_u32(36, 1)
	bytes.encode_u32(PurrPacket.HEADER + 20, PurrPacket.NONE)
	bytes.encode_u32(PurrPacket.HEADER + 24, PurrPacket.NONE)
	if value != null:
		bytes.encode_u32(40, 1)
		bytes.resize(at + PurrPacket.SECTION + 16)
		bytes.encode_u32(at, PurrPacket.COMPONENT)
		bytes.encode_u32(at + 8, 1)
		bytes.encode_u32(at + 12, 8)
		bytes.encode_u32(at + 16, 16)
		if not value.is_empty():
			bytes.encode_u32(40, 2)
			bytes.encode_u32(at + PurrPacket.SECTION + 8, 1)
			at = bytes.size()
			var body: PackedByteArray = value.to_utf8_buffer() if value is String else value.to_byte_array()
			bytes.resize(at + PurrPacket.SECTION + 8)
			bytes.encode_u32(at, PurrPacket.STRINGS)
			bytes.encode_u32(at + 8, 1)
			bytes.encode_u32(at + 16, 8 + body.size())
			bytes.encode_u32(at + PurrPacket.SECTION + 4, body.size())
			bytes.append_array(body)
	bytes.encode_u32(16, bytes.size())
	return bytes
