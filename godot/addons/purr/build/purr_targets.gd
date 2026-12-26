## Written by tools/targets.mjs from frontends/targets.json: change the list, and run it.
## What purr builds games for, and from which systems: the one list every engine's package has.
@tool
class_name PurrTargets
extends RefCounted

const ALL: Array[Dictionary] = [
	{"system": "windows", "cpus": ["x86_64"], "flag": "", "from": ["windows"]},
	{"system": "linux", "cpus": ["x86_64"], "flag": "--linux", "from": ["windows", "linux", "macos"]},
	{"system": "macos", "cpus": ["universal", "arm64", "x86_64"], "flag": "", "from": ["macos"]},
	{"system": "android", "cpus": ["arm64"], "flag": "--android", "from": ["windows", "linux", "macos"]},
	{"system": "android", "cpus": ["x86_64"], "flag": "--android", "from": ["windows", "linux", "macos"]},
	{"system": "ios", "cpus": ["arm64"], "flag": "--ios", "from": ["windows", "linux", "macos"]},
	{"system": "web", "cpus": ["wasm32"], "flag": "--web", "from": ["windows", "linux", "macos"]},
]


## The system this editor runs on, as the list names it
static func here() -> String:
	return str({"Windows": "windows", "Linux": "linux", "macOS": "macos"}.get(OS.get_name(), ""))


## Whether a game for `system` (windows, linux, macos, android, ios, web) is built on `from`
static func builds(system: String, from := here()) -> bool:
	for t in ALL:
		if t.system == system and from in t.from:
			return true
	return false


## The CPUs an export for `system` can be for, the one to pick first: x86_64, arm64, universal (a Mac's both) or wasm32
static func cpus(system: String) -> PackedStringArray:
	var found := PackedStringArray()
	for t in ALL:
		if t.system == system:
			found.append_array(PackedStringArray(t.cpus))
	return found


## What purr is asked for `system` with: "--linux", or "" where it's the system purr runs on
static func flag(system: String) -> String:
	for t in ALL:
		if t.system == system:
			return t.flag
	return ""
