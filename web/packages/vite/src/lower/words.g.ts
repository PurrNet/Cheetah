// Written by tools/purr_words.mjs from purrc's lists; run it again after a change to them.

/** Purr's words: such a name is written `@name`, but after a `.`. */
export const WORDS: ReadonlySet<string> = new Set([
    "component", "singleton", "system", "mut", "var", "with", "without", "if", "else", "return", "true", "false",
    "switch", "case", "default", "break", "while", "for", "foreach", "parallel", "indexed", "continue", "this", "fail",
    "try", "await", "is", "null",
]);

/** Words only before another name, so only a type or a function named so is written `@name`. */
export const LEADING: ReadonlySet<string> = new Set([
    "asset", "async", "at", "build", "by", "cached", "chunk", "command", "const", "data", "dev", "entity", "enum",
    "event", "extern", "external", "extrapolate", "fails", "flags", "get", "given", "has", "in", "input", "local",
    "lookup", "loose", "machine", "namespace", "offered", "offset", "operator", "out", "override", "ownership",
    "predict", "prefab", "prepare", "previous", "query", "sample", "sanitize", "scene", "set", "settings", "shared",
    "struct", "tree", "tweak", "using", "verified", "view", "virtual", "where", "worker",
]);

/** What the language has built in: no type, function or constant can be named so. */
export const BUILTIN: ReadonlySet<string> = new Set([
    "bool", "byte", "char", "int", "long", "int2", "int3", "int4", "float", "float2", "float3", "float4", "double",
    "double2", "double3", "double4", "double2x2", "double3x3", "double4x4", "quaternion", "float2x2", "float3x3",
    "float4x4", "Entity", "LocalEntity", "PlayerID", "Color", "Rect", "Resident", "Task", "LocalTask", "Math",
    "Devices", "Spawn", "Send", "Scene", "Frame", "File", "Directory", "Path", "Application", "Storage", "Web", "Json",
    "Action", "string", "Debug", "Transform", "Visibility", "VisibilityGroup", "Audience", "Shards", "defined",
    "define",
]);

/** ...and its generic types. */
export const GENERIC: ReadonlySet<string> = new Set([
    "Asset", "List", "Map", "Set", "Grid2", "Grid3", "Mesh", "SkinnedMesh", "fails",
]);

/** What every match declares: a game's own in the global namespace can't be named so. */
export const ENGINE: ReadonlySet<string> = new Set([
    "World", "Time", "ViewTime", "Random", "Owner", "Prediction", "LateJoiners", "IOError", "Vertex", "Vertex3",
    "WorkerPriority", "SessionState", "DisconnectReason", "Session", "Connected", "Disconnected", "EarlySpawned",
    "Destroyed", "PlayerJoined", "PlayerLeft", "Forgotten", "Shown", "Hidden", "Spawned", "WebRequest", "WebResponse",
    "BakedFrame", "BakedClip", "BakedPoses", "BakedFader", "BakedVertex", "BakedInstance",
]);
