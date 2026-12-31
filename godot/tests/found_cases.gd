## The scenes that simulated code loads by a path worked out as the game runs, as the build finds them in the project and the
## lowering writes them (PurrBuild._found_scenes, PurrLower._find_scenes), and which of them an export would leave out. Run by
## purr_godot_lower.
extends SceneTree

const DIR := "res://tests/found_case/"
const ITEM := "class_name FoundCaseItem\nextends SimulatedIdentity\n\n@export var damage := 1\n"
const BOW := "class_name FoundCaseBow\nextends FoundCaseItem\n\nvar arrows := 3\n"
const ROCK := "class_name FoundCaseRock\nextends SimulatedIdentity\n\nvar weight := 3\n"
const MAKER := "class_name FoundCaseMaker\nextends SimulatedIdentity\n\n@export var id := \"sword\"\n@export var rock: PackedScene\n\n\n#@simulate\nfunc _step(_delta: float) -> void:\n%s"
const MAKES := "\tadd_child(load(\"res://tests/found_case/%s.tscn\" % id).instantiate() as FoundCaseItem)\n"

var failed := 0
var cases := 0
var asked := 0


func _initialize() -> void:
	DirAccess.make_dir_recursive_absolute(DIR + "deep")
	DirAccess.remove_absolute(DIR + "wrong.tscn")   # an earlier run's
	for script: Array in [["item", ITEM], ["bow", BOW], ["rock", ROCK]]:
		_write(DIR + script[0] + ".gd", script[1].replace("extends FoundCaseItem", "extends \"%sitem.gd\"" % DIR))   # (no class names are known of files this new)
	_scene("sword", "item")
	_scene("deep/bow", "bow")
	_scene("rock", "rock")
	_write(DIR + "plain.tscn", "[gd_scene format=3]\n\n[node name=\"Plain\" type=\"Node3D\"]\n")
	_write(DIR + "great_sword.tscn", "[gd_scene format=3]\n\n[ext_resource type=\"PackedScene\" path=\"%ssword.tscn\" id=\"1\"]\n\n[node name=\"Great\" instance=ExtResource(\"1\")]\ndamage = 9\n" % DIR)
	_write(DIR + "room.tscn", "[gd_scene format=3]\n\n[ext_resource type=\"PackedScene\" path=\"%ssword.tscn\" id=\"1\"]\n\n[node name=\"Room\" type=\"Node3D\"]\n\n[node name=\"Sword\" parent=\".\" instance=ExtResource(\"1\")]\n" % DIR)

	_case("every scene with the class at its root, or one that extends it", MAKES, ["deep/bow", "great_sword", "sword"],
		["GodotScenes.Named(", "if (path == \"res://tests/found_case/deep/bow.tscn\") return 0;", "if (path == \"res://tests/found_case/sword.tscn\") return 2;",
		"damage = 9"])
	_case("no other scene is looked for where each path is written out",
		"\tadd_child(load(\"res://tests/found_case/sword.tscn\").instantiate() as FoundCaseItem)\n", ["sword"], [], [], ["Named("])
	_check("a build whose paths are written out asks for none", asked, 0)
	_case("a scene code names too is loaded with the game", "\tif id == \"\":\n\t\tadd_child(preload(\"res://tests/found_case/sword.tscn\").instantiate() as FoundCaseItem)\n" + MAKES,
		["sword", "deep/bow", "great_sword"], ["if (path == \"res://tests/found_case/sword.tscn\") return 0;"], [], [], ["deep/bow", "great_sword"])
	_case("kept in a variable, and none there", "\tvar scene: PackedScene = load(\"res://tests/found_case/%s.tscn\" % id)\n\tif scene == null:\n\t\treturn\n\tvar made := scene.instantiate() as FoundCaseItem\n\tmade.damage = 2\n\tadd_child(made)\n",
		["deep/bow", "great_sword", "sword"], ["GodotScenes.Named("])
	_case("every scene of a class, by their paths", "\tfor scene in Simulated.scenes(FoundCaseItem):\n\t\tadd_child(scene.instantiate() as FoundCaseItem)\n",
		["deep/bow", "great_sword", "sword"], ["return [0, 1, 2];"])
	_case("...in that order whichever code names first", "\tif id == \"\":\n\t\tadd_child(preload(\"res://tests/found_case/sword.tscn\").instantiate() as FoundCaseItem)\n\tvar one := Simulated.scenes(FoundCaseItem).pick_random()\n\tadd_child(one.instantiate() as FoundCaseItem)\n",
		["sword", "deep/bow", "great_sword"], ["return [1, 2, 0];"], [], [], ["deep/bow", "great_sword"])
	_case("...of one that others extend, alone", "\tvar one := Simulated.scenes(FoundCaseBow)[0]\n\tadd_child(one.instantiate() as FoundCaseBow)\n",
		["deep/bow"], ["return [0];"])
	_case("the scenes of what is no class", "\tvar one := Simulated.scenes(id)\n\tprint(one.size())\n", [], [], ["PGD0068 "])
	_case("a path that is no text", "\tadd_child(load(3).instantiate() as FoundCaseItem)\n", [], [], ["PGD0070 "])
	_case("a preload, whose path Godot reads as it compiles", "\tadd_child(preload(id).instantiate() as FoundCaseItem)\n", [], [], ["PGD0070 "])
	_case("a scene to change to is one by its path", "\tget_tree().change_scene_to_packed(load(id))\n", [], [], ["PGD0112 "])

	# One that can't be in the match yet stops no build: nothing may ever make it
	_write(DIR + "wrong.tscn", "[gd_scene format=3]\n\n[ext_resource type=\"Script\" path=\"%sitem.gd\" id=\"1\"]\n[ext_resource type=\"Script\" path=\"res://addons/purr/runtime/purr_player_spawner_3d.gd\" id=\"2\"]\n\n[node name=\"Wrong\" type=\"Node3D\"]\nscript = ExtResource(\"1\")\n\n[node name=\"Spawner\" type=\"Node3D\" parent=\".\"]\nscript = ExtResource(\"2\")\n" % DIR)
	_case("one the match can't have is a warning, and left out", MAKES, ["deep/bow", "great_sword", "sword"], [], ["PGD0129 "], ["wrong.tscn"])
	DirAccess.remove_absolute(DIR + "wrong.tscn")
	_write(DIR + "wrong.tscn", "[gd_scene format=3]\n\n[ext_resource type=\"Script\" path=\"%sitem.gd\" id=\"1\"]\n[sub_resource type=\"WorldBoundaryShape3D\" id=\"2\"]\n\n[node name=\"Wrong\" type=\"Node3D\"]\nscript = ExtResource(\"1\")\n\n[node name=\"Body\" type=\"RigidBody3D\" parent=\".\"]\n\n[node name=\"Shape\" type=\"CollisionShape3D\" parent=\"Body\"]\nshape = SubResource(\"2\")\n" % DIR)
	_case("...and out of the list", "\tfor scene in Simulated.scenes(FoundCaseItem):\n\t\tadd_child(scene.instantiate() as FoundCaseItem)\n",
		["deep/bow", "great_sword", "sword", "wrong"], ["return [0, 1, 2];"], ["PGD0087 "])
	_case("...as is one whose shapes the match hasn't", MAKES, ["deep/bow", "great_sword", "sword", "wrong"], ["damage = 9"], ["PGD0087 "], ["(path == \"res://tests/found_case/wrong.tscn\")"])

	# A field may hold a Resource of a class that extends the one it names: its row says which, and one whose script has no name is said
	_write(DIR + "blade.gd", "extends Resource\n\n@export var damage := 1\n")
	_write(DIR + "long_blade.gd", "extends \"%sblade.gd\"\n" % DIR)
	var rows := PurrBuildResources.new([{"name": "Blade", "file": DIR + "blade.gd", "fields": []}], func(_value: Variant, _shape: int) -> String: return "")
	for script: String in ["blade", "long_blade"]:
		_check("the row of a " + script, rows.row(_held(script)), "default" if script == "long_blade" else "Blade.Row_tests__found_case__blade")
	_check("...and one whose script has no class name is said", rows.problems.size(), 1)
	_check("...with what to do", rows.problems.size() == 1 and rows.problems[0].message.contains("long_blade.tres") and rows.problems[0].message.contains("extends Blade"), true)
	rows = PurrBuildResources.new([{"name": "Blade", "file": DIR + "blade.gd", "row": "Blade", "number": 1, "last": 2, "fields": []},
		{"name": "LongBlade", "file": DIR + "long_blade.gd", "row": "Blade", "number": 2, "last": 2, "fields": []}], func(_value: Variant, _shape: int) -> String: return "")
	for script: String in ["blade", "long_blade"]:
		_check("the row of a named " + script, rows.row(_held(script)), "Blade.Row_tests__found_case__" + script)
	_check("a path of the first class gives either, and one of the second its own", [rows.text(["Blade"]).count("if (path =="), rows.text(["LongBlade"]).count("if (path ==")], [2, 1])

	var scenes := ["res://a/sword.tscn", "res://b/bow.tscn"]
	_check("an export of everything has them", PurrExport.left_out(scenes, 0, [], "", ""), [])
	_check("one of chosen scenes lacks the others", PurrExport.left_out(scenes, 1, ["res://a/sword.tscn"], "", ""), ["res://b/bow.tscn"])
	_check("...but not what a chosen one has", PurrExport.left_out([DIR + "sword.tscn", DIR + "rock.tscn"], 1, [DIR + "room.tscn"], "", ""), [DIR + "rock.tscn"])
	_check("...nor what its filter adds", PurrExport.left_out(scenes, 1, [], "b/*, *.json", ""), ["res://a/sword.tscn"])
	_check("one that leaves chosen files out lacks those", PurrExport.left_out(scenes, 3, ["res://a/sword.tscn"], "", ""), ["res://a/sword.tscn"])
	_check("...and what a filter leaves out", PurrExport.left_out(scenes, 0, [], "", "*bow.tscn"), ["res://b/bow.tscn"])
	_check("what the match's code loads", PurrExport.loaded_in({"scenes": [{"path": "res://a.tscn", "found": true}, {"path": "res://b.tscn"},
		{"path": "res://c.tscn", "found": true, "unfit": true}], "rows_loaded": ["res://knife.tres"]}), ["res://a.tscn", "res://knife.tres"])
	print("%d of %d scenes found by their paths as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _scene(name: String, script: String) -> void:
	_write(DIR + name + ".tscn", "[gd_scene format=3]\n\n[ext_resource type=\"Script\" path=\"%s%s.gd\" id=\"1\"]\n\n[node name=\"%s\" type=\"Node3D\"]\nscript = ExtResource(\"1\")\n" % [DIR, script, name.get_file().to_pascal_case()])


func _check(what: String, got: Variant, want: Variant) -> void:
	cases += 1
	if got != want:
		failed += 1
		printerr("FAIL %s: got %s, wanted %s" % [what, got, want])


# `body`: the maker's step. `made`: the scenes the match has, in their order; `found`: those the runner loads as they're first
# made, every one if it isn't said
func _case(name: String, body: String, made: Array, want := [], problems := [], unwanted := [], found: Variant = null) -> void:
	cases += 1
	asked = 0
	var scripts := [{"path": DIR + "item.gd", "text": ITEM}, {"path": DIR + "bow.gd", "text": BOW}, {"path": DIR + "rock.gd", "text": ROCK},
		{"path": DIR + "maker.gd", "text": MAKER.replace("%s", body)}]
	var simulated := {}
	for s: Dictionary in scripts:
		simulated[s.path] = true
	var build := PurrBuild.new()
	var lower := PurrLower.new()
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.level_reader = func(path: String) -> Variant: return build._scene_nodes(path, simulated)
	lower.scenes_finder = func(roots: Dictionary) -> Dictionary:
		asked += 1
		return build._found_scenes(roots, simulated)
	lower.lower(scripts, [], {}, "Test")
	var said := (build.diagnostics + lower.errors + lower.warnings).map(func(e: Dictionary) -> String: return "%s %s" % [e.code, e.message])
	var wrong := PackedStringArray()
	if said.size() != problems.size():
		wrong.append("wanted %d problems, and got %s" % [problems.size(), said])
	for p: String in problems:
		if not said.any(func(s: String) -> bool: return s.begins_with(p)):
			wrong.append("no problem says `%s`: %s" % [p, said])
	var refused := not lower.errors.is_empty()
	if refused != made.is_empty():
		wrong.append("%s" % ["it is refused" if refused else "it isn't refused"])
	if not refused:
		var has := lower.scenes.map(func(s: Dictionary) -> String: return s.path.trim_prefix(DIR).trim_suffix(".tscn"))
		if has != made:
			wrong.append("the match has %s, and should have %s" % [has, made])
		var late := lower.scenes.filter(func(s: Dictionary) -> bool: return s.get("found", false)).map(func(s: Dictionary) -> String: return s.path.trim_prefix(DIR).trim_suffix(".tscn"))
		var should: Array = found if found != null else (made if asked > 0 else [])
		if late != should:
			wrong.append("%s are loaded as they're first made, and %s should be" % [late, should])
	for w: String in want:
		if not w in lower.text:
			wrong.append("the Purr hasn't `%s`" % w)
	for w: String in unwanted:
		if w in lower.text:
			wrong.append("the Purr has `%s`" % w)
	if not wrong.is_empty():
		failed += 1
		printerr("FAIL %s:\n    %s\n%s" % [name, "\n    ".join(wrong), lower.text.get_slice("namespace GodotScenes", 1).left(1500)])
	elif not refused and OS.get_cmdline_user_args().size() == 1:
		var out := OS.get_cmdline_user_args()[0]
		DirAccess.make_dir_recursive_absolute(out)
		_write(out.path_join("%d.purr" % cases), lower.text)


# One of a script's, as a file would have it
func _held(script: String) -> Resource:
	var one := Resource.new()
	one.set_script(load(DIR + script + ".gd"))
	one.take_over_path(DIR + script + ".tres")
	return one
