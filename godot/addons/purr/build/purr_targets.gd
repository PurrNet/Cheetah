## Written by tools/targets.mjs from frontends/targets.json: change the list, and run it.
## What purr builds games for, and from which systems: the one list every engine's package has.
@tool
class_name PurrTargets
extends RefCounted

const ALL: Array[Dictionary] = [
	{"system": "windows", "cpu": "x86_64", "flag": "", "from": ["windows"]},
	{"system": "linux", "cpu": "x86_64", "flag": "--linux", "from": ["windows", "linux", "macos"]},
	{"system": "macos", "cpu": "arm64", "flag": "", "from": ["macos"]},
	{"system": "android", "cpu": "arm64", "flag": "--android", "from": ["windows", "linux", "macos"]},
	{"system": "android", "cpu": "x86_64", "flag": "--android", "from": ["windows", "linux", "macos"]},
	{"system": "ios", "cpu": "arm64", "flag": "--ios", "from": ["windows", "linux", "macos"]},
	{"system": "web", "cpu": "wasm32", "flag": "--web", "from": ["windows", "linux", "macos"]},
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


## The CPUs a game for `system` is built for: x86_64, arm64 or wasm32
static func cpus(system: String) -> PackedStringArray:
	var found := PackedStringArray()
	for t in ALL:
		if t.system == system:
			found.append(t.cpu)
	return found


## What purr is asked for `system` with: "--linux", or "" where it's the system purr runs on
static func flag(system: String) -> String:
	for t in ALL:
		if t.system == system:
			return t.flag
	return ""
