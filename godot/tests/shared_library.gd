## Run in the disposable lower project, using one library for both Godot frontends.
extends SceneTree

const SCRIPT := """class_name Fighter\nextends SimulatedIdentity

var stats: Combat.Stats
var kind: Combat.Kind

#@simulate
func _tick(_delta: float) -> void:
	stats = Combat.create_stats(100)
	stats.health -= Combat.calculate_damage(10, stats.armor)
	kind = Combat.Kind.Heavy
"""


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	var library := "res://Combat.purr"
	if not ProjectSettings.get_global_class_list().any(func(c): return c["class"] == "Combat"):
		printerr("The first editor import did not register the shared Combat namespace.")
		quit(1)
		return
	var shared := PurrBuild.Shared.new()
	if not shared.prepare(args[0], false):
		printerr(shared.error)
		quit(1)
		return
	var lower := PurrLower.new()
	lower.shared_types = shared.types
	lower.shared_helpers = shared.helpers
	lower.lower([{"path": "res://fighter.gd", "text": SCRIPT}], [], {}, "Test")
	if not lower.errors.is_empty() or not lower.text.contains("fighter.stats.health -= Combat.CalculateDamage(10, fighter.stats.armor)") \
			or not lower.text.contains("Combat.Stats stats;") or not lower.text.contains("fighter.kind = Combat.Kind.Heavy;") \
			or not lower.text.contains("fighter.stats = Combat.CreateStats(100);"):
		printerr(lower.errors, lower.text)
		quit(1)
		return
	if not load("res://Combat.purr.gd").can_instantiate():
		quit(1)
		return
	# Rechecking the same input must also return the signatures, then a broken edit must fail repeatedly.
	var cached := PurrBuild.Shared.new()
	if not cached.prepare(args[0], false) or not cached.helpers.has("Combat.calculate_damage"):
		printerr("missing cached function")
		quit(1)
		return
	var broken := FileAccess.open(library, FileAccess.WRITE)
	broken.store_string("namespace Combat; struct Stats {")
	broken.close()
	for i in 2:
		if cached.prepare(args[0], false) or not cached.error.contains("Combat.purr"):
			printerr("invalid library should fail at its source", cached.error)
			quit(1)
			return
	DirAccess.copy_absolute(args[1], ProjectSettings.globalize_path(library))
	# A C#-only project: C# bindings, and the GDScript ones go with the id Godot gave them (a .uid left behind names a
	# file that's gone: "Cannot open file 'res://GolfRules.purr.gd'")
	_put("res://Combat.purr.gd.uid", "uid://purrsharedtest\n")
	var cs := PurrBuild.Shared.new()
	if not cs.prepare(args[0], true, cs.discover(), false) or not cs.files["PurrShared.g.cs"].contains("public static int CalculateDamage") \
			or FileAccess.file_exists("res://Combat.purr.gd") or FileAccess.file_exists("res://Combat.purr.gd.uid"):
		printerr("a C# project's bindings, with no GDScript ones or their ids left: ", cs.error)
		quit(1)
		return
	# A project in both languages (a C# HUD over a GDScript simulation): both bindings, and the GDScript lowering's
	# signatures
	var both := PurrBuild.Shared.new()
	if not both.prepare(args[0], true, both.discover(), true) or not FileAccess.file_exists("res://PurrShared.g.cs") \
			or not FileAccess.file_exists("res://Combat.purr.gd") or not both.helpers.has("Combat.calculate_damage") \
			or not FileAccess.get_file_as_string("res://PurrShared.g.cs").contains("public static int CalculateDamage"):
		printerr("both languages' bindings: ", both.error)
		quit(1)
		return
	_put("res://PurrShared.g.cs.uid", "uid://purrsharedtestcs\n")
	DirAccess.remove_absolute(ProjectSettings.globalize_path(library))
	if not PurrBuild.Shared.new().prepare(args[0], false) or FileAccess.file_exists("res://PurrShared.g.cs") \
			or FileAccess.file_exists("res://PurrShared.g.cs.uid") \
			or FileAccess.file_exists("res://Combat.purr.gd") or FileAccess.file_exists(PurrBuild.SOURCE + "/shared/Combat.purr"):
		printerr("old shared declarations or sources survived removal")
		quit(1)
		return
	if not _package(args[0], args[1]) or not _nodes(args[0]):
		quit(1)
		return
	print("Shared library lowered and removed")
	quit(0)


# Components' nodes: a script each, in the language asked for, with an id that its component's name gives it, so scenes
# keep it in either language; and none of them, nor their folders, once the components are gone
func _nodes(exe: String) -> bool:
	var library := "res://Duel.purr"
	_put(library, "namespace Duel { component Player { int health = 100; } component Spin { float speed = 1; } }\ncomponent Lone { int left = 3; }\n")
	var gd := ["Duel.Player.gd", "Duel.Spin.gd", "Lone.gd"]
	var cs := ["Duel/DuelPlayer.cs", "Duel/DuelSpin.cs", "Lone.cs"]
	var ids := []
	for csharp in [false, true, false]:
		var shared := PurrBuild.Shared.new()
		if not shared.prepare(exe, csharp, shared.discover(), not csharp, csharp) or shared.has_csharp_nodes() != csharp:
			printerr("components' nodes: ", shared.error)
			return false
		for i in gd.size():
			var there := PurrSchema.NODES.path_join((cs if csharp else gd)[i])
			var gone := PurrSchema.NODES.path_join((gd if csharp else cs)[i])
			var id := FileAccess.get_file_as_string(there + ".uid").strip_edges()
			if ids.size() == i:
				ids.append(id)
			if not FileAccess.file_exists(there) or FileAccess.file_exists(gone) or FileAccess.file_exists(gone + ".uid") \
					or not id.begins_with("uid://") or ids[i] != id or ids.count(id) != 1:
				printerr("%s with its component's own id, and no %s: '%s' of %s" % [there, gone, id, ids])
				return false
		if DirAccess.dir_exists_absolute(ProjectSettings.globalize_path(PurrSchema.NODES.path_join("Duel"))) != csharp:
			printerr("the folder of a namespace's C# nodes, there with them alone")
			return false
	# A file of the developer's own, where one goes
	var own := PurrSchema.NODES.path_join("Lone.gd")
	_put(own, "extends Node\n")
	var refused := PurrBuild.Shared.new()
	if refused.prepare(exe, false) or not refused.error.contains("move " + own) or FileAccess.get_file_as_string(own) != "extends Node\n":
		printerr("a script of the developer's own where a node's goes: ", refused.error)
		return false
	DirAccess.remove_absolute(ProjectSettings.globalize_path(own))
	if not PurrBuild.Shared.new().prepare(exe, false) or not FileAccess.file_exists(own):
		printerr("the node's own script, once the developer's was moved")
		return false
	DirAccess.remove_absolute(ProjectSettings.globalize_path(library))
	if not PurrBuild.Shared.new().prepare(exe, false) or DirAccess.dir_exists_absolute(ProjectSettings.globalize_path(PurrSchema.NODES)):
		printerr("nodes left of components that are gone: ", DirAccess.get_files_at(PurrSchema.NODES))
		return false
	return true


# The line of a script that uses what GDScript can't have of a library is told why, once and in no other words
const LACKING := """
void Mutate(mut Stats s) { s.health += 1; }
struct Bad { long score; int kept; }
T Identity<T>(T a) { return a; }
struct Pair<T> { T a; T b; }
struct Thing { int hp; bool Alive() { return hp > 0; } }
struct Node3D { int hp; }
"""
const USES := {
	"stats.health = bad.kept": "",
	"Combat.mutate(stats)": "Combat.Mutate: GDScript can't have a function that changes what it's given, as 's'",
	"stats.health = bad.score": "Combat.Bad: GDScript can't have the field 'score', a long",
	"bad.score = 1": "Combat.Bad: GDScript can't have the field 'score', a long",
	"stats.health = Combat.identity(4)": "Combat.Identity: GDScript can't have a generic one",
	"var pair := Combat.Pair.new()": "Combat.Pair: GDScript can't have a generic one",
	"var pair: Combat.Pair": "Combat.Pair: GDScript can't have a generic one",
	"var pairs: Array[Combat.Pair] = []": "Combat.Pair: GDScript can't have a generic one",
	"if thing.alive(): stats.health = 1": "Combat.Thing: GDScript can't have the method 'Alive'",
	"var mob := Combat.Node3D.new()": "Combat.Node3D: GDScript has 'Node3D' for itself",
	"stats.health = bare()": "Bare: GDScript can't have what is shared outside a namespace",
	"stats.health = Music.play()": "Music.Play: GDScript has 'Music' for itself",
}


func _uses(exe: String, source: String, original: String) -> bool:
	_put(source, original + LACKING)
	var bare := "res://Bare.purr"   # The project's own: a package has its namespace
	var music := "res://Music.purr"
	_put(bare, "int Bare() { return 1; }\n")
	_put(music, "namespace Music; int Play() { return 1; }\n")
	ProjectSettings.set_setting("autoload/Music", "*res://music.gd")
	var shared := PurrBuild.Shared.new()
	var ready := shared.prepare(exe, false)
	ProjectSettings.set_setting("autoload/Music", null)
	if not ready:
		printerr("a library with what GDScript can't have: ", shared.error)
		return false
	var fits := true
	var fields := "var stats: Combat.Stats\nvar bad: Combat.Bad\nvar thing: Combat.Thing\n"
	var cases := {"var pair: Combat.Pair\n": USES["var pair: Combat.Pair"]}
	for line in USES:
		cases["\n#@simulate\nfunc _tick(_delta: float) -> void:\n\t%s\n" % line] = USES[line]
	for text: String in cases:
		var lower := PurrLower.new()
		lower.shared_types = shared.types
		lower.shared_helpers = shared.helpers
		lower.shared_without = shared.without
		lower.lower([{"path": "res://fighter.gd", "text": "class_name Fighter\nextends SimulatedIdentity\n\n" + fields + text}], [], {}, "Test")
		var said: Array = lower.errors.map(func(e: Dictionary) -> String: return "%s %s" % [e.code, e.message])
		var right: bool = said.is_empty() if cases[text] == "" else said.size() == 1 and said[0].begins_with("PGD0123 " + cases[text]) and said[0].contains(".purr:")
		if not right:
			printerr("expected ", cases[text], " of:", text, "and got: ", "\n".join(said))
			fits = false
	for path in [bare, music]:
		DirAccess.remove_absolute(ProjectSettings.globalize_path(path))
	return fits


# All that a library may hold: a namespace in its own, parameters left out, lists and maps, each value type, a player
const WHOLE := """namespace Combat.Rules;
enum Zone { Near = 1, Far }
struct Mark { Zone zone = Zone.Far; int2 at = int2(1, 2); Color tint = Color(1, 0.5, 0); float4 weights; List<int> hits; Map<Zone, float> worth; Combat.Rules.Inner.Deep deep; }
Mark Place(Mark last, int2 by, int step = 2, Zone zone = Zone.Near) { return last; }
Color Mixed(Color a, float by = 0.5) { return a; }
bool Owns(PlayerID who, List<Mark> of) { return true; }
int HTTP2Code() { return 1; } int Vec3ToInt() { return 1; } int A1b2() { return 1; }
namespace Inner { struct Deep { int hp = 7; } int Dig(Deep at) { return at.hp; } }
"""
const WHOLE_SCRIPT := """class_name Fighter\nextends SimulatedIdentity

var mark: Combat.Rules.Mark
var zones: Dictionary[Combat.Rules.Zone, int] = {}
var tint: Color
var score: int = 0

#@simulate
func _tick(_delta: float) -> void:
	mark = Combat.Rules.place(mark, Vector2i(1, 2))
	mark = Combat.Rules.place(mark, Vector2i(1, 2), 3, Combat.Rules.Zone.Far)
	tint = Combat.Rules.mixed(mark.tint)
	mark.hits.append(mark.at.x)
	mark.worth[Combat.Rules.Zone.Near] = mark.weights.w
	zones[mark.zone] = mark.hits.size()
	var other := Combat.Rules.Mark.new()
	score = Combat.Rules.Inner.dig(other.deep)
	if Combat.Rules.owns(1, [mark, other]):
		score += 1
	if mark.zone > Combat.Rules.Zone.Near:
		score = int(mark.zone) + Combat.Rules.Zone.size()
"""


func _whole(exe: String, source: String) -> bool:
	var before := FileAccess.get_file_as_string(source)
	_put(source, WHOLE)
	var shared := PurrBuild.Shared.new()
	if not shared.prepare(exe, false):
		printerr("a library with every kind of value: ", shared.error)
		return false
	for key in shared.helpers:   # purr's own of Godot's rule (shared_api.c)
		var called: String = shared.helpers[key].name.get_extension().to_snake_case()
		if key.get_extension() != called:
			printerr("%s is %s to Godot, not %s" % [shared.helpers[key].name, called, key.get_extension()])
			return false
	var lower := PurrLower.new()
	lower.shared_types = shared.types
	lower.shared_helpers = shared.helpers
	lower.lower([{"path": "res://fighter.gd", "text": WHOLE_SCRIPT}], [], {}, "Test")
	for line in ["fighter.mark = Combat.Rules.Place(fighter.mark, int2(1, 2));", "Combat.Rules.Place(fighter.mark, int2(1, 2), 3, Combat.Rules.Zone.Far);",
			"fighter.tint = Combat.Rules.Mixed(fighter.mark.tint);", "Map<Combat.Rules.Zone, int> zones", "Combat.Rules.Inner.Dig(other.deep)",
			"Combat.Rules.Owns(PlayerID(0), [fighter.mark, other])", "if (fighter.mark.zone > Combat.Rules.Zone.Near)",
			"fighter.score = int(fighter.mark.zone) + Combat.Rules.Zone.Count();"]:
		if not lower.errors.is_empty() or not lower.text.contains(line):
			printerr("expected ", line, " of ", lower.errors, lower.text)
			return false
	var script := load("res://Combat.purr.gd") as GDScript
	script.source_code = FileAccess.get_file_as_string("res://Combat.purr.gd")
	if script.reload() != OK:
		printerr("Combat.purr.gd isn't GDScript: ", script.source_code)
		return false
	# What a view reads of a fresh one is what the match starts it with
	var mark: RefCounted = script.get_script_constant_map()["Rules"].get_script_constant_map()["Mark"].new()
	if mark.zone != 2 or mark.at != Vector2i(1, 2) or mark.tint != Color(1, 0.5, 0) or mark.deep == null or mark.deep.hp != 7 or mark.hits == null:
		printerr("a shared struct's defaults in GDScript: ", script.source_code)
		return false
	for wrong in [["Combat.Rules.place(mark)", "`Combat.Rules.place` takes 2 to 4 arguments."], ["Combat.Rules.Inner.dig()", "Combat.Rules.Inner.dig"]]:
		lower = PurrLower.new()
		lower.shared_types = shared.types
		lower.shared_helpers = shared.helpers
		lower.lower([{"path": "res://fighter.gd", "text": WHOLE_SCRIPT.replace("score += 1", wrong[0])}], [], {}, "Test")
		if not str(lower.errors).contains(wrong[1]):
			printerr("expected ", wrong[1], ", got ", lower.errors)
			return false
	_put(source, before)
	return true


func _put(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _package(exe: String, fixture: String) -> bool:
	var original := FileAccess.get_file_as_string(fixture)
	var dir := "res://libs/combat"
	var source := dir.path_join("Combat.purr")
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(dir))
	_put(dir.path_join("purr.packages"), "package Combat\n")
	_put(source, original)
	var shared := PurrBuild.Shared.new()
	if not shared.discover().is_empty():
		printerr("package sources were included as loose files")
		return false
	_put("res://purr.packages", "./libs/combat\n")
	var api := "res://Combat.purr.gd"
	_put(api, "# user owned\n")
	if shared.prepare(exe, false) or not shared.error.contains("move") or FileAccess.get_file_as_string(api) != "# user owned\n":
		printerr("unmarked user file must be preserved")
		return false
	DirAccess.remove_absolute(ProjectSettings.globalize_path(api))
	if not shared.prepare(exe, false) or not shared.helpers.has("Combat.calculate_damage") or shared.project_args().is_empty():
		printerr("missing package helpers: ", shared.error)
		return false
	# What GDScript can't have is left out, and the rest works: a script that names it is told why
	for of in [
		["int Change(mut int value) { value += 1; return value; }", "Combat.change", "Combat.Change: GDScript can't have a function that changes what it's given, as 'value'"],
		["struct Stats { int signal; }", "Combat.Stats.signal", "Combat.Stats: GDScript has 'signal' for itself"],
		["int HelpMe() { return 1; } int help_me() { return 2; }", "Combat.help_me", "GDScript can't have two of the name 'help_me'"],
		["T Echo<T>(T value) { return value; }", "Combat.echo", "Combat.Echo: GDScript can't have a generic one"],
		["struct Stats { int hp; bool Alive() { return hp > 0; } }", "Combat.Stats.alive", "Combat.Stats: GDScript can't have the method 'Alive'"],
		# ...and what only this editor knows it has
		["struct Node3D { int hp; }", "Combat.Node3D", "Combat.Node3D: GDScript has 'Node3D' for itself"],
		["struct Stats { int reference; }", "Combat.Stats.reference", "Combat.Stats: GDScript has 'reference' for itself"],
		["int Get(int at) { return at; }", "Combat.get", "Combat.Get: GDScript has 'get' for itself"],
	]:
		_put(source, "namespace Combat;\nint Rest() { return 1; } " + of[0])
		if not shared.prepare(exe, false) or not shared.helpers.has("Combat.rest"):
			printerr("the rest of the library is there beside ", of[0], ", got: ", shared.error)
			return false
		var said: String = shared.without.get(of[1], "")
		if shared.without.size() != 1 or not said.contains(of[2]) or not said.contains("Combat.purr:2"):
			printerr("expected why GDScript can't have ", of[0], ", got: ", shared.without)
			return false
	if not _uses(exe, source, original):
		return false
	_put(source, original)
	if not shared.prepare(exe, false) or not shared.without.is_empty():
		printerr("nothing is left out of a library GDScript can have: ", shared.error, shared.without)
		return false
	var last_good := FileAccess.get_file_as_string(api)
	_put(source, "namespace Combat;\nint Broken( { }")
	if shared.prepare(exe, false) or not shared.error.contains("Combat.purr:2:") or FileAccess.get_file_as_string(api) != last_good:
		printerr("broken package replaced working declarations: ", shared.error)
		return false
	_put(source, original.replace("CalculateDamage", "GetDamage").replace("Normal, Heavy", "Normal, Heavy = 5"))
	if not shared.prepare(exe, false) or not shared.helpers.has("Combat.get_damage") or shared.helpers.has("Combat.calculate_damage") \
			or not FileAccess.get_file_as_string(api).contains("Heavy = 5"):
		printerr("package signature did not recover: ", shared.error)
		return false
	if not shared.prepare(exe, true) or not shared.files["PurrShared.g.cs"].contains("public static int GetDamage"):
		printerr("missing C# package bindings: ", shared.error)
		return false
	if not _whole(exe, source):
		return false
	# An edit to a package's C, which no declaration shows, makes the game an older one too
	var native := dir.path_join("deep/native.c")
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(native.get_base_dir()))
	var inputs := []
	for text in ["int native(void) { return 1; }\n", "int native(void) { return 2; }\n"]:
		_put(native, text)
		if not shared.prepare(exe, false):
			printerr("a package with C: ", shared.error)
			return false
		var read := {}
		PurrBuild._library_inputs(read)
		inputs.append(read)
	var absolute := ProjectSettings.globalize_path(native)
	if not inputs[0].has(absolute) or inputs[0][absolute] == inputs[1][absolute]:
		printerr("a package's C is none of what the game was built from: ", inputs)
		return false
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://purr.packages"))
	if not shared.prepare(exe, false) or not shared.files.is_empty() or FileAccess.file_exists("res://PurrShared.g.cs"):
		printerr("package removal left declarations: ", shared.error)
		return false
	return true
