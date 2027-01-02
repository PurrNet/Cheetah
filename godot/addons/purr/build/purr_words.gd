# Written by tools/purr_words.mjs from purrc's lists; run it again after a change to them.
extends RefCounted

# Purr's words: such a name is written `@name`, but after a `.`
const WORDS := {
	"component": true, "singleton": true, "system": true, "mut": true, "var": true, "with": true, "without": true, "if": true, "else": true, "return": true, "true": true,
	"false": true, "switch": true, "case": true, "default": true, "break": true, "while": true, "for": true, "foreach": true, "parallel": true, "indexed": true, "continue": true,
	"this": true, "fail": true, "try": true, "await": true, "is": true, "null": true,
}

# Words only before another name, so only a type or a function named so is written `@name`
const LEADING := {
	"asset": true, "async": true, "at": true, "build": true, "by": true, "cached": true, "chunk": true, "command": true, "const": true, "data": true, "dev": true, "entity": true,
	"enum": true, "event": true, "extern": true, "external": true, "extrapolate": true, "fails": true, "flags": true, "get": true, "given": true, "has": true, "in": true,
	"input": true, "local": true, "lookup": true, "loose": true, "machine": true, "namespace": true, "offered": true, "offset": true, "operator": true, "out": true,
	"override": true, "ownership": true, "predict": true, "prefab": true, "prepare": true, "previous": true, "query": true, "sample": true, "sanitize": true, "scene": true,
	"set": true, "settings": true, "shared": true, "struct": true, "tree": true, "tweak": true, "using": true, "verified": true, "view": true, "virtual": true, "where": true,
	"worker": true,
}

# What the language has built in: no type, function or constant can be named so
const BUILTIN := {
	"bool": true, "byte": true, "char": true, "int": true, "long": true, "int2": true, "int3": true, "int4": true, "float": true, "float2": true, "float3": true, "float4": true,
	"double": true, "double2": true, "double3": true, "double4": true, "double2x2": true, "double3x3": true, "double4x4": true, "quaternion": true, "float2x2": true,
	"float3x3": true, "float4x4": true, "Entity": true, "LocalEntity": true, "PlayerID": true, "Color": true, "Rect": true, "Resident": true, "Task": true,
	"LocalTask": true, "Math": true, "Devices": true, "Spawn": true, "Send": true, "Scene": true, "Frame": true, "File": true, "Directory": true, "Path": true,
	"Application": true, "Storage": true, "Web": true, "Json": true, "Action": true, "string": true, "Debug": true, "Transform": true, "Visibility": true,
	"VisibilityGroup": true, "Audience": true, "Shards": true, "defined": true, "define": true,
}

# ...and its generic types
const GENERIC := {
	"Asset": true, "List": true, "Map": true, "Set": true, "Grid2": true, "Grid3": true, "Mesh": true, "SkinnedMesh": true, "fails": true,
}

# What every match declares: a game's own in the global namespace can't be named so
const ENGINE := {
	"World": true, "Time": true, "ViewTime": true, "Random": true, "Owner": true, "Prediction": true, "LateJoiners": true, "IOError": true, "Vertex": true, "Vertex3": true,
	"WorkerPriority": true, "SessionState": true, "DisconnectReason": true, "Session": true, "Connected": true, "Disconnected": true,
	"EarlySpawned": true, "Destroyed": true, "PlayerJoined": true, "PlayerLeft": true, "Forgotten": true, "Shown": true, "Hidden": true, "Spawned": true,
	"WebRequest": true, "WebResponse": true, "BakedFrame": true, "BakedClip": true, "BakedPoses": true, "BakedFader": true, "BakedVertex": true,
	"BakedInstance": true,
}
