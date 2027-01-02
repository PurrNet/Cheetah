## Lowers a game's simulated GDScript to the Purr language, as the Unity package's analyzer lowers C#: a script that
## extends one of the Simulated bases (SimulatedIdentity, SimulatedRigidBody3D, SimulatedAnimatableBody3D,
## SimulatedArea3D, and their 2D counterparts) is a component (its typed fields) and the code that runs in the match
## (those with `#@simulate`, `#@on(...)` or `#@command` above them, plus their helpers); the main
## scene's nodes that carry one, and its static bodies, are the match's entities as the scene places them. What it can't
## lower is an error at the script's own line that says what to write instead.
@tool
class_name PurrLower
extends RefCounted

## The Simulated bases, and the physics body each node of one is: "" none (a Transform), or Box3D's (Box2D's for the
## 2D ones: FLAT_BASES)
const BASES := {"SimulatedIdentity": "", "SimulatedIdentity2D": "", "SimulatedComponent": "", "SimulatedRigidBody3D": "Dynamic", "SimulatedVehicleBody3D": "Dynamic", "SimulatedAnimatableBody3D": "Kinematic",
	"SimulatedCharacterBody3D": "Character", "SimulatedArea3D": "Area", "SimulatedRigidBody2D": "Dynamic", "SimulatedAnimatableBody2D": "Kinematic",
	"SimulatedCharacterBody2D": "Character", "SimulatedArea2D": "Area"}
const FLAT_BASES := ["SimulatedRigidBody2D", "SimulatedAnimatableBody2D", "SimulatedCharacterBody2D", "SimulatedArea2D"]
const RIGID_3D := ["SimulatedRigidBody3D", "SimulatedVehicleBody3D"]
## Body base types a `SimulatedSystem` static function parameter may name directly (`body: SimulatedRigidBody3D`, etc.)
const SYSTEM_BODY_BASES := {
	"SimulatedRigidBody3D": "SimulatedRigidBody3D", "RigidBody3D": "SimulatedRigidBody3D",
	"SimulatedVehicleBody3D": "SimulatedVehicleBody3D", "VehicleBody3D": "SimulatedVehicleBody3D",
	"SimulatedAnimatableBody3D": "SimulatedAnimatableBody3D", "AnimatableBody3D": "SimulatedAnimatableBody3D",
	"SimulatedCharacterBody3D": "SimulatedCharacterBody3D", "CharacterBody3D": "SimulatedCharacterBody3D",
	"SimulatedArea3D": "SimulatedArea3D", "Area3D": "SimulatedArea3D",
	"SimulatedRigidBody2D": "SimulatedRigidBody2D", "RigidBody2D": "SimulatedRigidBody2D",
	"SimulatedAnimatableBody2D": "SimulatedAnimatableBody2D", "AnimatableBody2D": "SimulatedAnimatableBody2D",
	"SimulatedCharacterBody2D": "SimulatedCharacterBody2D", "CharacterBody2D": "SimulatedCharacterBody2D",
	"SimulatedArea2D": "SimulatedArea2D", "Area2D": "SimulatedArea2D",
}
## What Box2D is told a meter is, in Godot's 2D units (pixels): its tolerances, sleep and speeds are a meter's, and a
## Godot game's bodies are tens of pixels
const PIXELS_PER_METER := 100.0

## [{file, line, col, code, message}]: what's wrong, at the scripts' lines (1-based)
var errors: Array[Dictionary] = []
var _called_local := {} # Class.method already diagnosed at its simulated call
var sides := PurrLowerSides.new()   # which side each helper is on, and what is wrong where the two meet
var filters := PurrLowerFilters.new()   # the functions that say what a client predicts, and what is wrong with each
var _keeping := {}   # what `angles` found this time: whose angles are kept
var _late := []       # ...and in which scenes, of those only a scene's fields name
var _found_changes = null   # while a function is read for what it changes of the match (first_change): [{does, line}]
## The Purr written, and where each of its lines came from: lines[i] (1-based i - 1) = {file, line}
var text := ""
var lines: Array = []
## The main scene's nodes the entities stand for: [{path, class, parent (its index here, or -1), id (GodotSource.node)}]
var nodes: Array[Dictionary] = []
## Direct `SimulatedComponent` child nodes of main-scene entities: [{path, class, owner_id}]
var components: Array[Dictionary] = []
## The scenes code instantiates, by GodotScene.scene: [{path, class, parts, components}], `parts` the nodes under its
## root the runner shows, by Godot.ScenePart.node: [{path, class, parent (its index there, -1 for the root)}]
var scenes: Array[Dictionary] = []
## Whether the game has physics bodies
var physics := false
## Whether the game uses packages/chunks (`Chunks.*`)
var uses_chunks := false
## Whether the game has cars (`VehicleBody3D`): packages/vehicles
var uses_vehicles := false
var curves := PurrLowerCurves.new()   # what the match's animations set of it beside bones
var shapes_sized := false   # Whether code moves or resizes a collision shape, or reads where or how large one is (PurrLowerShape)
var belts := false          # Whether code sets how fast what is on a body is carried (PurrLowerBelt)
var layers_of_others := false   # Whether code sets another body's layer or mask (PurrLowerCtx._other_layer_set)
var rays_asked := false    # Whether code asks or sets a RayCast (PurrLowerRay)
var rays_masked := false   # Whether code sets a RayCast's `collision_mask`, which may leave layer 1 out (PurrLowerRay)
var turns := false          # Whether a node of the match is ever disabled, by code or as its scene is saved (PurrLowerOff)
var sharded := false        # Whether the world is split between servers by place (a C# game's `shards = true`)
## Whether a scene of the match has a wheel for the runner to show (GodotWheel)
var wheels_shown := false
## What a scene has that does nothing, said beside the errors and stopping nothing: [{file, line, col, code, message}]
var warnings: Array[Dictionary] = []
## The statements of simulated code that give no line of Purr, and why (PurrLowerCtx.because): [{file, line, col, why}]
var nothing: Array[Dictionary] = []
## Whether the game uses direct Visibility state hiding (`Visibility.*`)
var uses_visibility := false
## The nodes under a simulated one that are components of its entity, so a field with one holds nothing of the match's
const PARTS_OF_NODE: Array[String] = ["PurrAnimator", "PurrNavigationAgent3D"]
## Whether the game uses packages/animator (`PurrAnimator`)
var uses_animator := false
## Reads a PackedScene for the lowering: res:// path -> the node description PurrBuild makes of its root
## ({class, fields, position, rotation, scale, body}), or {} where it can't. The build sets it.
var scene_reader: Callable
## Finds the project's scenes with one of these scripts at their root, `{script's path: true}`: {res:// path: what
## `scene_reader` says of it}. Asked where code loads a scene by a path worked out as the game runs
var scenes_finder: Callable
## The match's nodes of a scene simulated code changes to, as the main scene's are handed to lower() (PurrBuild
## _scene_nodes), or null where there's no scene at that path
var level_reader: Callable
## Every scene of the project with a node of the match, for a change to a scene worked out as the game runs
var levels_finder: Callable
## Whether a scene of the project has the addon's PurrCar, for one that no script names
var pedals_finder: Callable
## What a node that a script names is in them (PurrGDParser.kind_finder)
var kind_finder: Callable
## What the scenes have at a path that a script names a node by: takes the script's file, the path, and whether it's from the
## scene's root; gives what PurrLowerNode.reach says, for each node that has the script or each scene the match opens
var node_finder: Callable
var reached_from_scene := {}   # the paths from the scene's root that simulated code finds nodes by
var node_fields := {}          # a class: the fields made for the nodes its code names by their paths (PurrLowerNode)
var _component_ends := {}      # a class: the line of the Purr its component closes at
## The scripts of the project's own Resource classes, [{path, text, header}] (PurrBuild.resource_scripts)
var resource_scripts: Array = []
## The class of the Resource at a res:// path, "" where there's none, and what finds the project's files of the classes it's given
## (PurrBuildResources)
var resource_reader: Callable
var resource_finder: Callable
var resources := PurrLowerResources.new(null)   # what simulated code has of them
var unmet := {}   # [class, field]: [the field, what's said] of a `get_node_or_null` that finds none in the scenes so far; [] once one has
## The main scene, the match's first level (the project's run/main_scene)
var main_scene := ""
## The scenes simulated code changes to (get_tree().change_scene_to_file, change_scene_to_packed, reload_current_scene),
## by their number in SceneLoads, the main scene first: [{path, nodes, components}], [] for a game that changes none
var levels: Array[Dictionary] = []
var menu := false   # A plain main scene with gameplay levels selected by Session
var levels_used := false    # simulated code changes the scene
var levels_named := false   # ...to a path worked out as the game runs
var levels_packed := false  # ...to a PackedScene worked out as the game runs
var levels_change := false  # ...with a line that does
var levels_joined := false  # It adds a node to the scene the match has, whichever scene its own node is in (Godot.Levels.Join)
var keeps_any := false      # Some code reaches the tree's root, where a node stays when the scene changes: it may be in no scene
var asks_owner := false     # Some code adds a node to an `owner`, or beside one (Godot.SceneOwner)
var keeps_beside_owner := false   # ...beside one, in a game that changes the scene (Godot.KeepBesideOwner)
var _level_index := {}      # res:// path: its number in levels
var _level_file := ""       # the scene whose nodes are being filled, where it isn't the main scene
var _has_built := false     # the main scene's fill keeps GodotBuilt
## The classes whose nodes a scene has under a plain one that's moved, and whose code asks for their place on it: {class: true}, and
## "" where any are (PurrLowerPlain). `found` is what this lowering found of them, for the build to lower the game once more with
var plain := {}
var found := {}
## The classes whose code, or another's, asks for their nodes' own places, "" where which isn't known
var asks_places := {}
var places_classes := _classes_on
## The classes of the nodes that code puts beside another, which are on the plain one that has that
var put_beside := {}
## The simulated classes whose code keeps their node when the scene changes (`reparent(get_tree().root)`, Scene.Keep):
## class: {file, line} of the first, for the check that such a node is at the top of its scene (_keeps_nested)
var keeps := {}
## How the language keeps a node, for _keeps_nested's words: GDScript's, or C#'s (PurrBuildCSharp.keep_problems)
var keep_call := "reparent(get_tree().root)"
## Whether the game's language has a simulated base for a body that never moves: C#'s SimulatedStaticBody3D and 2D
var static_bases := false
## Godot's 3D gravity, in meters a second squared, its way (Project Settings > Physics > 3D)
var gravity := Vector3(0.0, -9.8, 0.0)
## How fast the project lets a 3D body spin, in radians a second, or -1 where it has no limit (PurrBuild.top_spin_3d)
var top_spin := -1.0
## Godot's 2D gravity, in pixels a second squared, its way (Project Settings > Physics > 2D)
var gravity_2d := Vector2(0.0, 980.0)
## Whether the game's physics is 2D (Box2D's): its bodies are Godot's 2D ones. A game is one or the other.
var flat := false
## Whether a node of no known class is a 2D one: in a game of 2D physics, or one with no physics whose nodes are all 2D
var flat_places := false
## Whether a player takes the match over when its host leaves (Project Settings > Cheetah > Host Migration)
var host_migration := false
## Whether an owner given to a node is given to the simulated nodes under it too (Project Settings > Cheetah > Propagate
## Ownership)
var propagate_ownership := true
## The most players a match takes (Project Settings > Cheetah > Max Players), and what it is until the project says: every
## engine's default is purrc's own (compiler/src/builtins.c; tools/frontends.mjs holds them to it)
const DEFAULT_MAX_PLAYERS := 16
var max_players := DEFAULT_MAX_PLAYERS
## Seconds a silent player stays in a match (Project Settings > Cheetah > Timeout), and what it is until the project says
const DEFAULT_TIMEOUT := 5
var timeout := DEFAULT_TIMEOUT
## How a player joins a Consensus match under way (Project Settings > Cheetah > Late Joiners): which of Purr's LateJoiners,
## in its order. The limit is Checked's, in seconds (Late Join Limit), and what it is until the project says
const LATE_JOINERS: Array[String] = ["Checked", "AlwaysChecked", "NeverChecked"]
const DEFAULT_LATE_JOIN_LIMIT := 20
var late_joiners := 0
var late_join_limit := DEFAULT_LATE_JOIN_LIMIT
## Historical collider query window in seconds (Project Settings > Cheetah > Max Rewind; 0 disables history)
var max_rewind := 0.0
## How clients keep up with the match (Project Settings > Cheetah > Prediction): which of Purr's Prediction, in its order
const PREDICTIONS: Array[String] = ["Rollback", "Delay", "Owned"]
var prediction := 0
## How far from this player's nodes a client predicts with Rollback, in the world's own units (Project Settings > Cheetah >
## Prediction Range; 0 predicts everything)
var prediction_range := 0.0
## Whether players hear each other's inputs before their ticks (Project Settings > Cheetah > Early Inputs)
var early_inputs := true
## Compiled view lambdas for godot.json: {"Godot.Views.V0": {fn, params, body, verified}}
var views := {}
var system_views := []
## What the simulation's code asks of the player's camera and screen (screen.md): each a field of the input
## `GodotInput` and of the local singleton `GodotScreen`, {name, type (GDScript's), gd (what the runner's sampler works
## it out with), written (the script's text), file, line}, in the order met. godot.json's `screen` is made of it
var screen_fields: Array = []
## What the simulation's code reads of the Input Map's actions: each a field of the same input and of the local singleton
## `GodotActions`, {name, type (GDScript's), read (what the runner asks Godot's Input: `["held", "fire"]`), written, file,
## line}. godot.json's `actions` is made of it
var action_fields: Array = []
## Whether a script of the project adds actions as the game runs (`InputMap.add_action`): one the Input Map doesn't have
## may be such a one, which the runner says where it isn't. The build sets it
var actions_added := false
## The code reads the camera every input carries (`cam.near`: PurrCameraNear(playerInput.purrCamera)), so a function
## of the match is handed the input though no field of GodotScreen is asked
var camera_read := false
## The events autoloads, scripts that extend SimulatedEvents: [{path, text, autoload}], `autoload` the name Project
## Settings gives it ("" where it isn't one). Their signals are events of the whole match. The build sets it.
var events_scripts: Array = []
## Plain scripts with worker calls or possible physics reads, supplied by the build as [{path, text}].
var plain_scripts: Array = []
var other_scripts: Array = []   # ...and the rest, which name nothing of the match but maybe a field, as `$Player.holder`
## The project's plain classes that hold nothing of Godot's: the `class_name` of a script outside the match, its path and
## whether it `holds` classes or static functions others use (outside_classes). The match has none of their code, which is said where simulated code names one.
var outside := {}
## The most values `Simulated.worker(fn, ...)` and `Simulated.start_worker(fn, ...)` hand on after the function
## (runtime/simulated.gd)
const WORKER_VALUES := 8

var _changed_taps: Dictionary = {} # key -> "[Embed] local event(...) ... { }"

## What each mesh's faces are as a MeshCollider's fields, and each height map as a HeightFieldCollider's, worked out once
## however many bodies have it ([its fields] or [its fields, the file they name, its bytes]), and those files, by file
## name: a big mesh's bytes or a height map's, which the build puts beside the text (PurrBuild.write_meshes)
var mesh_fields := {}
var mesh_files := {}
## The last build's `mesh_fields`. A level's meshes are mostly as they were at the save before, and working out each one's
## again held the editor up
static var last_mesh_fields := {}


## Keeps a build's `mesh_fields` for the next. Other scripts call this: one that sets a static variable of this script
## marks the script as edited, and Godot then writes and compiles it again as the next scene is saved, under a check that
## runs it
static func keep_mesh_fields(fields: Dictionary) -> void:
	last_mesh_fields = fields


var _out: PackedStringArray = []
var _from: Array = []
var _file := ""
var shared_types := {}
var shared_helpers := {}
var shared_components := {}   # Those of the project's .purr files, each a node's (PurrShared.components): classes as the scripts' own
var shared_events := {}   # Their events, by their names in the match (PurrShared.events): signals as the scripts' own, which the match has already
var shared_without := {}   # What GDScript can't have of the project's .purr files, by its name in it, each with why and what to do
var _classes := {}       # name: {name, file, line, base, fields, local_fields, statics, local_statics, signals, funcs, consts, enums, parent, chain, overridden, copies, bindings, commands, bound_sim, bound_local, cmd_names}
var _systems := {}       # SimulatedSystem name: {name, file, line, consts, enums, signals, funcs, bindings, bound_sim, called_helpers}
var _inputs := {}        # the player's inputs by name, each script that extends SimulatedInput: {name, file, line, fields, funcs, consts, enums, taken (a simulated function has it as a parameter), called (its functions simulated code calls)}; {} for none
var _enums := {}         # "<Class>.<Enum>": {purr, owner, name, members: {name: int}, order: [{name, value}], file, line}; OWN_ENUMS', and a shared package's by its type's name: {purr, members}
var _cur_class := ""
# name: {params, file, line}, and `world`: the events autoload's name, for one of the match's. A .purr event is there by its
# name in the match, with its `space` and what scripts call it, `called`
var _signals := {}
var _autoloads := {}     # an events autoload's name: true
var _carries := false    # a body has a simulated node nested under it
var carried := false     # a body goes with the node it's under (PurrLowerCarried)
var parts_hold := false  # a node under a made root has others go with it (Godot.SceneHolds)
var moves := PurrLowerCarried.moves("")   # what the game's own code moves (PurrLowerCarried.moves)
var typed := {}   # the types of the nodes it moves or frees, by the words the Purr names each by (PurrLowerWho)
var _placing := ""       # the scene code instantiates whose nodes are being placed, "" for the match's own scenes
var _parted := false     # a spawned scene creates a Godot.ScenePart, including bodies and joints the runner doesn't show
var _ids := {}           # the main scene's nodes' numbers (_node_id) given so far
var _link_handlers := {}  # component and linked fields -> one targeted event and handler
var _given_nodes := {}    # class: its fields with a node of the scene's that code sets as it makes one (given_bit)
var _listed: Array = []  # the main scene's nodes the match has: [{id, lines (its Spawn, where Godot_Refill may add it)}]
var _action_map := {}    # the InputMap as lower() was handed it: {name: {deadzone, events}}
var _helpers_used := {}  # Godot.<name> helpers the code calls
var _place_lines := {}   # class: {file, line, col} of the first line of its code that has its node's own place
var _place_asked := {}   # class: true, where code that has it runs for its nodes (_on_a_body)
var _body_tags := {}  # Native node classes requested by type tests, keyed by their empty component
var _extra_helpers := {} # generated typed helper bodies in namespace Godot (MapKeys_*, PopBack_*, Reverse_*, ToInt, ToFloat)
var _class_helpers := {}  # generated functions that name a script's class: outside the namespace Godot, which has a Layers or a RigidBody of its own
var _scene_index := {}   # res:// path: its index in scenes
var _scenes_read := {}   # res:// path: what scene_reader said of it
var _scene_info: Array = []   # scenes' root descriptions, by index
var _paths_asked := {}   # whose code loads a scene by a path worked out as the game runs (scene_by_path): true
var _listed_scenes := {}   # each class whose scenes code asks for (scenes_of): true
var _finding := false    # Those scenes are being read (_find_scenes)
var _spawned := {}       # class: {file, line, col} of the first instantiate() of it
var _by_class := {}      # "<Class>.<helper>": the function that picks the one of a node's class (by_class): {fn, variants}
var _calls := {}         # "<Class>.<func>": {"<Class>.<helper>": where it calls it for its own node}
var _made_uses := {}     # "<Class>.<func>": where it first uses a field that holds a wheel or a collision shape
var _early := []         # each handler of early_spawned: [its class, its function, its file]
var _workers := {}       # "<Class>.<func>": the call that starts it (`worker`, `start_worker`), of each worker (_find_workers)
var _super_targets := {} # "<Class>.<func>": an ancestor's handler a child calls with `super`, written as a helper too
var _function_names := {}   # every simulated script's functions, by name (has_function)
# What a call asks of all of _classes at once. Kept as each is added, and only add_class and add_function add one
var _named := {}         # a function's name: [[class, function], ...], those of _classes in their order (functions_named)
var _under := {}         # a class: those that extend it, itself or by another, in their order (under)
var _of_file := {}       # a script's path: the first class of it (class_of)
var _grown := 0          # goes up with each one added: what else is kept of all of them holds until then
var nobody: PurrLowerNobody   # the number each place that holds a player has for nobody
var _written := {}       # "<first class of the chain>.<fn>": {i: true}, the parameters it changes in place (_find_written)
var _written_names := {} # the same by the function's name alone
var _player_types := {}    # "<kind>:<scope>": promoted ctx type holding PlayerID (field, static, local, param, ret, signal, view_call)
var _match_result := {}    # `#@match_result`: {file, line, names: [[class, name, line, col]]}
var statics_set := {}      # "<class>.<name>": a static variable simulated code sets or changes
var _player_found := {}    # "<kind>:<scope>": candidate ctx type discovered in this pass
var _ctx_script: Script = load("res://addons/purr/build/purr_lower_ctx.gd")   # PurrLowerCtx (_ctx_of)
var _view_events: Array = []  # [{name, fields: [{name, purr}], file, line}] for namespace Godot.Views
var _entries := {}       # "<its event, none for a tick>:<function>": {class: its handlers [[how many are before it, sys_name], ...]}, for `.after(...)`/`.before(...)`
var _entry_names := {}   # "<its event>:<class>": the functions of its handlers
var _behavior_trees := {}     # "<Class>.<field>": {cls, field, place, run, root, leaves, runs: {class: its Run}, bad, file, line, col}
var _animator_classes := {}       # cls: true (classes that declare a PurrAnimator field and need Animator.Animated)
var animator_uses := []           # the names scripts use of an animator, as purr checks them (PurrBuildAnimator.write)
var animator_players := []        # {controller, classes}: the classes of each node that plays one
var baked_animators := {}         # controller's row: what PurrBuildAnimator.describe said of it
var navigation := PurrBuildNavigation.new()   # the NavigationRegion3Ds of the scenes, which the build reads
var tiles := PurrBuildTiles.new()    # ...and their TileMapLayers, where simulated code uses one
var tile_sets_finder := Callable()   # The project's TileSets, asked for the type of a custom data layer
var navigation_asks := []         # where simulated code asks a baked NavMesh, as purr checks it (PurrBuildNavigation.write)
var met := {}                     # what the match's scenes can come to have, once it's lowered (_reach)
var _code_scenes := {}            # the scenes simulated code names: {whose it is, as navigation_asks has it: {path: true}}
var angles := PurrLowerAngles.new()   # which nodes keep the angles code sets on them
var data: PurrLowerData           # the game's own data classes, `class Slot:`
var order: PurrLowerOrder         # what each function may change, for the order things are worked out in
var _tokens := {}                 # each script's tokens by its text (PurrGDParser.read), while lower() runs
var _inherits := {}               # ...and what _inherited says of the scripts


## The physics package's namespace: Box2D for a 2D game, Box3D for a 3D one
func box() -> String:
	return "Box2D" if flat else "Box3D"


# ---------------------------------------------------------------------------
# The whole game

## `scripts`: [{path, text}]; `scene`: the main scene's nodes the match has (PurrBuild's descriptions: simulated
## nodes with their class, static bodies with none); `actions`: Godot's InputMap, {name: {deadzone, events}}
func lower(scripts: Array, scene: Array, actions: Dictionary, title: String) -> bool:
	var stopped := []   # a script error of the lowering's own: Godot goes on after one, with a part of the game missing
	var heard := Heard.start(func(file: String, line: int, words: String) -> void:
		if file.begins_with(OWN):
			stopped.append([_file, doing, "%s, %s:%d" % [words, file.get_file(), line]]))
	var ok := _lower_whole(scripts, scene, actions, title)
	Heard.stop(heard)
	for at in stopped:
		_file = at[0]
		_stopped(at[1], at[2])
	if not ok and errors.is_empty():
		_stopped(doing, "it stopped before its end")
	return ok and errors.is_empty()


const Heard := preload("res://addons/purr/build/purr_heard.gd")
const OWN := "res://addons/purr/build/"
var doing := 1   # the line being lowered


## Says that the addon itself stopped at a line, so the build stops too: what it wrote then is missing something
func _stopped(line: int, why: String) -> void:
	if not errors.any(func(e: Dictionary) -> bool: return e.code == "PGD0138"):
		_error(line, 1, "PGD0138", "The addon stopped at this line, which is a bug of its own (%s). Write the line another way to go on, and report it with the line." % why)


func _lower_whole(scripts: Array, scene: Array, actions: Dictionary, title: String) -> bool:
	var given := {}   # what the caller set, for a second pass
	for p in get_property_list():
		if p.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
			given[p.name] = _kept(get(p.name))
	var ok := _lower(scripts, scene.duplicate(true), actions, title)
	_let_go()
	# An `int` slot (field, static, local, parameter, return, signal, or container key/value/element) that's given a
	# player holds one: the game is lowered again with it a PlayerID (or container of PlayerID), which views read as the
	# same int (index + 1, 0 for none). Owner decision.
	# Each pass finds one step of a player handed on from place to place, so they end: it may take many
	for again in 64:
		var next := _player_types.duplicate()
		var keeps := _keeping
		var late := _late
		var changed: bool = keeps != angles.kept or late != angles.late   # ...as it is for the nodes found to keep their angles
		for k in _player_found:
			var t: String = _player_found[k]
			if not has_player_type(t):
				continue
			var merged := merge_player_type(next.get(k, ""), t)
			if merged != "" and merged != next.get(k, ""):
				next[k] = merged
				changed = true
		if not changed or again >= 8 and next == _player_types:   # (which nodes keep their angles may go back and forth)
			break
		var tokens := _tokens
		var inherits := _inherits
		for name in given:
			set(name, _kept(given[name]))
		_tokens = tokens
		_inherits = inherits
		_player_types = next
		angles.kept = keeps
		angles.late = late
		ok = _lower(scripts, scene.duplicate(true), actions, title)
		_let_go()
		if again == 63 and _player_found.keys().any(func(k: String) -> bool: return has_player_type(_player_found[k]) and merge_player_type(_player_types.get(k, ""), _player_found[k]) != _player_types.get(k, "")):
			_stopped(doing, "which fields hold a player didn't settle")
	_tokens = {}
	_inherits = {}
	return ok


# The parts that hold this one: Godot would keep both
func _let_go() -> void:
	if data != null:
		data.lower = null
	if order != null:
		order.lower = null
	resources.let_go()


static func is_complete_type(t: String) -> bool:
	if t == "" or t == "?":
		return false
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		return is_complete_type(g[1])
	if g.size() == 3 and g[0] == "Dictionary":
		return is_complete_type(g[1]) and is_complete_type(g[2])
	return true


static func has_player_type(t: String) -> bool:
	if not is_complete_type(t):
		return false
	if t == "PlayerID":
		return true
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		return has_player_type(g[1])
	if g.size() == 3 and g[0] == "Dictionary":
		return has_player_type(g[1]) or has_player_type(g[2])
	return false


static func merge_player_type(cur: String, incoming: String) -> String:
	if incoming == "" or incoming == "?" or incoming == "Null" or incoming == "Failed" or incoming == "void":
		return cur
	if cur == "" or cur == "?":
		return incoming
	if cur == incoming:
		return cur
	if (cur == "int" and incoming == "PlayerID") or (cur == "PlayerID" and incoming == "int"):
		return "PlayerID"
	if (cur == "int" and incoming == "float") or (cur == "float" and incoming == "int"):
		return "float"
	var cg := parse_generic(cur)
	var ig := parse_generic(incoming)
	if cg.size() == 2 and cg[0] == "Array" and ig.size() == 2 and ig[0] == "Array":
		var elem := merge_player_type(cg[1], ig[1])
		return ("Array[%s]" % elem) if elem != "" else cur
	if cg.size() == 3 and cg[0] == "Dictionary" and ig.size() == 3 and ig[0] == "Dictionary":
		var kt := merge_player_type(cg[1], ig[1])
		var vt := merge_player_type(cg[2], ig[2])
		return ("Dictionary[%s, %s]" % [kt, vt]) if kt != "" and vt != "" else cur
	return cur


static func ctx_to_gd_type(t: String) -> String:
	if t.begins_with("Entity:"):
		return t.substr(7)
	if t == "Entity":
		return "Node"
	if t.begins_with("Enum:"):
		return t.substr(5)
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		return "Array[%s]" % ctx_to_gd_type(g[1])
	if g.size() == 3 and g[0] == "Dictionary":
		return "Dictionary[%s, %s]" % [ctx_to_gd_type(g[1]), ctx_to_gd_type(g[2])]
	return t


static func _apply_player_type(orig_gd: String, promoted_ctx: String) -> String:
	if orig_gd == "" or orig_gd == "int" or orig_gd == "Array" or orig_gd == "Dictionary":
		return ctx_to_gd_type(promoted_ctx)
	var og := parse_generic(orig_gd)
	var pg := parse_generic(promoted_ctx)
	if og.size() == 2 and og[0] == "Array" and pg.size() == 2 and pg[0] == "Array":
		return "Array[%s]" % _apply_player_type(og[1], pg[1])
	if og.size() == 3 and og[0] == "Dictionary" and pg.size() == 3 and pg[0] == "Dictionary":
		return "Dictionary[%s, %s]" % [_apply_player_type(og[1], pg[1]), _apply_player_type(og[2], pg[2])]
	return orig_gd


func note_player(key: String, cur_type: String, incoming: String) -> void:
	if key == "" or incoming == "":
		return
	var base: String = _player_found.get(key, _player_types.get(key, cur_type))
	var merged := merge_player_type(base, incoming)
	if merged != "" and merged != base:
		_player_found[key] = merged


func field_ctx_type(f: Dictionary, cls := "") -> String:
	var t := _ctx_type(f.type, cls)
	if t != "":
		return t
	if f.type == "Array" or (f.type == "" and f.value != null and f.value.k == "array"):
		return "Array[?]"
	if f.type == "Dictionary" or (f.type == "" and f.value != null and f.value.k == "dictionary"):
		return "Dictionary[?, ?]"
	return ""


func param_gd_type(cls: String, fn: String, idx: int, orig: String) -> String:
	var key := "param:%s.%s.%d" % [cls, fn, idx]
	if _player_types.has(key):
		return _apply_player_type(orig, _player_types[key])
	return orig


func param_ctx_type(cls: String, fn: String, idx: int, orig: String) -> String:
	var key := "param:%s.%s.%d" % [cls, fn, idx]
	if _player_types.has(key):
		return _player_types[key]
	if is_input(orig):
		return "Input:" + orig
	var t := _ctx_type(orig, cls)
	if t != "":
		return t
	if orig == "Array":
		return "Array[?]"
	if orig == "Dictionary":
		return "Dictionary[?, ?]"
	return orig


func ret_gd_type(cls: String, fn: String, orig: String) -> String:
	var key := "ret:%s.%s" % [cls, fn]
	if _player_types.has(key):
		return _apply_player_type(orig, _player_types[key])
	return orig


func ret_ctx_type(cls: String, fn: String, orig: String) -> String:
	var key := "ret:%s.%s" % [cls, fn]
	if _player_types.has(key):
		return _player_types[key]
	if orig == "" or orig == "void":
		return "void"
	var t := _ctx_type(orig, cls)
	if t != "":
		return t
	if orig == "Array":
		return "Array[?]"
	if orig == "Dictionary":
		return "Dictionary[?, ?]"
	return ""


# A copy of a value a pass changes in place (an Array, a Dictionary, a packed array), the value itself otherwise
static func _kept(v: Variant) -> Variant:
	if v is Array or v is Dictionary:
		return v.duplicate(true)
	if typeof(v) >= TYPE_PACKED_BYTE_ARRAY and typeof(v) < TYPE_MAX:
		return v.duplicate()
	return v


# The functions the match runs of the scripts each one extends, by its path: a child's own of one of those names is parsed
# as simulated
static func _inherited(scripts: Array, tokens := {}) -> Dictionary:
	var pre_name := {}
	var pre_ext := {}
	var pre_bound := {}
	for s in scripts:
		var header := PurrGDParser.read_header(s.text)
		var cname: String = header.name if header.name != "" else PurrSchema.class_of_file(s.path)
		pre_name[s.path] = cname
		pre_ext[s.path] = header.extends_path if header.extends_path != "" else header.extends
		pre_bound[cname] = PurrGDParser.quick_bound_names(s.text, tokens)
	var cname_to_parent := {}
	for s in scripts:
		var cname: String = pre_name[s.path]
		var ext: String = pre_ext[s.path]
		if pre_name.has(ext):
			ext = pre_name[ext]
		cname_to_parent[cname] = ext
	var out := {}
	for s in scripts:
		var inherited := {}
		var cur: String = cname_to_parent.get(pre_name[s.path], "")
		var guard := 0
		while cur != "" and pre_bound.has(cur) and guard < 32:
			inherited.merge(pre_bound[cur])
			cur = cname_to_parent.get(cur, "")
			guard += 1
		out[s.path] = inherited
	return out


func _lower(scripts: Array, scene: Array, actions: Dictionary, title: String) -> bool:
	_changed_taps.clear()
	sides = PurrLowerSides.new()
	filters = PurrLowerFilters.new()
	nobody = PurrLowerNobody.new()
	_enums = OWN_ENUMS.duplicate()
	for type in shared_types:
		if not shared_types[type].members.is_empty():
			_enums[type] = {"purr": type, "members": shared_types[type].members}
	_cur_class = ""
	_action_map = actions
	_declare_components()
	_declare_shared_signals()
	resources = PurrLowerResources.new(self)
	resources.declare(scripts)
	scripts = PurrLowerVehicle.with_pedals(scripts, scene, pedals_finder)
	var parsed := []
	var texts := {}   # class: its script's text
	if _inherits.is_empty():
		_inherits = _inherited(scripts, _tokens)
	var inherited := _inherits
	for s in scripts:
		_file = s.path
		var parser := PurrGDParser.new()
		parser.kind_finder = kind_finder
		var c := parser.parse(s.text, s.path, inherited[s.path], _tokens)
		for e in c.errors:
			errors.append(e)
		if c.errors.is_empty():
			texts[c.name] = s.text
			parsed.append(c)
	_unread_attributes()
	# Stop before declaring/lowering if any script failed to parse, so one parse error doesn't drop a class from
	# `_classes` and cascade into misleading unknown-class errors in other scripts.
	if not errors.is_empty():
		return false
	# Parents before their children (`extends Enemy`, `extends "res://enemy.gd"`), whatever the files' order
	var by_file := {}
	for c in parsed:
		by_file[c.file] = c
	for c in parsed:
		if c.get("extends_path", "") != "" and by_file.has(c.extends_path):
			c.extends = by_file[c.extends_path].name
	PurrLowerNode.settle_types(self, parsed)
	PurrLowerMade.prepare(parsed)
	if not PurrLowerFunctions.new().prepare(self, parsed):
		return false
	for c in parsed:
		_part_names[_comp_name(c.name)] = true
	for c in parsed:
		for holder in [c] + c.classes:
			_escape_locals(holder, texts[c.name])
	data = PurrLowerData.new()
	var stateless := parsed.filter(func(c): return c.extends in ["SimulatedInput", "SimulatedSystem"])
	_find_written(parsed)
	if not data.prepare(self, parsed.filter(func(c): return not c in stateless), stateless):
		return false
	if texts.values().any(func(text: String) -> bool: return "Packed" in text):
		PurrLowerPacked.new().prepare(self, parsed, texts.values())
	var ordered := []
	var system_scripts := []
	var waiting := parsed.duplicate()
	for c in waiting.duplicate():
		if c.extends == "SimulatedInput":
			_file = c.file
			_declare_input(c)
			waiting.erase(c)
	for c in waiting.duplicate():
		if c.extends == "SimulatedSystem":
			_file = c.file
			_declare_system(c)
			system_scripts.append(c)
			waiting.erase(c)
	var declared := true
	while declared:
		declared = false
		for c in waiting.duplicate():
			if BASES.has(c.extends) or _classes.has(c.extends):
				_file = c.file
				_declare(c)
				ordered.append(c)
				waiting.erase(c)
				declared = true
	for c in waiting:
		if _systems.has(c.extends):
			_file = c.file
			_error(c.line, 1, "PGD0098", "%s can't extend %s, which is a system itself. Write `extends SimulatedSystem`, and keep what both need in a simulated node's script as a `static func`." % [c.name, c.extends])
	# A value that names a class declared after its own, `var season := Calendar.Season.SPRING`, and one that names that one
	var inferred := true
	while inferred:
		inferred = false
		for c in ordered:
			_file = c.file
			inferred = _infer_types(c) or inferred
	data.settle()
	for c in ordered:
		_file = c.file
		_cur_class = c.name
		_declare_signals(c)
	_cur_class = ""
	_check_joined_names(ordered + system_scripts)
	_find_written(ordered + system_scripts)
	order = PurrLowerOrder.new(self)
	_input_taken(ordered + system_scripts)
	_declare_world_signals()
	_discover_behavior_trees(ordered)
	_find_levels(ordered + system_scripts)
	if scene.is_empty() and levels_finder.is_valid() and not ordered.is_empty():
		for path in levels_finder.call():
			if path != main_scene:
				level_of(path)
				menu = true
	var everywhere := scene.duplicate()   # the nodes of every scene the match has: the main scene's, and its levels'
	for k in range(1, levels.size()):
		everywhere.append_array(levels[k].scene)
	var spawners := _spawners(scene)   # before the scenes' own physics is looked at: what they spawn may have it
	if not scripts.any(func(s: Dictionary) -> bool: return PurrLowerTiles.may_use(s.text)):   # A TileMapLayer with no tiles in it stays so
		everywhere = everywhere.filter(func(n: Dictionary) -> bool: return not n.has("only"))
	for n in everywhere:
		tiles.colliding = tiles.colliding or n.get("tilemap", {}).get("collides", false)
		if n.get("body", {}).size() > 0:
			physics = true
	for name in _classes:
		if BASES[_classes[name].base] != "":
			physics = true
	for c in system_scripts:
		var bound_fns := {}
		for b in c.get("bindings", []):
			if b.kind == "on" and b.args.size() >= 2:
				if b.args[1].k == "name":
					bound_fns[b.args[1].id] = true
		for f in c.funcs:
			if not f.read or not bound_fns.has(f.name):
				continue
			for p in f.params:
				if SYSTEM_BODY_BASES.has(p.type):
					physics = true
	_dimensions(everywhere, system_scripts, scripts)
	for c in ordered:
		_file = c.file
		_cur_class = c.name
		_say_obsolete(c)
		_say_uncalled(c)
		_validate_bindings(c)
	_cur_class = ""
	for c in system_scripts:
		_file = c.file
		_cur_class = c.name
		_say_obsolete(c)
		_validate_system_bindings(c)
	_cur_class = ""
	_find_workers(scripts, ordered, system_scripts)
	_emit("// Generated from the project's simulated GDScript by Purr's Godot addon. Do not edit: edit the scripts.", "", 0)
	_emit("settings { title = \"%s\"; tickRate = %d; maxPlayers = %d;%s%s%s%s%s%s%s%s }" % [_escape(title),
		tick_rate(),
		maxi(max_players, 1),
		" hostMigration = true;" if host_migration else "",
		"" if propagate_ownership else " propagateOwnership = false;",
		(" timeout = %d;" % clampi(timeout, 2, 3600)) if timeout != DEFAULT_TIMEOUT else "",
		late_join_setting(late_joiners, late_join_limit),
		(" maxRewind = %s;" % _float(max_rewind)) if max_rewind > 0.0 else "",
		prediction_setting(prediction, prediction_range),
		"" if early_inputs else " earlyInputs = false;",
		world_settings(flat_places)], "", 0)
	_emit("scene Main { }", "", 0)
	_emit(PurrLowerScene.SOURCE + " // Which node of the main scene an entity stands for", "", 0)
	var scenes_at := _out.size()
	_emit(PurrLowerScene.SCENE + " // Which scene an entity code instantiated stands for", "", 0)
	_emit_enums(ordered, system_scripts + _inputs.values().map(func(own): return {"name": own.name, "file": own.file, "enums": own.enums_list}) + resources.types.values())
	data.emit()
	_signal_events()
	_plan_copies(ordered)
	_inherit_bindings(ordered)
	_index_order_targets(ordered, system_scripts)
	for c in ordered:
		if _classes.has(c.name):
			_file = c.file
			_cur_class = c.name
			_class(c)
	for c in system_scripts:
		if _systems.has(c.name):
			_file = c.file
			_cur_class = c.name
			_system_class(c)
	_cur_class = ""
	var super_done := {}
	while super_done.size() < _super_targets.size():
		for key in _super_targets.keys():
			if super_done.has(key):
				continue
			super_done[key] = true
			var info: Dictionary = _classes[key.get_slice(".", 0)]
			var f: Dictionary = _super_targets[key]
			_file = info.file
			_cur_class = info.name
			_helper(info, f, "%s_%s_Super" % [info.name, f.name])
	_cur_class = ""
	_file = ""
	resources.emit_functions()
	_check_result_set()
	_check_early()
	_input_functions()
	_emit_behavior_trees()
	_settle_sides()
	_emit_by_class()
	resources.emit()
	PurrLowerNode.declare(self, _component_ends)
	if not reached_from_scene.is_empty():
		_emit(PurrLowerNode.singleton(self), "", 0)
	_find_scenes()
	moves = PurrLowerCarried.moves("\n".join(_out), typed)
	var made := _scene_info.map(func(info: Dictionary) -> Array: return [info] + info.get("nested", []))
	turns = turns or PurrLowerOff.any(everywhere) or made.any(PurrLowerOff.any)
	navigation.asked = not navigation_asks.is_empty() or navigation.walks
	navigation.moves = moves
	navigation.links_on = _links_on
	navigation.classes_on = _classes_on
	unmet.clear()
	for cls: String in _classes:
		for field: String in _classes[cls].agents:
			navigation.askers[cls] = "whose `%s` is a PurrNavigationAgent3D" % field
	var before := [scene] + levels.slice(1).map(func(l: Dictionary) -> Array: return l.scene)
	_keeping = angles.settled(self, before + made + angles.late.map(_nodes_made))
	_scene(scene)
	_levels()
	_scenes_code()
	var animated := curves.text(box() if physics else "")
	if animated != "":
		_emit(animated, "", 0)
	if curves.monitors:
		_helpers_used["Layers"] = true
		layers_of_others = true
	for put: Dictionary in curves.unset:
		_warn({"file": _scene_file(), "line": 0, "col": 0, "code": "PGD0092", "message": put.unset})
	var late: Array = _scene_index.keys().slice(made.size())
	if not late.is_empty():
		_keeping = angles.settled(self, before + made + late.map(_nodes_made))
		_late = late.filter(func(path: String) -> bool: return _nodes_made(path).any(func(n: Dictionary) -> bool: return n.get("angles", false)))
	for of: Array in unmet:
		if not unmet[of].is_empty():
			_file = _classes[of[0]].file
			_error(unmet[of][0].line, unmet[of][0].col, "PGD0130" if unmet[of][0].has("rays") else PurrLowerNode.CODE if unmet[of][0].has("nodes") else PurrLowerAgent.CODE, unmet[of][1])
	_file = ""
	if tiles.used:
		_emit(tiles.text(self), "", 0)
	if not navigation.named.is_empty():
		_emit(PurrLowerObstacle.said(navigation.named), "", 0)
	met = _reach(everywhere)
	for handler in link_handlers():
		_emit(handler, "", 0)
	if _carries:
		_emit(follow_body(flat, carried), "", 0)
	if carried:
		_emit(PurrLowerCarried.glue(flat, _carries, _parted), "", 0)
	if _parted:
		_emit(parts_code(parts_hold), "", 0)
	if _helpers_used.has("Animate2D"):
		_emit(animate_2d(), "", 0)
	if _helpers_used.has("Animate3D"):
		_emit(animate_3d(), "", 0)
	_drop_shown_signals()
	_view_events_code()
	if _classes.has(PurrLowerVehicle.PEDALS):
		uses_vehicles = true
		_emit(PurrLowerVehicle.driven(), "", 0)
	if wheels_shown:
		_emit(PurrLowerVehicle.SHOWN.replace("\r", ""), "", 0)
	if spawners.any:
		_emit(PurrLowerSpawner.text(spawners.made), "", 0)
	_heard_taps()
	_godot_helpers()
	_screen_types()
	for line in mesh_assets(mesh_files):
		_emit(line, "", 0)
	keep_mesh_fields(mesh_fields)
	for line in PurrLowerAngles.named("\n".join(_out)) if not angles.kept.is_empty() else PackedStringArray():
		_emit(line, "", 0)
	for i in scenes.size():   # what each number of a scene code has stands for, over the component that has it
		_out.insert(scenes_at + i, PurrLowerScene.numbered_scene(i, scenes[i].path, scenes[i].get("parts", [])))
		_from.insert(scenes_at + i, {"file": "", "line": 0})
	text = PurrLowerLayers.resolve(self, "\n".join(_out) + "\n", {"kept": _helpers_used.has("Layers"), "masked": rays_masked, "tagged": layers_of_others})
	text = PurrLowerOff.resolve(self, text)
	text += "\n// plain values: \n"   # a script's classes and containers are objects, each of them
	lines = _from
	_check_local_methods(ordered)
	nobody.objects = data.object_of
	nobody.settle(self)
	# Said in the order they are in the scripts, as the panel lists them
	errors.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		if a.file != b.file:
			return a.file < b.file
		return a.line < b.line or (a.line == b.line and a.col < b.col))
	return errors.is_empty()


# Whether the game's physics is 2D or 3D: its scripts' bases and the main scene's bodies and joints. Both is said
# (PGD0091): Box2D's world and Box3D's are apart, and a 2D body can't meet a 3D one, as in Godot. With no body yet, the rays
# that a 2D game's `scripts` ask look into a 2D world all the same.
func _dimensions(scene: Array, system_scripts: Array = [], scripts: Array = []) -> void:
	var flat_at := ""
	var deep_at := ""
	for name in _classes:
		var base: String = _classes[name].base
		if base in FLAT_BASES:
			flat_at = flat_at if flat_at != "" else "%s (extends %s)" % [name, base]
		elif BASES[base] != "":
			deep_at = deep_at if deep_at != "" else "%s (extends %s)" % [name, base]
	for c in system_scripts:
		var name: String = c.name
		var bound_fns := {}
		for b in c.get("bindings", []):
			if b.kind == "on" and b.args.size() >= 2 and b.args[1].k == "name":
				bound_fns[b.args[1].id] = true
		for f in c.funcs:
			if not f.read or not bound_fns.has(f.name):
				continue
			for p in f.params:
				var sb: String = SYSTEM_BODY_BASES.get(p.type, "")
				if sb in FLAT_BASES:
					flat_at = flat_at if flat_at != "" else "%s.%s (%s)" % [name, f.name, p.type]
				elif sb != "":
					deep_at = deep_at if deep_at != "" else "%s.%s (%s)" % [name, f.name, p.type]
	for n in scene:
		var is_flat: bool = n.get("flat", false) or n.get("joint", {}).get("flat", false)
		var has_body: bool = not n.get("body", {}).is_empty() or n.has("joint")
		if not has_body:
			continue
		if is_flat:
			flat_at = flat_at if flat_at != "" else "the main scene's %s" % n.path
		else:
			deep_at = deep_at if deep_at != "" else "the main scene's %s" % n.path
	flat = flat_at != ""
	var bases := _classes.values().map(func(c: Dictionary) -> String: return c.base)
	var placed := scene.filter(func(n: Dictionary) -> bool: return n.has("position"))
	flat_places = flat or (deep_at == "" and not "SimulatedIdentity" in bases and ("SimulatedIdentity2D" in bases
		or placed.any(func(n: Dictionary) -> bool: return n.get("flat", false)) and placed.all(func(n: Dictionary) -> bool: return n.get("flat", false))))
	if flat_places and not scene.any(func(n: Dictionary) -> bool: return n.has("ray") and not n.get("flat", false)):
		flat = (flat or _classes.values().any(func(c: Dictionary) -> bool: return c.fields.values().any(func(f: Dictionary) -> bool: return PurrLowerRay.holds(f.type) and not "3D" in f.type))
			or scripts.any(func(s: Dictionary) -> bool: return PurrGDParser.new().read(s.text, _tokens).any(func(t: Dictionary) -> bool: return t.k == "ident" and t.text == "RayCast2D")))
	if flat_at != "" and deep_at != "":
		_file = _scene_file()
		_error(0, 0, "PGD0091", "Choose one physics dimension per match. Found 2D at %s and 3D at %s." % [flat_at, deep_at])


# `local`: what of this machine's the line uses, where that is what's wrong (PurrLowerSides)
func _error(line: int, col: int, code: String, message: String, local := "") -> void:
	message = _unmarked(message)   # an escaped local is said as the script has it
	var e := {"file": _file, "line": line, "col": col, "code": code, "message": gd_words(data.as_written(message) if data != null else message)}
	if local != "":
		e.local = _unmarked(local)
	if not errors.has(e):   # an ancestor's function copied for a child is lowered twice: each problem said once
		errors.append(e)


## Says one of PurrLowerSides': a line of a helper's, or where one is called
func say(e: Dictionary) -> void:
	e = e.duplicate()
	e.erase("local")
	e.message = gd_words(data.as_written(_unmarked(e.message)))
	if not errors.has(e):
		errors.append(e)


## The script a class or a system is in
func file_of(cls: String) -> String:
	return _classes[cls].file if _classes.has(cls) else _systems.get(cls, {}).get("file", "")


## The function "<Class>.<name>" as its script has it, {} for none
func function_of(key: String) -> Dictionary:
	for f in _classes.get(key.get_slice(".", 0), {}).get("funcs", []):
		if f.name == key.get_slice(".", 1):
			return f
	return {}


## The first line of a function's (`tokens`, its signature first) that changes the match: {does, line}, {} for none
func first_change(cls: String, tokens: Array) -> Dictionary:
	if tokens.is_empty() or not _classes.has(cls):
		return {}
	_found_changes = []
	_check_view_access(cls, tokens)
	var found: Array = _found_changes
	_found_changes = null
	return {} if found.is_empty() else found[0]


## What purr calls each function the scripts became, as GDScript has it, in game.purr.map's `name` lines:
## `_step` of Pusher is `Pusher__step` there, the reader of its property `half` is
## `Pusher_get_half__value`, a handler every node hears is two functions (`_Each`), one bound twice `Pusher__step_1`, and
## one a child calls with `super` is written again (`_Super`)
func host_names() -> Dictionary:
	var names := {}
	for holder in [_classes, _systems]:
		for cls: String in holder:
			var info: Dictionary = holder[cls]
			for f: Dictionary in info.funcs + info.get("copies", {}).values():
				names["%s_%s" % [cls, f.name]] = "%s.%s" % [cls, f.get("inside", f.get("property", f.name))]
			for b: Dictionary in info.bindings:
				var said := "%s.%s" % [cls, b.fn]
				if b.has("sys_name"):
					names[b.sys_name] = said
					names[b.sys_name + "_Each"] = said
	for key: String in _super_targets:
		names[key.replace(".", "_") + "_Super"] = key
	for key: String in _by_class:
		for made: String in _by_class[key].names:
			names[made] = key
	for own in _inputs.values():
		for f in own.funcs:
			names["%s_%s" % [own.name, f.name]] = "%s.%s" % [own.name, f.name]
	names.merge(filters.names)
	# ...and what runs a behavior tree, by the variable that holds it
	for key: String in _behavior_trees:
		for run: String in _behavior_trees[key].runs.values():
			names[run] = key + ".run"
	return names


## A problem said in GDScript's words: the lowering's own types (`Entity:Snake`, `Query:Coin`) as the script wrote them.
## (What the compiler says of the Purr the lowering wrote is in them already: compiler/src/host_words.c.)
static func gd_words(message: String) -> String:
	var pairs := [["\\bEntity:(\\w+)", "$1"], ["\\bInstance:(\\w+)", "$1"], ["\\bRow:(\\w+)", "$1"], ["\\bInput:(\\w+)", "$1"],
		["\\bQuery:(\\w+)", "Simulated.find_all($1)"], ["\\bEnum:([\\w.]+)", "$1"], ["\\bSignal:(\\w+)", "signal $1"],
		["\\bEntity\\b", "Node"]]
	for pair in pairs:
		message = RegEx.create_from_string(pair[0]).sub(message, pair[1], true)
	return message


func _emit(s: String, file: String, line: int, col := 1) -> void:
	if s.contains(PART):
		s = s.replace(PART, "")
	for part in s.split("\n"):
		_out.append(part)
		_from.append({"file": file, "line": line, "col": col})


static func _escape(s: String) -> String:
	return s.replace("\\", "\\\\").replace("\"", "\\\"")


# ---------------------------------------------------------------------------
# A simulated class: its component, its statics, its signals

const TYPES := {"int": "int", "float": "float", "bool": "bool", "String": "string", "Vector2": "float2",
	"Vector3": "float3", "Vector4": "float4", "Vector2i": "int2", "Vector3i": "int3", "Quaternion": "quaternion", "Color": "Color",
	"Rect2": "Godot.Rect2", "Rect2i": "Godot.Rect2i", "AABB": "Godot.AABB"}
## Packed*Array types accepted as Purr List<T>, and the corresponding GDScript array types
const PACKED_ARRAYS := {
	"PackedInt32Array": ["List<int>", "Array[int]"],
	"PackedFloat32Array": ["List<float>", "Array[float]"],
	"PackedVector2Array": ["List<float2>", "Array[Vector2]"],
	"PackedVector3Array": ["List<float3>", "Array[Vector3]"],
	"PackedColorArray": ["List<Color>", "Array[Color]"],
}
## Purr map key types supported deterministically
const MAP_KEY_PURR := ["int", "string", "int2", "int3", "PlayerID", "Entity"]
## A field or parameter of these types holds another node of the match: an Entity
const NODE_TYPES := ["Node", "Node3D", "SimulatedIdentity", "SimulatedIdentity2D", "SimulatedRigidBody3D", "SimulatedAnimatableBody3D",
	"SimulatedVehicleBody3D", "VehicleBody3D", "VehicleWheel3D", "CollisionShape3D", "CollisionShape2D", "CollisionPolygon2D", "CollisionShape",
	"SimulatedCharacterBody3D", "SimulatedArea3D", "PhysicsBody3D", "RigidBody3D", "CollisionObject3D", "Area3D", "StaticBody3D", "AnimatableBody3D", "CharacterBody3D",
	"RayCast3D", "RayCast2D", "RayCast", "NavigationObstacle3D", "NavigationRegion3D", "NavigationLink3D", "TileMapLayer", "Marker3D", "Marker2D", "Node2D", "SimulatedRigidBody2D", "SimulatedAnimatableBody2D", "SimulatedCharacterBody2D", "SimulatedArea2D",
	"PhysicsBody2D", "RigidBody2D", "CollisionObject2D", "Area2D", "StaticBody2D", "AnimatableBody2D", "CharacterBody2D"]


static func _empty_packed_array(e: Dictionary) -> String:
	return _packed_array(e) if e.k == "call" and e.args.is_empty() else ""


# The Packed array a value makes by its name, `PackedInt32Array([1, 2])`, or ""
static func _packed_array(e: Dictionary) -> String:
	return e.callee.id if e.k == "call" and e.callee.k == "name" and PACKED_ARRAYS.has(e.callee.id) else ""


## Splits `Array[T]` -> ["Array", "T"] or `Dictionary[K, V]` -> ["Dictionary", "K", "V"]; [] for non-generic
static func parse_generic(t: String) -> Array:
	if t.begins_with("Array[") and t.ends_with("]"):
		return ["Array", t.substr(6, t.length() - 7).strip_edges()]
	if t.begins_with("Dictionary[") and t.ends_with("]"):
		var inner := t.substr(11, t.length() - 12)
		var depth := 0
		for i in inner.length():
			var ch := inner[i]
			if ch == "[":
				depth += 1
			elif ch == "]":
				depth -= 1
			elif ch == "," and depth == 0:
				return ["Dictionary", inner.substr(0, i).strip_edges(), inner.substr(i + 1).strip_edges()]
	return []


# The components of the project's .purr files, whose nodes are SimulatedComponents: a class each that the match has already
func _declare_components() -> void:
	if shared_components.is_empty():
		return
	var names := {}
	for name: String in shared_components:
		var of: Dictionary = shared_components[name]
		names[name] = name
		names[of.node] = name
		var fields := {}
		var local_fields := {}
		for f: Dictionary in of.fields:
			(local_fields if f.has("local") else fields)[f.name] = {"name": f.name, "type": gd_of_shared(f.as), "value": null, "inferred": false,
				"export": true, "line": f.line, "col": f.column}
		var signals := {}
		var sent := {}
		for member: String in of.members:
			(signals if shared_events.has(of.members[member]) else sent)[member] = {"name": member, "purr": of.members[member]}
		add_class(name, _class_with({"name": name, "file": of.file, "line": of.line, "base": "SimulatedComponent", "fields": fields,
			"local_fields": local_fields, "chain": [name], "purr": true, "signals": signals, "sent": sent}))
	_tokens[PurrGDParser.COMPONENTS] = names


# The events of the project's .purr files: signals of the components' nodes and of their namespaces' classes, `Duel.hit`
func _declare_shared_signals() -> void:
	for name: String in shared_events:
		var its: Dictionary = shared_events[name]
		var params: Array = its.values.map(func(v: Dictionary) -> Dictionary:
			var type := gd_of_shared(v.type)
			return {"name": v.name, "declared": RegEx.create_from_string("\\bPlayerID\\b").sub(type, "int", true), "type": type, "purr": v.type})
		_signals[name] = {"params": params, "file": "", "line": 0, "space": name.get_basename() if name.contains(".") else "", "called": its.called}


## The .purr event that `called` says on a component's node: its name in the match, "" for none
func shared_signal(cls: String, called: String) -> String:
	var owner := declaring(cls, "signals", called)
	return _classes[owner].signals[called].get("purr", "") if owner != "" else ""


## ...and the one that `Duel.hit` says, each of which in the match its namespace's class has
func shared_world_signal(said: String) -> String:
	for name: String in shared_events:
		if name.contains(".") and "%s.%s" % [name.get_basename(), shared_events[name].called] == said:
			return name
	return ""


## What a script calls a signal: `damaged`, and `Duel.hit` for a .purr file's event
func signal_said(sig: String) -> String:
	var its: Dictionary = _signals.get(sig, {})
	return sig if not its.has("called") else its.called if its.space == "" else "%s.%s" % [its.space, its.called]


## ...and what the match does
func signal_event(sig: String) -> String:
	return sig if _signals.get(sig, {}).has("called") else "Godot.Signals." + sig


## Declares a class of the match: the one way into `_classes`
func add_class(cls: String, its: Dictionary) -> void:
	var again := _classes.has(cls)
	_classes[cls] = its
	_grown += 1
	if again:   # (in the place of another of its name)
		_index_all()
	else:
		_index(cls)


## A function more of a class that's declared
func add_function(cls: String, f: Dictionary) -> void:
	_classes[cls].funcs.append(f)
	_grown += 1
	if _named.has(f.name):
		_index_all()
	else:
		_named[f.name] = [[cls, f]]


func _index_all() -> void:
	for kept: Dictionary in [_named, _under, _of_file]:
		kept.clear()
	for cls: String in _classes:
		_index(cls)


func _index(cls: String) -> void:
	for f: Dictionary in _classes[cls].get("funcs", []):
		_named.get_or_add(f.name, []).append([cls, f])
	for of: String in _classes[cls].chain:
		if of != cls:
			_under.get_or_add(of, []).append(cls)
	_of_file.get_or_add(_classes[cls].file, cls)


## Every function of this name the match's classes have, as [class, function], in the order of the classes
func functions_named(name: String) -> Array:
	return _named.get(name, [])


## The classes that extend `cls`, itself or by another
func under(cls: String) -> Array:
	return _under.get(cls, [])


## The first class of a script, "" for none
func class_of(path: String) -> String:
	return _of_file.get(path, "")


# One of _classes, with `its` own: a script's class and a .purr file's component each say what they have, and have none of the rest
static func _class_with(its: Dictionary) -> Dictionary:
	return its.merged({"animators": {}, "agents": {}, "statics": {}, "local_statics": {}, "signals": {}, "funcs": [], "consts": {}, "enums": {},
		"parent": "", "overridden": {}, "copies": {}, "cmd_by_class": {}, "bindings": [], "commands": [], "bound_sim": {}, "bound_local": {},
		"cmd_names": {}, "view_calls": {}, "filters": {}})


## A type as purr tells the lowering of one (shared_type_lowered), as a script writes it
static func gd_of_shared(type: String) -> String:
	return RegEx.create_from_string("\\bEntity\\b").sub(type, "Node", true)


func _declare(c: Dictionary) -> void:
	var parent := ""
	var base: String = c.extends
	if not BASES.has(base):
		if not _classes.has(base):
			return
		# A simulated script's child: its entity has every component of its chain, each with its class's own fields
		parent = base
		base = _classes[parent].base
	var chain: Array = (_classes[parent].chain if parent != "" else []) + [c.name]
	# A field or static var named with `_` is this machine's: never in the match, never read by the lowering
	var fields := {}
	var local_fields := {}
	var animators := {}
	var agents := {}
	for f in c.fields:
		if f.name.begins_with("_"):
			local_fields[f.name] = f
		elif f.type == "PurrAnimator":
			animators[f.name] = f
			uses_animator = true
			_animator_classes[c.name] = true
		elif f.type == PurrLowerAgent.TYPE:
			agents[f.name] = f
		else:
			var fkey := "field:%s.%s" % [c.name, f.name]
			if _player_types.has(fkey):
				f.type = _apply_player_type(f.type, _player_types[fkey])
			fields[f.name] = f
	var statics := {}
	var local_statics := {}
	for sf in c.get("statics", []):
		if sf.get("in_match", false):
			continue   # a constant, among them since an earlier build
		if sf.name.begins_with("_"):
			local_statics[sf.name] = sf
		else:
			var skey := "static:%s.%s" % [c.name, sf.name]
			if _player_types.has(skey):
				sf.type = _apply_player_type(sf.type, _player_types[skey])
			statics[sf.name] = sf
	var signals := {}
	for s in c.signals:
		signals[s.name] = s
	var consts := {}
	for k in c.consts:
		consts[k.name] = k
	var enums := _register_enums(c)
	add_class(c.name, _class_with({"name": c.name, "named": c.named, "file": c.file, "line": c.line, "base": base, "fields": fields,
		"local_fields": local_fields, "animators": animators, "agents": agents, "statics": statics, "local_statics": local_statics, "signals": signals,
		"funcs": c.funcs, "consts": consts, "enums": enums, "parent": parent, "chain": chain}))
	# What it writes again of its ancestors': their function runs for every entity of theirs but this class's
	for f in c.funcs:
		f["cls"] = c.name
		if f.read and f.name != "_order":
			_overrides(chain, f.name)
	_infer_types(c)


# `var cap := TOP_SPEED * 2`: a field, static or const of the type its first value works out to. A problem in the
# value is said where the component or singleton is written. True where one that had no type has one now
func _infer_types(c: Dictionary) -> bool:
	var statics: Dictionary = _classes[c.name].statics
	var untyped := func(f: Dictionary) -> bool: return f.type == ""
	var had: int = (c.consts + c.fields + c.get("statics", [])).filter(untyped).size()
	for f in c.consts + c.fields + c.get("statics", []):
		if f.type == "" and f.value != null and (f.get("inferred", false) or f in c.consts):
			var packed := _packed_array(f.value)
			if packed != "" and f not in c.consts:
				f.type = packed
				continue
			var quiet := errors.size()
			var ctx := _ctx_of({}, "const")
			ctx.const_class = c.name
			var t: String = ctx.expr(f.value)[1]
			errors.resize(quiet)
			if TYPES.has(t) or shared_types.has(t):
				f.type = t
			elif t.begins_with("Enum:"):
				f.type = t.substr(5)
			elif not f in c.consts and t != "" and t == _written_new(f.value) and _purr_type(t) != "":   # `var shape := Navigation.Obstacle.new()`
				f.type = t
			elif f in c.consts and (t.begins_with("Array[") or t.begins_with("Dictionary[")):   # `const STEPS := [1, 2]`
				f.type = t.replace("Enum:", "")
	# A constant dictionary or list of text, which no constant of Purr's holds: a static the match keeps, which nothing sets
	for k in c.consts:
		if k.value != null and _kept_in_match(k, c.name):
			k.in_match = true
			statics[k.name] = k
			if not k in c.statics:
				c.statics.append(k)
	return (c.consts + c.fields + c.get("statics", [])).filter(untyped).size() < had


func _kept_in_match(k: Dictionary, cls: String) -> bool:
	if k.value.k == "dictionary":
		return k.type.begins_with("Dictionary[") and not k.value.pairs.is_empty() and _purr_type(k.type, cls) != ""
	return k.value.k == "array" and k.type == "Array[String]" and not k.value.items.is_empty()


# The last class of `chain` has its own `name` (written, or copied): each ancestor's that has one runs without it
func _overrides(chain: Array, name: String) -> void:
	var cls: String = chain[chain.size() - 1]
	for a in chain.slice(0, chain.size() - 1):
		for g in _classes[a].funcs:
			if g.name == name and g.read:
				var by: Array = _classes[a].overridden.get(name, [])
				if not by.has(cls):
					by.append(cls)
				_classes[a].overridden[name] = by


# A helper a child writes again (`heal`): each function of an ancestor's that reaches it, through its helpers, is
# copied as the child's, lowered with the child's chain, where `heal` is the child's; the ancestor's own runs `without`
# the child. A copy a class, chosen as the build lowers, costs nothing at run time where a check of the
# entity's class in each call would
func _plan_copies(parsed: Array) -> void:
	# The helpers each function calls, by name: of the classes others extend, which are the ones asked about
	var extended := {}
	for name in _classes:
		var chain: Array = _classes[name].chain
		for i in chain.size() - 1:
			extended[chain[i]] = true
	var calls := {}
	for c in parsed:
		if not _classes.has(c.name) or not extended.has(c.name):
			continue
		for f in c.funcs:
			if not f.read or f.name == "_order":
				continue
			var quiet := errors.size()
			var ctx := _new_ctx(_classes[c.name], f, "helper")
			ctx.planning = true
			ctx.run(f.body)
			errors.resize(quiet)
			calls["%s.%s" % [c.name, f.name]] = ctx.called
	for c in parsed:
		if not _classes.has(c.name) or _classes[c.name].chain.size() < 2:
			continue
		var info: Dictionary = _classes[c.name]
		var chain: Array = info.chain
		var changed := true
		while changed:
			changed = false
			for i in chain.size() - 1:
				var anc: Dictionary = _classes[chain[i]]
				for f in anc.funcs:
					if not f.read or info.copies.has(f.name) or _nearest(chain, f.name).get("cls", "") != chain[i]:
						continue
					for h in calls.get("%s.%s" % [chain[i], f.name], {}):
						if not _own_after(chain, i, h) and not info.copies.has(h):
							continue
						if anc.cmd_names.has(f.name):   # one handler, which runs the class's own (_command)
							var of: Array = anc.cmd_by_class.get_or_add(f.name, [])
							if not of.has(c.name):
								of.append(c.name)
							break
						info.copies[f.name] = f
						_overrides(chain, f.name)
						changed = true
						break
	# ...and an ancestor's copy runs without each class under it that has its own, once every copy is known
	for cls: String in _classes:
		var info: Dictionary = _classes[cls]
		var own: Array = info.funcs.filter(func(f: Dictionary) -> bool: return f.read).map(func(f: Dictionary) -> String: return f.name) + info.copies.keys()
		for a: String in info.chain.slice(0, info.chain.size() - 1):
			for name: String in own:
				if _classes[a].copies.has(name):
					var by: Array = _classes[a].overridden.get_or_add(name, [])
					if not by.has(cls):
						by.append(cls)
	_file = ""


## The helper `name` a node of `cls` runs: [the class it's written as, its function], the nearest of its class and the
## ancestors that has one, or a copy (_plan_copies). [] for none
func nearest_run(cls: String, name: String) -> Array:
	var chain: Array = _classes[cls].chain if _classes.has(cls) else []
	for i in range(chain.size() - 1, -1, -1):
		var info: Dictionary = _classes[chain[i]]
		if info.copies.has(name):
			return [chain[i], info.copies[name]]
		for f in info.funcs:
			if f.name == name and f.read:
				return [chain[i], f]
	return []


# The function `name` a node of `chain`'s last class runs: the nearest class's that writes it
func _nearest(chain: Array, name: String) -> Dictionary:
	for i in range(chain.size() - 1, -1, -1):
		for g in _classes[chain[i]].funcs:
			if g.name == name and g.read:
				return g
	return {}


# Whether a class of `chain` after the i-th writes `name`
func _own_after(chain: Array, i: int, name: String) -> bool:
	for j in range(i + 1, chain.size()):
		for g in _classes[chain[j]].funcs:
			if g.name == name and g.read:
				return true
	return false


## The class of `cls`'s chain (itself or an ancestor) whose `what` ("fields", "statics", "signals", "consts") has `name`; "" for none
func declaring(cls: String, what: String, name: String) -> String:
	if not _classes.has(cls):
		return ""
	var chain: Array = _classes[cls].chain
	for i in range(chain.size() - 1, -1, -1):
		if _classes[chain[i]][what].has(name):
			return chain[i]
	return ""


func _declare_signals(c: Dictionary) -> void:
	if not _classes.has(c.name) and not _systems.has(c.name):
		return
	for s in c.signals:
		check_name(s)
		if s.name.begins_with("_") and s.params.any(func(p: Dictionary) -> bool: return _purr_type(p.type, c.name) == ""):
			continue   # this machine's: it carries what the match has none of
		var params := []
		for pi in s.params.size():
			var p: Dictionary = s.params[pi]
			check_name(p)
			var skey := "signal:%s.%d" % [s.name, pi]
			var ptype: String = _apply_player_type(p.type, _player_types[skey]) if _player_types.has(skey) else p.type
			var t := _purr_type(ptype) if not "TrackedTransform" in ptype else ""
			if t == "":
				_type_error(p.line, p.col, "PGD0050", "Signal `%s` parameter `%s`" % [s.name, p.name], ptype, "%s: int" % p.name)
				continue
			params.append({"name": p.name, "declared": p.type, "type": ptype, "purr": t})
		if _signals.has(s.name):
			var was: Dictionary = _signals[s.name]
			if _signature(was.params) != _signature(params):
				_error(s.line, s.col, "PGD0051", "Match signal `%s` to its declaration in %s (%s), or rename it." % [s.name, was.file, _signature(was.params)])
			continue
		_signals[s.name] = {"params": params, "file": c.file, "line": s.line}


# The events autoloads' signals (scripts that extend SimulatedEvents): events of the whole match, sent with
# `Events.round_over.emit(3)` and handled by every node with a function under `#@on(Events.round_over)`.
# The rest of such a script is this machine's, as any autoload's, and isn't read.
func _declare_world_signals() -> void:
	for s in events_scripts:
		_file = s.path
		if s.get("autoload", "") == "":
			_error(1, 1, "PGD0082", "Add %s as an autoload in Project Settings > Globals." % s.path.get_file())
			continue
		_autoloads[s.autoload] = true
		var c := PurrGDParser.new().parse(s.text, s.path, {}, _tokens)
		for sig in c.signals:
			check_name(sig)
			if _signals.has(sig.name):
				_error(sig.line, sig.col, "PGD0082", "Rename `%s`. A global event with that name already exists in %s." % [sig.name, _signals[sig.name].file])
				continue
			var params := []
			for pi in sig.params.size():
				var p: Dictionary = sig.params[pi]
				check_name(p)
				var skey := "signal:%s.%d" % [sig.name, pi]
				var ptype: String = _apply_player_type(p.type, _player_types[skey]) if _player_types.has(skey) else p.type
				var t := _purr_type(ptype) if not "TrackedTransform" in ptype else ""
				if t == "":
					_type_error(p.line, p.col, "PGD0050", "Signal `%s` parameter `%s`" % [sig.name, p.name], ptype, "%s: int" % p.name)
					continue
				params.append({"name": p.name, "declared": p.type, "type": ptype, "purr": t})
			_signals[sig.name] = {"params": params, "file": s.path, "line": sig.line, "world": s.autoload}


func _register_enums(c: Dictionary) -> Dictionary:
	var out := {}
	for en in c.get("enums", []):
		var key := "%s.%s" % [c.name, en.name]
		var purr_name := "%s_%s" % [c.name, en.name]
		var members := {}
		for m in en.members:
			members[m.name] = int(m.value)
		_enums[key] = {
			"purr": purr_name,
			"owner": c.name,
			"name": en.name,
			"members": members,
			"order": en.members,
			"file": c.file,
			"line": en.line,
		}
		out[en.name] = key
	return out


func _emit_enums(ordered: Array, system_scripts: Array) -> void:
	var emitted := false
	for c in ordered + system_scripts:
		for en in c.get("enums", []):
			var key := "%s.%s" % [c.name, en.name]
			if not _enums.has(key):
				continue
			var info: Dictionary = _enums[key]
			var items := PackedStringArray()
			for m in info.order:
				items.append("%s = %s" % [word(m.name), _whole(int(m.value))])
			if not emitted:
				_emit("", c.file, en.line)
				emitted = true
			_emit("enum %s { %s }" % [info.purr, ", ".join(items)], c.file, en.line)


## The match's own enums, as `_enums` has a script's: Purr has a member `COMPLETE` as `Complete`
const OWN_ENUMS := {
	"Navigation.PathStatus": {"purr": "Navigation.PathStatus", "members": {"COMPLETE": 0, "PARTIAL": 1, "INVALID": 2}, "own": true},
	"BehaviorTree.Status": {"purr": "BehaviorTrees.Status", "members": {"RUNNING": 0, "SUCCESS": 1, "FAILURE": 2}, "own": true},
}


static func member_of(info: Dictionary, name: String) -> String:
	return name.to_pascal_case() if info.has("own") else name


func resolve_enum(t: String, ctx_cls := "") -> String:
	if t == "BehaviorStatus":
		return "BehaviorTree.Status"
	if _enums.has(t):
		return t
	var cls := ctx_cls if ctx_cls != "" else _cur_class
	if cls != "":
		if _classes.has(cls):
			var owner := declaring(cls, "enums", t)
			if owner != "":
				return "%s.%s" % [owner, t]
		if _systems.has(cls) and _systems[cls].get("enums", {}).has(t):
			return _systems[cls].enums[t]
		if is_input(cls) and _inputs[cls].enums.has(t):
			return _inputs[cls].enums[t]
	return ""


func is_enum_purr(pt: String) -> bool:
	if resources.is_one(pt):   # (a row's number)
		return true
	for info in _enums.values():
		if info.purr == pt:
			return true
	return false


## The plain classes of the scripts the match doesn't have, by name: those that extend `RefCounted`, `Object` or nothing
static func outside_classes(scripts: Array) -> Dictionary:
	var found := {}
	var shares := RegEx.create_from_string("(?m)^(?:class|static\\s+func)\\s")
	for s in scripts:
		var header: Dictionary = s.header if s.has("header") else PurrGDParser.read_header(s.text)
		if header.name != "" and header.extends_path == "" and header.extends in ["", "RefCounted", "Object"]:
			found[header.name] = {"path": s.path, "holds": shares.search(s.text) != null}
	return found


## What to write where simulated code names a class of a plain script (`Cooldown`, `Array[Modules.Cooldown]`) or what
## GDScript can't have of a .purr file (`Combat.Cells`), or "" where it names neither
func outside_said(written: String) -> String:
	for name: String in shared_without:
		if RegEx.create_from_string("(?<![.\\w])%s\\b" % name.replace(".", "\\.")).search(written) != null:
			return shared_without[name]
	for name: String in outside:
		var found := RegEx.create_from_string("(?<![.\\w])%s\\b" % name).search(written)
		if found == null:
			continue
		var file: String = outside[name].path.get_file()
		if outside[name].holds:
			return "The match can't use `%s`: `%s` isn't a simulated script. Write `extends SimulatedIdentity` at the top of it. It needs no node." % [name, file]
		return "The match can't use `%s`: `%s` isn't a simulated script. Write it as `class %s:` in one, such as a `modules.gd` that extends `SimulatedIdentity` and is on no node, and name it `Modules.%s`." % [name, file, name, name]
	return ""


## Godot's types the match has no value of, and what keeps the same there
const INSTEAD := {
	"Transform3D": "keep its place in a Vector3 and its rotation in a Quaternion",
	"Transform2D": "keep its place in a Vector2 and its rotation in a float",
	"Basis": "use a Quaternion, such as `Quaternion.IDENTITY` or `Quaternion(Vector3.UP, angle)`",
	"Plane": "keep its normal in a Vector3 and its distance in a float",
	"NodePath": "export the node itself: `@export var door: %s`",
	"Callable": "keep an enum of what there is to do, and `match` it where it's done",
	"PackedStringArray": "write `Array[String]`",
	"PackedByteArray": "write `Array[int]`",
	"PackedInt64Array": "write `Array[int]`",
	"PackedFloat64Array": "write `Array[float]`",
	"PackedVector4Array": "write `Array[Vector4]`",
}


## What to use where a type is or has in it one of INSTEAD, or ""
func instead(what: String, gd_type: String) -> String:
	for type: String in INSTEAD:
		if RegEx.create_from_string("\\b%s\\b" % type).search(gd_type) == null:
			continue
		var how: String = INSTEAD[type]
		if type == "NodePath":
			how = how % ("Node2D" if flat else "Node3D")
		if gd_type == type:
			return "%s can't be a %s in the match. %s." % [what, type, how[0].to_upper() + how.substr(1)]
		return "%s can't have type `%s` in the match. For each, %s." % [what, gd_type, how]
	return ""


# The type of INSTEAD that a value written out is, `Transform3D.IDENTITY` or `Basis(...)`, or ""
static func unheld(e) -> String:
	while e is Dictionary and e.k in ["call", "attr", "paren"]:
		e = e.callee if e.k == "call" else e.obj if e.k == "attr" else e.e
	return e.id if e is Dictionary and e.k == "name" and INSTEAD.has(e.id) else ""


func _type_error(line: int, col: int, code: String, what: String, gd_type: String, example: String) -> void:
	var plain := outside_said(gd_type)
	if plain != "":
		_error(line, col, "PGD0123", plain)
		return
	if instead(what, gd_type) != "":
		_error(line, col, code, instead(what, gd_type))
		return
	if gd_type.contains("StringName"):
		var texts := RegEx.create_from_string("\\bStringName\\b").sub(gd_type, "String", true)
		_error(line, col, code, "%s can't %s in the match. Write `%s`: it's compared and joined the same." % [what, "be a StringName" if gd_type == "StringName" else "have type `%s`" % gd_type, texts])
		return
	var untyped := RegEx.create_from_string("^(Array\\[|Dictionary\\[.+, ?)(Array|Dictionary)\\]$").search(gd_type)
	if untyped != null:
		_error(line, col, code, "%s can't have type `%s` in the match, as `%s` says nothing of what is in it. Give what one has a class, such as `class Entry:` with `%s` in it, and write `%sEntry]`." % [
			what, gd_type, untyped.get_string(2), "var items: Array[int] = []" if untyped.get_string(2) == "Array" else "var count := 0", untyped.get_string(1)])
		return
	if PurrLowerAgent.godots(gd_type) != "":
		_error(line, col, PurrLowerAgent.CODE, PurrLowerAgent.godots(gd_type))
		return
	var named: Array = _inputs.keys().filter(func(own): return RegEx.create_from_string("\\b%s\\b" % own).search(gd_type) != null)
	if not named.is_empty():
		_error(line, col, "PGD0117", "%s can't be `%s`: the player's input is a tick's, so the match doesn't hold it. Take it as a parameter where you need it (`func _step(_delta: float, input: %s) -> void:`) and keep its values." % [what, gd_type, named[0]])
	elif gd_type == "Array":
		_error(line, col, code, "%s needs an element type, e.g. `Array[int]`." % what)
	elif gd_type == "Dictionary":
		_error(line, col, code, "%s needs key and value types, e.g. `Dictionary[int, int]`." % what)
	elif gd_type.begins_with("Dictionary["):
		var g := parse_generic(gd_type)
		if g.size() == 3:
			var kt := _purr_type(g[1])
			if kt != "" and not kt in MAP_KEY_PURR and not is_enum_purr(kt):
				_error(line, col, code, "%s can't use `%s` as a Dictionary key. Use int, String, Vector2i, Vector3i, an enum or a simulated node." % [what, g[1]])
				return
		_error(line, col, code, "%s can't have type `%s` in the match. Write `%s`." % [what, gd_type, example])
	elif _placed_in(gd_type) != "":
		var its := _placed_in(gd_type)
		_error(line, col, code, "%s can't have type `%s` in the match, which has a node's place and nothing else of it. Write `%s` for its place, or start its name with `_` to use the %s on this machine." % [
			what, gd_type, gd_type.replace(its, "Node3D" if ClassDB.is_parent_class(its, "Node3D") else "Node2D"), its])
	elif resources.why(gd_type) != "":
		_error(line, col, code, "%s can't have type `%s`: %s." % [what, gd_type, resources.why(gd_type)])
	elif _resource_in(gd_type) != "":
		_error(line, col, code, "%s can't have type `%s`: the match can't read a Resource. Export each value it needs instead, such as `@export var hp := 100`, or read the Resource from `_process` or a view." % [what, gd_type])
	else:
		_error(line, col, code, "%s needs a supported simulation type. Try `%s`." % [what, example])


## The class of Godot's own nodes with a place that a type is or has in it (`MeshInstance3D`, `Array[Sprite2D]`), or "". Not
## a camera, which is where this machine's player looks from, a joint or what a headset tracks
static func _placed_in(gd_type: String) -> String:
	for word in RegEx.create_from_string("\\w+").search_all(gd_type):
		var its := word.get_string()
		if ClassDB.class_exists(its) and (ClassDB.is_parent_class(its, "Node3D") or ClassDB.is_parent_class(its, "Node2D")) \
				and not ["Camera3D", "Camera2D", "Joint3D", "Joint2D", "XRNode3D"].any(func(no: String) -> bool: return ClassDB.is_parent_class(its, no)):
			return its
	return ""


## The Resource a type is or has in it (`ItemData`, `Array[ItemData]`): the project's class or Godot's own, or "". (A
## PackedScene is one the match does hold.)
static func _resource_in(gd_type: String) -> String:
	var bases := {}
	for entry in ProjectSettings.get_global_class_list():
		bases[str(entry["class"])] = str(entry.base)
	for word in RegEx.create_from_string("[\\w.]+").search_all(gd_type):   # (`ItemData.Kind`, its enum, is none)
		var native := word.get_string()
		while bases.has(native):
			native = bases[native]
		if native != "PackedScene" and ClassDB.class_exists(native) and ClassDB.is_parent_class(native, "Resource"):
			return word.get_string()
	return ""


static func _signature(params: Array) -> String:
	var parts := PackedStringArray()
	for p in params:
		parts.append("%s: %s" % [p.name, p.purr])
	return ", ".join(parts)


## The Purr type of a GDScript type a field, a parameter or a signal's value has ("" for none the match holds)
func _purr_type(t: String, ctx_cls := "") -> String:
	if shared_types.has(t):
		resources.use(t)
		return resources.data_of(t) if resources.is_one(t) else t
	if TYPES.has(t):
		return TYPES[t]
	var ek := resolve_enum(t, ctx_cls)
	if ek != "":
		return _enums[ek].purr
	if t == "Geometry.Mesh" or t == "Geometry.MeshData":
		return "Geometry.Mesh"
	if t == "Geometry.Bounds":
		return "Geometry.Bounds"
	if t == "Navigation.NavMesh":
		return "Navigation.NavMesh"
	if PurrLowerObstacle.VALUES.has(t):
		return PurrLowerObstacle.VALUES[t][0]
	if t == PurrLowerTiles.DATA:
		PurrLowerTiles.uses(self)
		return "Tiles.Tile"
	if t == "Navigation.Hit":
		return "Godot.NavHit"
	if t == "Navigation.NearestPoint":
		return "Godot.NavNearest"
	if t == "Chunks.Chunk":
		uses_chunks = true
		return "Chunks.Chunk"
	if t == "PurrAnimatorStateInfo":
		uses_animator = true
		return "Animator.StateInfo"
	if t == "PurrAnimatorTransitionInfo":
		uses_animator = true
		return "Animator.TransitionInfo"
	if PACKED_ARRAYS.has(t):
		return PACKED_ARRAYS[t][0]
	if t == "PackedScene":
		return "int"
	if t == "PlayerID":
		return "PlayerID"
	if t == "Audience":
		return "Audience"
	if t == "VisibilityGroup":
		return "VisibilityGroup"
	if t == "PlayerCamera":
		return "PurrPlayerCamera"
	if t == "TrackedTransform":
		return t
	if t in NODE_TYPES or _classes.has(t) or PurrLowerShape.SHAPES.has(t):
		return "Entity"
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		var elem := _purr_type(g[1], ctx_cls)
		return ("List<%s>" % elem) if elem != "" else ""
	if g.size() == 3 and g[0] == "Dictionary":
		var kt := _purr_type(g[1], ctx_cls)
		var vt := _purr_type(g[2], ctx_cls)
		if kt == "" or vt == "" or (not kt in MAP_KEY_PURR and not is_enum_purr(kt)):
			return ""
		return "Map<%s, %s>" % [kt, vt]
	return ""


## The simulated base with the speed of one of Godot's own bodies (`RigidBody3D`), or "": a script on it isn't known
static func moving_body(cls: String) -> String:
	var base := "Simulated" + cls.trim_prefix("Simulated")
	return base if base in ["SimulatedRigidBody3D", "SimulatedVehicleBody3D", "SimulatedCharacterBody3D", "SimulatedRigidBody2D", "SimulatedCharacterBody2D"] else ""


## ...or one of its bodies that never move, or only by code, which has what a belt has (PurrLowerBelt)
static func native_body(cls: String) -> bool:
	return moving_body(cls) != "" or cls in PurrLowerBelt.BODIES


## The lowering's own type of a GDScript type: TYPES' names, "Entity:<Class>" or "Entity", "PackedScene",
## "Enum:<Class>.<Enum>", "Array[<ctx>]", "Dictionary[<ctx>, <ctx>]"
func _ctx_type(t: String, ctx_cls := "") -> String:
	if shared_types.has(t) and not _enums.has(t):
		return t
	if TYPES.has(t) or t == "PackedScene" or t == "PlayerID" or t == "Audience" or t == "VisibilityGroup" or t == "PlayerCamera" or t == "TrackedTransform":
		return t
	var ek := resolve_enum(t, ctx_cls)
	if ek != "":
		return "Enum:" + ek
	if t == "Geometry.Mesh" or t == "Geometry.MeshData" or t == "Geometry.Bounds":
		return "Geometry.Mesh" if t == "Geometry.MeshData" else t
	if t == "Navigation.NavMesh" or t == "Navigation.Hit" or t == "Navigation.NearestPoint" or PurrLowerObstacle.VALUES.has(t):
		return t
	if t == "Chunks.Chunk":
		uses_chunks = true
		return t
	if t == "PurrAnimatorStateInfo" or t == "PurrAnimatorTransitionInfo":
		uses_animator = true
		return t
	if PACKED_ARRAYS.has(t):
		return PACKED_ARRAYS[t][1]
	if _classes.has(t):
		return "Entity:" + t
	if t == "SimulatedVehicleBody3D":
		return PurrLowerVehicle.CAR
	if t in ["VehicleBody3D", "VehicleWheel3D", PurrLowerTiles.LAYER] or t in PurrLowerShape.TYPES or PurrLowerShape.SHAPES.has(t) or t in PurrLowerRay.TYPES or t in PurrLowerObstacle.TYPES:
		return "Entity:" + t   # Whose members simulated code has with no class of the game's (PurrLowerVehicle, PurrLowerShape, PurrLowerRay, PurrLowerObstacle, PurrLowerTiles)
	if t == PurrLowerTiles.DATA:
		return t
	if native_body(t):
		return "Entity:" + t   # ...and a body's speed, or its belt's
	if t in NODE_TYPES:
		return "Entity"
	if t == ("KinematicCollision2D" if flat else "KinematicCollision3D"):
		return "Collision"
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		var elem := _ctx_type(g[1], ctx_cls)
		return ("Array[%s]" % elem) if elem != "" else ""
	if g.size() == 3 and g[0] == "Dictionary":
		var kt := _ctx_type(g[1], ctx_cls)
		var vt := _ctx_type(g[2], ctx_cls)
		if kt == "" or vt == "" or (not kt.begins_with("Enum:") and not purr_of_ctx(kt) in MAP_KEY_PURR and not is_enum_purr(kt)):
			return ""
		return "Dictionary[%s, %s]" % [kt, vt]
	return ""


## Converts an internal ctx type ("Entity:Enemy", "Array[Entity:Enemy]", "PlayerID", etc.) to a Purr type
func purr_of_ctx(t: String) -> String:
	if shared_types.has(t):
		resources.use(t)
		return resources.data_of(t) if resources.is_one(t) else t
	if t == "Collision":
		return "Godot.Collision2D" if flat else "Godot.Collision3D"
	if TYPES.has(t):
		return TYPES[t]
	if t.begins_with("Enum:"):
		var ek := t.substr(5)
		return _enums[ek].purr if _enums.has(ek) else ""
	if t == "Geometry.Mesh" or t == "Geometry.MeshData" or t == "Geometry.Bounds":
		return "Geometry.Mesh" if t == "Geometry.MeshData" else t
	if t == "Navigation.NavMesh":
		return t
	if PurrLowerObstacle.VALUES.has(t):
		return PurrLowerObstacle.VALUES[t][0]
	if t == PurrLowerTiles.DATA:
		return "Tiles.Tile"
	if t == PurrLowerTiles.SET:   # (what a layer's `tile_set` is asked by)
		return "Entity"
	if t == "Navigation.Hit":
		return "Godot.NavHit"
	if t == "Navigation.NearestPoint":
		return "Godot.NavNearest"
	if t == "Chunks.Chunk":
		uses_chunks = true
		return t
	if t == "PurrAnimatorStateInfo":
		uses_animator = true
		return "Animator.StateInfo"
	if t == "PurrAnimatorTransitionInfo":
		uses_animator = true
		return "Animator.TransitionInfo"
	if PACKED_ARRAYS.has(t):
		return PACKED_ARRAYS[t][0]
	if t == "PackedScene":
		return "int"
	if t == "PlayerID":
		return "PlayerID"
	if t == "Audience":
		return "Audience"
	if t == "VisibilityGroup":
		return "VisibilityGroup"
	if t == "PlayerCamera":
		return "PurrPlayerCamera"
	if t == "TrackedTransform":
		return t
	if t == "Entity" or t.begins_with("Entity:"):
		return "Entity"
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		var elem := purr_of_ctx(g[1])
		return ("List<%s>" % elem) if elem != "" else ""
	if g.size() == 3 and g[0] == "Dictionary":
		var kt := purr_of_ctx(g[1])
		var vt := purr_of_ctx(g[2])
		if kt == "" or vt == "":
			return ""
		return "Map<%s, %s>" % [kt, vt]
	return ""


## Whether a GDScript type can be carried by a Purr command (plain values, String, Entity, enums, or List of plain values)
func is_command_type(t: String, ctx_cls := "") -> bool:
	if t == "PackedScene" or t == "":
		return false
	if TYPES.has(t) or PACKED_ARRAYS.has(t) or t in NODE_TYPES or _classes.has(t) or resolve_enum(t, ctx_cls) != "":
		return true
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		var elem: String = g[1]
		return elem != "String" and elem != "PackedScene" and (TYPES.has(elem) or elem in NODE_TYPES or _classes.has(elem) or resolve_enum(elem, ctx_cls) != "")
	return false


# ---------------------------------------------------------------------------
# Validating what a script says of its functions (its attributes, and the calls in `_ready` that did before them),
# ordering and time scale

## Whether any of the project's simulated scripts has a function of this name
func has_function(name: String) -> bool:
	if _function_names.is_empty():
		for owner in _classes.values() + _systems.values() + _inputs.values():
			for f in owner.funcs:
				_function_names[f.name] = true
	return _function_names.has(name)


## Whether `cls`, or a class it extends, has a property `name` with a getter
func has_property(cls: String, name: String) -> bool:
	return has_function(PurrGDParser.GETTER % name) and not _find_func_any(cls, PurrGDParser.GETTER % name).is_empty()


## Whether GDScript hands a value of this type as itself, so what a function does to it the caller's has: an array, a
## dictionary, a mesh. Any other is a value, copied.
static func by_reference(t: String) -> bool:
	return t.begins_with("Array") or t.begins_with("Dictionary") or PACKED_ARRAYS.has(t) or PurrLowerObstacle.VALUES.has(t) or t in ["Geometry.Mesh", "Geometry.MeshData"]


# What a function is known by in `_written`: a class's with its ancestors' and children's of the same name, since a
# call may run any of them
func _written_key(cls: String, fn: String) -> String:
	return "%s.%s" % [_classes[cls].chain[0] if _classes.has(cls) else cls, fn]


## The parameters `fn` of `cls` changes in place (`to.append(x)`, `to[0] = x`, or handed to a function that does), by
## number: `mut` in Purr
func written_params(cls: String, fn: String) -> Dictionary:
	return _written.get(_written_key(cls, fn), {})


## The same by the function's name alone, whichever class's it is
func written_by_name(fn: String) -> Dictionary:
	return _written_names.get(fn, {})


# Which parameters are changed in place, asked again until a pass over the calls finds no more
func _find_written(classes: Array) -> void:
	_written = {}
	_written_names = {}
	var more := true
	while more:
		more = false
		for c in classes:
			for f in c.funcs:
				if not f.read:
					continue
				var key := _written_key(c.name, f.name)
				for pi in f.params.size():
					if not (by_reference(f.params[pi].type) or data.types.has(f.params[pi].type)) or _written.get(key, {}).has(pi):
						continue
					var at := _changed_at(f.body, f.params[pi].name)
					if at < 0:
						continue
					var set_at := _set_at(f.body, f.params[pi].name)
					if set_at >= 0 and set_at <= at:   # its own by then: `list = list.duplicate()`, then changed
						continue
					if not _written.has(key):
						_written[key] = {}
					if not _written_names.has(f.name):
						_written_names[f.name] = {}
					_written[key][pi] = true
					_written_names[f.name][pi] = true
					more = true


# The first line that changes what `name` holds in place, -1 for none
func _changed_at(node, name: String) -> int:
	var at := -1
	if node is Dictionary:
		if node.get("k", "") == "assign" and node.target.k != "name" and _place_root(node.target) == name:
			at = node.line
		elif node.get("k", "") == "call":
			if node.callee.k == "attr" and node.callee.name in MUTATING_METHODS and _place_root(node.callee.obj) == name:
				at = node.line
			elif handed_written(node).has(name):
				at = node.line
	elif not node is Array:
		return -1
	for part in (node.values() if node is Dictionary else node):
		if part is Dictionary or part is Array:
			var found := _changed_at(part, name)
			if found >= 0 and (at < 0 or found < at):
				at = found
	return at


# The first line that sets `name` to something else, -1 for none
func _set_at(stmts: Array, name: String) -> int:
	for pair in _ctx_script._all_stmts(stmts):
		if pair[0].k == "assign" and pair[0].target.k == "name" and pair[0].target.id == name:
			return pair[0].line
	return -1


# What a place starts at, a name or a call
static func _place_base(e: Dictionary) -> Dictionary:
	while e.k in ["attr", "index", "data_get", "data_some"]:
		e = e.e if e.k == "data_some" else e.obj
	return e


# The name a place starts at: `bag` of `bag.items[0]`, "" for what isn't one
static func _place_root(e: Dictionary) -> String:
	e = _place_base(e)
	return e.id if e.k == "name" else ""


## The names handed under `node` to a function that changes what it is handed, by the function's name alone
func handed_written(node) -> Dictionary:
	var out := {}
	if node is Dictionary:
		if node.get("k", "") == "call" and node.callee.k in ["name", "attr"]:
			var fn: String = node.callee.id if node.callee.k == "name" else node.callee.name
			var taken: Dictionary = written_by_name(fn)
			for i in taken:
				if i < node.args.size() and _place_root(node.args[i]) != "":
					out[_place_root(node.args[i])] = true
	elif not node is Array:
		return out
	if _written_names.is_empty():
		return out
	for part in (node.values() if node is Dictionary else node):
		if part is Dictionary or part is Array:
			out.merge(handed_written(part))
	return out


# A parameter as Purr takes it: `mut` where the function changes what it was handed. One the function sets, or a value
# it changes, is a local of its own from the start, in `pre`
func _param_text(cls: String, f: Dictionary, pi: int, purr: String, pre: Array) -> String:
	var p: Dictionary = f.params[pi]
	if is_input(p.type):
		return "%s %s" % [purr, p.name]
	if written_params(cls, f.name).has(pi):
		if _set_at(f.body, p.name) >= 0:   # changed, then set to another: the caller has the first
			pre.append("mut %s %s = %s__given;" % [purr, p.name, p.name])
			return "mut %s %s__given" % [purr, p.name]
		return "mut %s %s" % [purr, p.name]
	# A node's fields set (`wheel.brake = 3.0`) are the node's: the parameter still names it
	var changed: bool = _set_at(f.body, p.name) >= 0 if param_ctx_type(cls, f.name, pi, p.type).begins_with("Entity") \
		else _assigned(f.body).has(p.name) or handed_written(f.body).has(p.name)
	if changed:
		pre.append("mut %s %s = %s__given;" % [purr, p.name, p.name])
		return "%s %s__given" % [purr, p.name]
	return "%s %s" % [purr, p.name]


func _find_func_any(cls: String, name: String) -> Dictionary:
	if _classes.has(cls):
		var chain: Array = _classes[cls].chain
		for i in range(chain.size() - 1, -1, -1):
			for f in _classes[chain[i]].funcs:
				if f.name == name:
					return f
	elif _systems.has(cls):
		for f in _systems[cls].funcs:
			if f.name == name:
				return f
	elif is_input(cls):
		for f in _inputs[cls].funcs:
			if f.name == name:
				return f
	return {}


func _is_inherited_bound(info: Dictionary, fn_name: String) -> bool:
	var chain: Array = info.chain
	for i in range(chain.size() - 2, -1, -1):
		var anc: Dictionary = _classes[chain[i]]
		if anc.bound_sim.has(fn_name) or anc.bound_local.has(fn_name) or anc.cmd_names.has(fn_name):
			return true
	return false


func _mark_correction(info: Dictionary, b: Dictionary) -> void:
	var mark := "#@%s" % b.kind
	if b.args.size() != 1 or b.args[0].k != "name" or not b.chain.is_empty():
		_error(b.line, b.col, "PGD0097", "Write `%s` on the line above the field instead: `Simulated.%s` takes one field's name." % [mark, b.kind])
		return
	var id: String = b.args[0].id
	var field: Dictionary = info.fields.get(id, info.statics.get(id, {}))
	if field.is_empty():
		if info.local_fields.has(id) or info.local_statics.has(id):
			_error(b.line, b.col, "PGD0097", "`%s` is this machine's own, as its name starts with `_`, and `%s` smooths a field of the match. Remove the underscore, or the `%s`." % [id, mark, mark])
			return
		_error(b.line, b.col, "PGD0097", "`%s` goes above a match field, in the script that declares it, and `%s` isn't one of this script's." % [mark, id])
		return
	if field.has("correction"):
		_error(b.line, b.col, "PGD0097", "Keep only one `#@position` or `#@rotation` above `%s`." % id)
		return
	var types := ["float", "Vector2", "Vector3", "Vector4"] if b.kind == "position" else ["float", "Quaternion"]
	if field.type not in types:
		_error(b.line, b.col, "PGD0097", "Change `%s` to one of %s or remove `%s`." % [id, ", ".join(types), mark])
		return
	field.correction = b.kind.capitalize()


# `#@match_result` above `static var winner` and `static var scores`: the static variables that say what a match came
# to, each a field of the class's singleton with Purr's [MatchResult]
func _mark_result(info: Dictionary, b: Dictionary) -> void:
	if b.args.is_empty() or not b.chain.is_empty() or b.args.any(func(a: Dictionary) -> bool: return a.k != "name"):
		_error(b.line, b.col, "PGD0122", "Write `#@match_result` above each static variable that says what the match came to, like `static var winner := 0`.")
		return
	if not _match_result.is_empty():
		_error(b.line, b.col, "PGD0122", "A match has one result, and %s says it already (line %d). Keep its variables in one script, each with `#@match_result` above it." % [_match_result.file.get_file(), _match_result.line])
		return
	_match_result = {"file": _file, "line": b.line, "names": []}
	for a in b.args:
		var id: String = a.id
		if info.fields.has(id):
			_error(a.line, a.col, "PGD0122", "Every %s has its own `%s`, and a match has one result. Make it static: `static var %s`." % [info.name, id, id])
		elif info.local_statics.has(id):
			_error(a.line, a.col, "PGD0122", "`%s` is this machine's own, and the result is the match's. Remove the underscore: `static var %s`." % [id, id.lstrip("_")])
		elif not info.statics.has(id):
			var owner := declaring(info.name, "statics", id)
			_error(a.line, a.col, "PGD0122", "`%s` is no static variable of this script. %s" % [id,
				"Write `#@match_result` above it in %s's script, which declares it." % owner if owner != "" else "Declare it here: `static var %s := 0`." % id])
		elif info.statics[id].has("result"):
			_error(a.line, a.col, "PGD0122", "`%s` is named twice. Remove one." % id)
		else:
			var held := _not_in_result(_ctx_type(info.statics[id].type, info.name))
			if held != "":
				_error(a.line, a.col, "PGD0122", ("`%s` holds a node (%s), which is gone when the match is over. Keep its `owner_id`, a number or a name instead."
					if held.begins_with("Entity") else "The match's result can't hold the %s in `%s`. Keep players, numbers, text, vectors, and arrays and dictionaries of them.")
					% ([id, held.trim_prefix("Entity:")] if held.begins_with("Entity") else [held, id]))
				continue
			info.statics[id].result = true
			_match_result.names.append([info.name, id, a.line, a.col])


# What of a type a match's result can't hold, "" for one it can: a node, which is the match's own, a scene, a machine,
# and a dictionary by a vector, which JSON has no key for
func _not_in_result(t: String) -> String:
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		return _not_in_result(g[1])
	if g.size() == 3 and g[0] == "Dictionary":
		if g[1] in ["Vector2i", "Vector3i"]:
			return "Dictionary by %s" % g[1]
		var key := _not_in_result(g[1])
		return key if key != "" else _not_in_result(g[2])
	if t.begins_with("Entity") or t in ["PackedScene", "Audience", "VisibilityGroup", "PlayerCamera", "TrackedTransform"]:
		return t
	return ""


# A result nothing sets would be the same in every match
func _check_result_set() -> void:
	for named in _match_result.get("names", []):
		if not statics_set.has("%s.%s" % [named[0], named[1]]):
			_file = _match_result.file
			_error(named[2], named[3], "PGD0122", "No simulated code sets `%s`, so it would be the same in every match. Set it in a function the match runs (`#@simulate`, `#@on(damaged)`), or remove the `#@match_result` above it." % named[1])
	_file = ""


func _validate_bindings(c: Dictionary) -> void:
	if not _classes.has(c.name):
		return
	var info: Dictionary = _classes[c.name]
	for m in c.get("misplaced_bindings", []):
		_error(m.line, m.col, "PGD0097", _misplaced_says(m))
	for f in c.funcs:
		if f.name == "_order":
			_error(f.line, 1, "PGD0098", "Replace `_order()` with `@before(...)` or `@after(...)` above the function it orders: `#@simulate @after(_move)`.")
		if f.get("rpc", false):
			_error(f.get("rpc_line", f.line), f.get("rpc_col", 1), "PGD0096", "Replace `@rpc` above `%s` with `#@command @with_ownership` (its owner sends it) or `#@command @sender` (anyone does, and its first parameter is who)." % f.name)
	_no_input_marks(c)
	var attempted_bound := {}
	for b in c.get("bindings", []):
		var bkind: String = b.kind
		if bkind in ["position", "rotation"]:
			_mark_correction(info, b)
			continue
		if bkind == "match_result":
			_mark_result(info, b)
			continue
		if bkind in ["changed", "changed_local", "changed_verified"]:
			_validate_changed_binding(info, c, b, attempted_bound)
			continue
		if b.args.size() != 2:
			_error(b.line, b.col, "PGD0097", "`Simulated.%s` needs a signal and a function. Write `%s` above the function instead." % [bkind, AS_MARK[bkind]])
			continue
		var fn_expr: Dictionary = b.args[1]
		if fn_expr.k != "name":
			_error(fn_expr.line, fn_expr.col, "PGD0097", "The second argument of `Simulated.%s` must be a function of this script. Write `%s` above that function instead." % [bkind, AS_MARK[bkind]])
			continue
		var fn_name: String = fn_expr.id
		attempted_bound[fn_name] = true
		var found := _find_func_any(c.name, fn_name)
		if found.is_empty():
			_error(fn_expr.line, fn_expr.col, "PGD0097", "%s has no function `%s` to run." % [c.name, fn_name])
			continue
		var resolved := _resolve_binding_signal(info, bkind, b.args[0], b.has("mark"))
		if resolved.is_empty():
			continue
		if bkind != "on" and not b.chain.is_empty():
			_error(b.chain[0].line, b.chain[0].col, "PGD0098", "`.%s(...)` only works on `Simulated.on`, not `Simulated.%s`." % [b.chain[0].name, bkind])
			continue
		if bkind == "on":
			if info.bound_local.has(fn_name):
				_error(b.line, b.col, "PGD0097", "`%s` runs both in the match and on this machine (`@local`). Split it into two functions." % fn_name)
				continue
			var orders := _parse_order_chain(info, resolved, fn_name, b.chain)
			info.bound_sim[fn_name] = true
			info.bindings.append({"kind": resolved.kind, "purr_event": resolved.purr_event, "sig_name": resolved.sig_name,
				"fn": fn_name, "order": orders, "line": b.line, "col": b.col})
		else:
			if info.bound_sim.has(fn_name) or info.cmd_names.has(fn_name):
				_error(b.line, b.col, "PGD0097", "`%s` runs both in the match and on this machine (`@local`). Split it into two functions." % fn_name)
				continue
			info.bound_local[fn_name] = true
			if resolved.kind == "signal":
				var handed: Array = _signals.get(resolved.sig_name, {}).get("params", [])
				nobody.hands(c.name, fn_name, range(handed.size()).map(func(i: int) -> String: return "signal:%s.%d" % [resolved.sig_name, i] if _ctx_type(handed[i].type) == "PlayerID" else ""))
			if b.has("mark"):
				var of: Dictionary = b.args[0]
				var shared: Dictionary = _signals.get(resolved.sig_name, {})
				var its := {"fn": fn_name, "on": shared.get("called", resolved.sig_name), "of": "", "verified": bkind == "verified"}
				if shared.has("called") and resolved.kind == "world_signal":   # each of a .purr file's events
					its.space = shared.space
				elif of.k == "attr" and of.obj.id != "self":
					its.of = of.obj.id
				if resolved.kind in ["agent_event", "agent_safe"]:
					its.merge({"of": "", "agent": true}, true)
				_marked_here(c, its)
	for cmd in c.get("commands", []):
		if cmd.args.size() != 1 or cmd.args[0].k != "name":
			_error(cmd.line, cmd.col, "PGD0097", "`Simulated.command` needs a function of this script. Write `#@command @with_ownership` or `#@command @sender` above that function instead.")
			continue
		var fn_name: String = cmd.args[0].id
		var found := _find_func_any(c.name, fn_name)
		if found.is_empty():
			_error(cmd.args[0].line, cmd.args[0].col, "PGD0097", "%s has no function `%s` to use as a command." % [c.name, fn_name])
			continue
		if info.bound_local.has(fn_name):
			_error(cmd.line, cmd.col, "PGD0097", "`%s` is both a command and a handler of this machine's (`@local`). Split it into two functions." % fn_name)
			continue
		var with_sender := false
		var local_command := false
		var dev := false
		var with_ownership := false
		var secret := false
		var bad := false
		for ch in cmd.chain:
			if ch.name == "with_sender" and ch.args.is_empty():
				with_sender = true
			elif ch.name == "local":
				if not ch.args.is_empty() or not dev or local_command:
					_error(ch.line, ch.col, "PGD0097", "Write `#@command @dev @local` above `%s` for this machine's console." % fn_name)
					bad = true
				local_command = true
			elif ch.name == "dev" and ch.args.is_empty() and not dev:
				dev = true
			elif ch.name == "with_ownership" and ch.args.is_empty():
				with_ownership = true
			elif ch.name == "secret" and ch.args.is_empty() and not secret:
				secret = true
			else:
				_error(ch.line, ch.col, "PGD0097", "Write `#@command @with_ownership` or `#@command @sender` above `%s`, with `@secret` and `@dev` if it needs them, instead of `.%s(...)`." % [fn_name, ch.name])
				bad = true
		if bad:
			continue
		if local_command:
			for param in found.params:
				if param.type not in ["int", "float", "bool", "String", "Vector2", "Vector3", "Vector4", "Vector2i", "Vector3i", "Vector4i"]:
					_error(found.line, 1, "PGD0097", "Give each argument of %s a number, bool, String or vector type." % fn_name)
			if with_sender or with_ownership or secret or info.bound_sim.has(fn_name):
				_error(cmd.line, cmd.col, "PGD0097", "`%s` is `#@command @dev @local`, which this machine's console alone runs. Remove what the match has to do with it: `@sender`, `@with_ownership`, `@secret`, `#@on` or `#@simulate`." % fn_name)
			info.bound_local[fn_name] = true
			if cmd.has("mark"):
				_marked_here(c, {"fn": fn_name, "command": true})
			continue
		if not with_sender and not with_ownership:
			_error(cmd.line, cmd.col, "PGD0097", "Say who may send `%s`: `#@command @with_ownership` for its owner alone, or `#@command @sender` for anyone, whose first parameter is who sent it." % fn_name)
			continue
		if with_sender and (found.params.is_empty() or (found.params[0].type != "" and found.params[0].type != "int")):
			_error(found.line, 1, "PGD0097", "`%s` is `#@command @sender`, so its first parameter must be who sent it: `func %s(sender: int, ...) -> void:`." % [fn_name, fn_name])
			continue
		info.cmd_names[fn_name] = true
		info.bound_sim[fn_name] = true
		info.commands.append({"fn": fn_name, "dev": dev, "secret": secret, "with_sender": with_sender, "with_ownership": with_ownership, "line": cmd.line, "col": cmd.col})
	for vc in c.get("view_calls", []):
		_bind_view_call(c, info, vc, false)
	filters.declare(self, c, info)
	# Refuse callback names nothing runs (`_tick`, `_spawned`, `_player_joined`, `_player_left`, `_on_<signal>`)
	for f in c.funcs:
		if f.name == "_ready" or f.name == "_order" or f.get("rpc", false):
			continue
		if info.bound_sim.has(f.name) or info.bound_local.has(f.name) or attempted_bound.has(f.name) or _is_inherited_bound(info, f.name):
			continue
		if info.view_calls.has(f.name) or info.filters.has(f.name):
			continue
		if f.name == "_tick":
			_error(f.line, 1, "PGD0097", "Nothing runs `_tick`. Write `#@simulate` on the line above it to run it every tick.")
		elif f.name == "_spawned":
			_error(f.line, 1, "PGD0097", "Nothing runs `_spawned`. Write `#@on(spawned)` on the line above it, or `#@on(early_spawned)`.")
		elif f.name in ["_player_joined", "_player_left"]:
			_error(f.line, 1, "PGD0097", "Nothing runs `%s`. Write `#@on(Simulated.%s)` on the line above it." % [f.name, f.name.substr(1)])
		elif f.name.begins_with("_on_"):
			var sig: String = f.name.substr(4)
			if sig in ["body_entered", "body_exited", "joint_broke"] or _signals.has(sig):
				var sig_ref: String = ("%s.%s" % [_signals[sig].world, sig]) if _signals.get(sig, {}).has("world") else sig
				_error(f.line, 1, "PGD0097", "Nothing runs `%s`. Write `#@on(%s)` on the line above it." % [f.name, sig_ref])


## The calls that did before the attributes, each as the attribute it is
const AS_MARK := {"on": "#@on(damaged)", "local": "#@on(damaged) @local", "verified": "#@on(damaged) @local @verified", "changed": "#@on_changed(hp)",
	"changed_local": "#@on_changed(hp) @local", "changed_verified": "#@on_changed(hp) @local @verified", "command": "#@command @with_ownership",
	"position": "#@position", "rotation": "#@rotation", "match_result": "#@match_result", "view_call": "#@view_call", "view_call_verified": "#@view_call @verified"}


# A call of those anywhere but at the top of `_ready`, where the build doesn't read it
static func _misplaced_says(m: Dictionary) -> String:
	return "`Simulated.%s(...)` here is read by nothing. Write `%s` on the line above %s instead." % [m.kind, AS_MARK[m.kind],
		"the field" if m.kind in ["position", "rotation", "match_result"] else "the function"]


# What `#@... @local` has this machine run, by its script's path: godot.json's `here`, which the runner connects
var here := {}


func _marked_here(c: Dictionary, its: Dictionary) -> void:
	if not here.has(c.file):
		here[c.file] = []
	here[c.file].append(its)


# What an input's fields take, above another script's
func _no_input_marks(c: Dictionary) -> void:
	for m in c.field_marks:
		_error(m.line, m.col, "PGD0117", _goes_on_input(m.mark))


static func _watchable(ftype: String) -> bool:
	return not (ftype == "String" or ftype.begins_with("Array") or ftype.begins_with("Dictionary") or ftype.begins_with("Packed") \
			or ftype in ["Geometry.Mesh", "Navigation.NavMesh", "Navigation.Path", "BehaviorTree"] or PurrLowerObstacle.VALUES.has(ftype) or ftype in PARTS_OF_NODE)


func _validate_changed_binding(info: Dictionary, c: Dictionary, b: Dictionary, attempted_bound: Dictionary) -> void:
	var bkind: String = b.kind
	var mark := "#@on_changed"
	if b.args.size() != 2:
		_error(b.line, b.col, "PGD0097", "`Simulated.%s` needs a field's name and a function. Write `%s` above the function instead." % [bkind, AS_MARK[bkind]])
		return
	var field_expr: Dictionary = b.args[0]
	var fn_expr: Dictionary = b.args[1]
	if fn_expr.k != "name":
		_error(fn_expr.line, fn_expr.col, "PGD0097", "The second argument of `Simulated.%s` must be a function of this script. Write `%s` above that function instead." % [bkind, AS_MARK[bkind]])
		return
	var fn_name: String = fn_expr.id
	attempted_bound[fn_name] = true
	var field_name := ""
	if field_expr.k == "str":
		field_name = field_expr.text
	elif field_expr.k == "name":
		if bkind != "changed":
			_error(field_expr.line, field_expr.col, "PGD0097", "`Simulated.%s` takes the field's name in quotes. Write `%s` above `%s` instead." % [bkind, AS_MARK[bkind].replace("hp", field_expr.id), fn_name])
			return
		field_name = field_expr.id
	else:
		_error(field_expr.line, field_expr.col, "PGD0097", "The first argument of `Simulated.%s` must be a match field's name. Write `%s` above `%s` instead." % [bkind, AS_MARK[bkind], fn_name])
		return
	var found := _find_func_any(c.name, fn_name)
	if found.is_empty():
		_error(fn_expr.line, fn_expr.col, "PGD0097", "%s has no function `%s` to run." % [c.name, fn_name])
		return
	var field_info := {}
	var owner_cls := ""
	var is_static := false
	if info.fields.has(field_name):
		field_info = info.fields[field_name]
		owner_cls = info.name
	else:
		var anc := declaring(info.name, "fields", field_name)
		if anc != "":
			field_info = _classes[anc].fields[field_name]
			owner_cls = anc
		else:
			var st_anc := declaring(info.name, "statics", field_name)
			if st_anc != "":
				field_info = _classes[st_anc].statics[field_name]
				owner_cls = st_anc
				is_static = true
	if field_info.is_empty():
		if info.local_fields.has(field_name) or info.local_statics.has(field_name):
			_error(field_expr.line, field_expr.col, "PGD0097", "`%s` can't watch `%s`. Fields starting with `_` are local. Remove the underscore to simulate it." % [mark, field_name])
		else:
			_error(field_expr.line, field_expr.col, "PGD0097", "`%s` can't watch `%s`: %s has no such simulated field." % [mark, field_name, info.name])
		return
	var ftype: String = field_info.type
	if not _watchable(ftype):
		_error(field_expr.line, field_expr.col, "PGD0097", "`%s` cannot watch `%s` (%s). Watch a scalar, vector, rotation or entity reference." % [mark, field_name, ftype])
		return
	found = _without_input(found)
	if found.params.size() > 2:
		_error(found.line, 1, "PGD0097", "`%s` must take no parameters, `(new_value)` or `(old_value, new_value)` for `%s`." % [fn_name, mark])
		return
	var f_ctx := _ctx_type(ftype, owner_cls)
	for p in found.params:
		if p.type != "":
			var p_ctx := _ctx_type(p.type, info.name)
			var ok_match: bool = (p.type == ftype) or (p_ctx != "" and p_ctx == f_ctx)
			if not ok_match and bkind != "changed" and f_ctx.begins_with("Enum:") and p.type == "int":
				ok_match = true
			if not ok_match and f_ctx == "PlayerID" and p.type == "int":
				ok_match = true
			if not ok_match:
				_error(found.line, 1, "PGD0097", "`%s` watches `%s` (`%s`), so `%s` must be `%s`, not `%s`." % [fn_name, field_name, ftype, p.name, ftype, p.type])
				return
	if bkind != "changed" and not b.chain.is_empty():
		_error(b.chain[0].line, b.chain[0].col, "PGD0098", "`.%s(...)` only works on `Simulated.changed`, not `Simulated.%s`." % [b.chain[0].name, bkind])
		return
	var purr_owner := "%sStatics" % owner_cls if is_static else owner_cls
	var purr_event := "Changed<%s.%s>" % [purr_owner, field_name]
	if bkind == "changed":
		if info.bound_local.has(fn_name):
			_error(b.line, b.col, "PGD0097", "`%s` runs both in the match and on this machine (`@local`). Split it into two functions." % fn_name)
			return
		var resolved := {"kind": "changed", "purr_event": purr_event, "sig_name": field_name}
		var orders := _parse_order_chain(info, resolved, fn_name, b.chain)
		info.bound_sim[fn_name] = true
		info.bindings.append({"kind": "changed", "purr_event": purr_event, "sig_name": field_name,
			"field_type": ftype, "field_owner": owner_cls, "is_static": is_static, "fn": fn_name, "order": orders, "line": b.line, "col": b.col})
	else:
		if info.bound_sim.has(fn_name) or info.cmd_names.has(fn_name):
			_error(b.line, b.col, "PGD0097", "`%s` runs both in the match and on this machine (`@local`). Split it into two functions." % fn_name)
			return
		info.bound_local[fn_name] = true
		var watched := "%s:%s.%s" % ["static" if is_static else "field", owner_cls, field_name] if ftype == "PlayerID" else ""
		nobody.hands(c.name, fn_name, [watched, watched])
		var is_ver := bkind == "changed_verified"
		if b.has("mark"):
			_marked_here(c, {"fn": fn_name, "field": field_name, "verified": is_ver})
		var safe := "%s_%s" % [_in_name(purr_owner), field_name]
		var tap_name := "PurrEmbed_Changed_%s_%s%s" % [safe, info.name, "_Verified" if is_ver else ""]
		var filter := "" if is_static else "with %s" % info.name
		_changed_taps[tap_name] = "[Embed] local event(%s%s heard) %s(%s) { }" % [
			"verified " if is_ver else "", purr_event, tap_name, filter]


func _validate_system_bindings(c: Dictionary) -> void:
	if not _systems.has(c.name):
		return
	var sys: Dictionary = _systems[c.name]
	for m in c.get("misplaced_bindings", []):
		_error(m.line, m.col, "PGD0097", _misplaced_says(m))
	if c.get("has_ready", false) and not c.get("ready_static", false):
		_error(c.line, 1, "PGD0098", "Write `_ready` on %s as `static func _ready() -> void:`. It extends SimulatedSystem." % c.name)
	for cmd in c.get("commands", []):
		_error(cmd.line, cmd.col, "PGD0098", "Move this command to a `SimulatedIdentity` or physics body script. %s is a `SimulatedSystem`." % c.name)
	for f in c.funcs:
		if f.name == "_ready":
			continue
		if f.name == "_order":
			_error(f.line, 1, "PGD0098", "Replace `_order()` with `@before(...)` or `@after(...)` above the function it orders: `#@simulate @after(_move)`.")
			continue
		if f.get("rpc", false):
			_error(f.get("rpc_line", f.line), f.get("rpc_col", 1), "PGD0096", "Move `%s` to a node script, with `#@command @with_ownership` or `#@command @sender` above it instead of `@rpc`." % f.name)
			continue
		if not f.get("static", false):
			_error(f.line, 1, "PGD0098", "Make `%s` a `static func`. %s extends SimulatedSystem." % [f.name, c.name])
		elif f.name == "_process":
			_system_view(sys, f, {}, false)
	_no_input_marks(c)
	for vc in c.get("view_calls", []):
		_bind_view_call(c, sys, vc, true)
	var attempted_bound := {}
	for b in c.get("bindings", []):
		var bkind: String = b.kind
		if bkind in ["position", "rotation"]:
			_error(b.line, b.col, "PGD0097", "`#@%s` smooths a node's field, and %s has no node. Declare the field in a node's script." % [bkind, c.name])
			continue
		if bkind == "match_result":
			_error(b.line, b.col, "PGD0122", "%s keeps nothing of the match. Declare the static variable in a node's script, with `#@match_result` above it." % c.name)
			continue
		if bkind not in ["on", "local", "verified", "changed", "changed_local", "changed_verified"]:
			_error(b.line, b.col, "PGD0097", "A SimulatedSystem's functions take `#@simulate`, `#@on(Probe.damaged)`, `#@on_changed(hp)` and `#@should_predict`.")
			continue
		if b.args.size() != 2:
			_error(b.line, b.col, "PGD0097", "`Simulated.%s` needs a %s and a static function. Write `%s` above the function instead." % [bkind, "field's name" if bkind.begins_with("changed") else "signal", AS_MARK[bkind].replace("damaged", "Probe.damaged")])
			continue
		var fn_expr: Dictionary = b.args[1]
		if fn_expr.k != "name":
			_error(fn_expr.line, fn_expr.col, "PGD0097", "The second argument of `Simulated.%s` must be a static function of %s. Write `%s` above that function instead." % [bkind, c.name, AS_MARK[bkind].replace("damaged", "Probe.damaged")])
			continue
		var fn_name: String = fn_expr.id
		attempted_bound[fn_name] = true
		var found := _find_func_any(c.name, fn_name)
		if found.is_empty():
			_error(fn_expr.line, fn_expr.col, "PGD0097", "Declare `static func %s` on %s or choose an existing handler." % [fn_name, c.name])
			continue
		if not found.get("static", false) or found.get("rpc", false):
			continue
		if bkind in ["changed", "changed_local", "changed_verified"]:
			_system_change(sys, b, found)
			continue
		var resolved := _resolve_system_binding_signal(bkind, b.args[0], b.has("mark"))
		if resolved.is_empty() or not _system_signal_params(found, resolved):
			continue
		if bkind != "on":
			if resolved.kind in ["tick", "chunk_event"] or resolved.purr_event == "EarlySpawned":
				_error(b.line, b.col, "PGD0097", "`%s` is the match's alone. Remove `@local`, or write `static func _process(...)` to run every frame on this machine." % resolved.sig_name)
			else:
				_system_view(sys, found, resolved, bkind == "verified")
			continue
		var orders := _parse_order_chain(sys, resolved, fn_name, b.chain)
		sys.bound_sim[fn_name] = true
		sys.bindings.append({"kind": resolved.kind, "purr_event": resolved.purr_event, "sig_name": resolved.sig_name,
			"filter_cls": resolved.get("filter_cls", ""), "fn": fn_name, "order": orders, "line": b.line, "col": b.col})
	filters.declare_static(self, c, sys)
	# Refuse `_on_<signal>` / `_tick` / `_spawned` / `_player_*` statics on SimulatedSystem
	for f in c.funcs:
		if f.name == "_ready" or f.name == "_order" or f.get("rpc", false) or not f.get("static", false) or sys.bound_sim.has(f.name) or attempted_bound.has(f.name) \
				or c.filters.any(func(m: Dictionary) -> bool: return m.name == f.name):
			continue
		if f.name.begins_with("_on_") or f.name in ["_tick", "_spawned", "_player_joined", "_player_left"]:
			_error(f.line, 1, "PGD0097", "Nothing runs `%s`. Write `%s` on the line above it." % [f.name, "#@simulate" if f.name == "_tick" else "#@on(Simulated%s)" % f.name.replace("_player", ".player") if f.name.begins_with("_player") else "#@on(Probe.%s)" % f.name.trim_prefix("_on_").trim_prefix("_")])


# Catch a component in the signal payload before a local call or a generated query can use it.
func _system_signal_params(f: Dictionary, info: Dictionary) -> bool:
	var expected := []
	match info.kind:
		"global_event":
			expected = ["int"]
			if _player_event(f, info.purr_event).size() == 2:
				expected.append("bool")
		"signal", "world_signal":
			# Handlers use the signal's GDScript annotation even when a sender promotes int to PlayerID.
			for arg in _signals[info.sig_name].params:
				expected.append(arg.declared)
		"body_event", "joint_broke":
			expected = ["Node2D" if _classes[info.filter_cls].base in FLAT_BASES else "Node3D"]
			if info.kind == "joint_broke":
				expected.append_array(["Vector3", "Vector3"])
		"agent_event", "agent_safe":
			expected = PurrLowerAgent.carries(info.sig_name).values()
	info.count = expected.size()
	for i in expected.size():
		var want: String = expected[i]
		if i >= f.params.size():
			_error(f.line, 1, "PGD0053", "In `%s`, add a `%s` argument for `%s` before any node or component parameters." % [f.name, want, signal_said(info.sig_name)])
			return false
		var p: Dictionary = f.params[i]
		if p.type in ["", "Variant", want] or want == "":
			continue
		if want in ["Node2D", "Node3D"] and p.type in ["Node", "Object"]:
			continue
		if _classes.has(want) and p.type in NODE_TYPES:
			continue
		_error(p.line, p.col, "PGD0053", "`%s` expects `%s` at argument %d. List signal arguments first, then the node and its components." % [info.sig_name, want, i + 1])
		return false
	return true


# The component parameters identify which field a static changed handler observes.
func _system_change(sys: Dictionary, b: Dictionary, f: Dictionary) -> void:
	var field: Dictionary = b.args[0]
	if field.k != "str":
		_error(field.line, field.col, "PGD0097", "`Simulated.%s` takes the field's name in quotes. Write `%s` above the function instead." % [b.kind, AS_MARK[b.kind]])
		return
	var sources := {}
	var count := 0
	var components := false
	for p in f.params:
		if _classes.has(p.type):
			components = true
			for table in ["fields", "statics"]:
				var owner := declaring(p.type, table, field.text)
				if owner != "":
					var key := owner + ("Statics" if table == "statics" else "")
					sources[key] = {"type": _classes[owner][table][field.text].type, "owner": owner, "global": table == "statics"}
		elif SYSTEM_BODY_BASES.has(p.type) or p.type in PARTS_OF_NODE:
			components = true
		elif components or count == 2:
			_error(p.line, p.col, "PGD0097", "Put at most two changed values before the component parameters.")
			return
		else:
			count += 1
	if sources.size() != 1:
		_error(field.line, field.col, "PGD0097", "Pass exactly one component that declares `%s` to `%s`." % [field.text, f.name])
		return
	var source: Dictionary = sources.values()[0]
	var t := _ctx_type(source.type, source.owner)
	if not _watchable(source.type):
		_error(field.line, field.col, "PGD0097", "Cannot watch `%s` (%s). Watch a scalar, vector, rotation or entity reference." % [field.text, source.type])
		return
	for p in f.params.slice(0, count):
		if p.type != "" and p.type != source.type and _ctx_type(p.type, source.owner) != t and not (t == "PlayerID" and p.type == "int"):
			_error(p.line, p.col, "PGD0097", "Use `%s` for `%s` to match `%s`." % [source.type, p.name, field.text])
			return
	var event := "Changed<%s.%s>" % [sources.keys()[0], field.text]
	var resolved := {"kind": "changed", "purr_event": event, "sig_name": event, "count": count,
		"field_type": t, "world": source.global, "fn": f.name, "line": b.line, "col": b.col}
	if b.kind == "changed":
		resolved.order = _parse_order_chain(sys, resolved, f.name, b.chain)
		sys.bound_sim[f.name] = true
		sys.bindings.append(resolved)
	else:
		var verified: bool = b.kind == "changed_verified"
		_system_view(sys, f, resolved, verified)
		var tap := "PurrEmbed_Changed_%s_%s_%s%s" % [_in_name(sources.keys()[0]), field.text, sys.name, "_Verified" if verified else ""]
		_changed_taps[tap] = "[Embed] local event(%s%s heard) %s(%s) { }" % [
			"verified " if verified else "", event, tap, "" if source.global else "with " + source.owner]


# Static local methods are Godot code. Bind the signal payload first, then the matching nodes.
func _system_view(sys: Dictionary, f: Dictionary, signal_info: Dictionary, verified: bool) -> void:
	var kind: String = signal_info.get("kind", "frame")
	var start: int = signal_info.get("count", 0)
	var delta: bool = kind == "frame" and not f.params.is_empty() and f.params[0].type == "float"
	if delta:
		start = 1
	var types := []
	var names := {}
	for p in f.params.slice(start):
		if not _classes.has(p.type) and not SYSTEM_BODY_BASES.has(p.type) and not p.type in PARTS_OF_NODE:
			_error(p.line, p.col, "PGD0098", "Use a simulated node, body, PurrAnimator or PurrNavigationAgent3D for `%s`." % p.name)
			return
		var type: String = SYSTEM_BODY_BASES.get(p.type, p.type)
		if type in types:
			_error(p.line, p.col, "PGD0098", "Remove the second `%s` parameter from `%s`." % [type, f.name])
			return
		types.append(type)
		names[p.name] = type
	if types.is_empty() and kind == "frame":
		_error(f.line, 1, "PGD0098", "Add a simulated component parameter to select entities for `_process`.")
		return
	var tokens: Array = f.get("view_tokens", [])
	for i in range(tokens.size() - 3):
		var tok: Dictionary = tokens[i]
		if not names.has(tok.text) or tokens[i + 1].text != ".":
			continue
		var field: String = tokens[i + 2].text
		var op: String = tokens[i + 3].text
		if field.begins_with("_"):
			continue
		var state := field in ["position", "global_position", "rotation", "global_rotation", "linear_velocity", "angular_velocity", "velocity", "quaternion", "scale", "owner_id"] or PurrLowerBelt.FIELDS.has(field)
		if _classes.has(names[tok.text]):
			state = state or declaring(names[tok.text], "fields", field) != ""
		if (state and op in _ctx_script._VIEW_ASSIGN_OPS) or (op == "(" and (field.begins_with("apply_") or field in ["move_and_slide", "give_ownership", "remove_ownership"])):
			_error(tok.line, tok.col, "PGD0099", "Change `%s.%s` in a simulated handler. Views can only read match state." % [tok.text, field])
			return
	system_views.append({"path": sys.file, "fn": f.name, "types": types, "delta": delta,
		"signal": signal_info.get("sig_name", ""), "filter": signal_info.get("filter_cls", ""),
		"world": signal_info.get("world", kind in ["world_signal", "global_event"]), "verified": verified, "count": start})
	if _signals.get(signal_info.get("sig_name", ""), {}).has("called"):   # a .purr file's event, whose signals its namespace has
		system_views.back().space = _signals[signal_info.sig_name].space


# A selector describes the signal on one script. Never run it or construct a node.
func _system_selector(bkind: String, expr: Dictionary) -> Dictionary:
	if expr.params.size() != 1:
		_error(expr.line, expr.col, "PGD0097", "Write `#@on(Probe.damaged)` above the function instead of this selector.")
		return {}
	var p: Dictionary = expr.params[0]
	if not _classes.has(p.type):
		_error(p.line, p.col, "PGD0097", "Give `%s` a simulated script's type, or write `#@on(Probe.damaged)` above the function instead." % p.name)
		return {}
	var body: Array = expr.toks
	if (expr.ret not in ["", "Signal"] or body.size() != 4 or body[0].text != "return"
			or body[1].k != "ident" or body[1].text != p.name or body[2].text != "." or body[3].k != "ident"):
		_error(expr.line, expr.col, "PGD0097", "Write `#@on(%s.damaged)` above the function instead of this selector, which returns no signal of `%s`." % [p.type, p.name])
		return {}
	return _signal_of(bkind, p.type, {"k": "name", "id": body[3].text, "line": body[3].line, "col": body[3].col})


# A signal of a class's nodes: `#@on(Probe.poked)`
func _signal_of(bkind: String, cls: String, its: Dictionary) -> Dictionary:
	if its.id == "tick":
		_error(its.line, its.col, "PGD0097", "A static function that runs every tick is `#@simulate`. Write that above it.")
		return {}
	if _classes[cls].base == "SimulatedComponent" and declaring(cls, "signals", its.id) == "":
		_error(its.line, its.col, "PGD0123" if shared_without.has("%s.%s" % [cls, its.id]) else "PGD0097", shared_without.get("%s.%s" % [cls, its.id],
			"%s declares no signal `%s`. Name one it declares, or the class of the node it's on." % [cls, its.id]))
		return {}
	var resolved := _resolve_binding_signal(_classes[cls], bkind, its, true)
	if not resolved.is_empty():
		resolved.filter_cls = cls
	return resolved


func _resolve_system_binding_signal(bkind: String, sig_expr: Dictionary, marked: bool) -> Dictionary:
	if sig_expr.k == "lambda":
		return _system_selector(bkind, sig_expr)
	if sig_expr.k == "name" and sig_expr.id == "tick":
		_error(sig_expr.line, sig_expr.col, "PGD0097", "A static function that runs every tick is `#@simulate`. Write that above it.")
		return {}
	var of_agent := PurrLowerAgent.signal_of(self, {}, sig_expr, bkind)
	if not of_agent.is_empty():
		return of_agent if of_agent.kind != "" else {}
	var of_all := _shared_of_all(sig_expr)
	if not of_all.is_empty():
		return of_all if of_all.kind != "" else {}
	var of_component := dotted(sig_expr.obj) if sig_expr.k == "attr" else ""
	if marked and of_component.contains(".") and _classes.has(of_component):   # `Duel.Player.hit`
		return _signal_of(bkind, of_component, {"k": "name", "id": sig_expr.name, "line": sig_expr.line, "col": sig_expr.col})
	if sig_expr.k == "attr" and sig_expr.obj.k == "name":
		var obj_id: String = sig_expr.obj.id
		var sig_name: String = sig_expr.name
		if obj_id == "Simulated":
			if sig_name == "tick":
				return {"kind": "tick", "purr_event": "", "sig_name": "tick", "filter_cls": ""}
			if sig_name in ["player_joined", "player_left"]:
				return {"kind": "global_event", "purr_event": "PlayerJoined" if sig_name == "player_joined" else "PlayerLeft", "sig_name": sig_name, "filter_cls": ""}
			_error(sig_expr.line, sig_expr.col, "PGD0097", "There is no signal `Simulated.%s`. Use `Simulated.player_joined` or `Simulated.player_left`." % sig_name)
			return {}
		if obj_id == "Chunks" and sig_name in ["loading", "unloading"]:
			uses_chunks = true
			return {"kind": "chunk_event", "purr_event": "Chunks.Loading" if sig_name == "loading" else "Chunks.Unloading", "sig_name": sig_name, "filter_cls": ""}
		if _autoloads.has(obj_id):
			if _signals.get(sig_name, {}).get("world", "") == obj_id:
				return {"kind": "world_signal", "purr_event": "Godot.Signals." + sig_name, "sig_name": sig_name, "filter_cls": ""}
			_error(sig_expr.line, sig_expr.col, "PGD0083", "`%s.%s` isn't a signal of %s. Declare `signal %s(...)` in %s." % [obj_id, sig_name, obj_id, sig_name, obj_id])
			return {}
		if _classes.has(obj_id):
			if marked:
				return _signal_of(bkind, obj_id, {"k": "name", "id": sig_name, "line": sig_expr.line, "col": sig_expr.col})
			_error(sig_expr.line, sig_expr.col, "PGD0097", "`Simulated.%s` can't name a signal by its class. Write `%s` above the function instead." % [bkind, AS_MARK[bkind].replace("damaged", "%s.%s" % [obj_id, sig_name])])
			return {}
	if sig_expr.k == "name":
		var owners := _classes.keys().filter(func(cls: String) -> bool: return declaring(cls, "signals", sig_expr.id) == cls)
		_error(sig_expr.line, sig_expr.col, "PGD0097", "A SimulatedSystem has no node, so a signal comes with its class: `#@on(%s.%s)`." % [owners[0] if not owners.is_empty() else "Probe", sig_expr.id])
		return {}
	_error(sig_expr.line, sig_expr.col, "PGD0097", "Name a signal by its class, `#@on(Probe.damaged)`, or one of the whole match, `#@on(Simulated.player_joined)`.")
	return {}


# The names of `Duel.Player.hit`, "" for what isn't names alone
static func dotted(e: Dictionary) -> String:
	if e.k == "name":
		return e.id
	var of := dotted(e.obj) if e.k == "attr" else ""
	return of + "." + e.name if of != "" else ""


# `Duel.hit`: each of a .purr file's events in the match, {} for another signal's name, and no `kind` for one it can't have,
# which is said
func _shared_of_all(sig_expr: Dictionary) -> Dictionary:
	var said := dotted(sig_expr)
	var event := shared_world_signal(said)
	if event == "" and shared_without.has(said):
		_error(sig_expr.line, sig_expr.col, "PGD0123", shared_without[said])
		return {"kind": ""}
	return {"kind": "world_signal", "purr_event": event, "sig_name": event, "filter_cls": ""} if event != "" else {}


func _resolve_binding_signal(info: Dictionary, bkind: String, sig_expr: Dictionary, selector := false) -> Dictionary:
	# Bare signal name or `self.<signal>`
	var sig_name := ""
	if sig_expr.k == "name":
		sig_name = sig_expr.id
	elif sig_expr.k == "attr" and sig_expr.obj.k == "name" and sig_expr.obj.id == "self":
		sig_name = sig_expr.name
	if sig_name != "":
		match sig_name:
			"tick":
				if bkind != "on":
					_error(sig_expr.line, sig_expr.col, "PGD0097", "`tick` is the match's alone. Write `_process` to run code every frame on this machine.")
					return {}
				return {"kind": "tick", "purr_event": "", "sig_name": "tick"}
			"early_spawned":
				if bkind != "on":
					_error(sig_expr.line, sig_expr.col, "PGD0097", "`early_spawned` runs only in the match. On this machine, use `spawned`: `#@on(spawned) @local`.")
					return {}
				return {"kind": "entity_event", "purr_event": "EarlySpawned", "sig_name": "early_spawned"}
			"spawned":
				return {"kind": "entity_event", "purr_event": "Spawned", "sig_name": "spawned"}
			"destroyed":
				return {"kind": "entity_event", "purr_event": "Destroyed", "sig_name": "destroyed"}
			"shown", "hidden":
				if bkind == "on":
					_error(sig_expr.line, sig_expr.col, "PGD0097", "`%s` is what this machine shows, and the match doesn't hear it. Write `#@on(%s) @local`." % [sig_name, sig_name])
					return {}
				return {"kind": "local_only", "purr_event": "", "sig_name": sig_name}
			"body_entered", "body_exited":
				if (selector or bkind == "on") and BASES[info.base] == "":
					_error(sig_expr.line, sig_expr.col, "PGD0052", "`%s` needs a physics body. Make %s extend a simulated body or area." % [sig_name, info.name])
					return {}
				return {"kind": "body_event", "purr_event": box() + (".Touched" if sig_name == "body_entered" else ".Parted"), "sig_name": sig_name}
			"joint_broke":
				if (selector or bkind == "on") and (BASES[info.base] == "" or info.base in FLAT_BASES):
					_error(sig_expr.line, sig_expr.col, "PGD0052", "`joint_broke` needs a 3D physics body. Extend SimulatedRigidBody3D, SimulatedVehicleBody3D or SimulatedAnimatableBody3D.")
					return {}
				return {"kind": "joint_broke", "purr_event": "Box3D.JointBroke", "sig_name": sig_name}
		var shared := shared_signal(info.name, sig_name)
		if shared != "":
			return {"kind": "signal", "purr_event": shared, "sig_name": shared}
		if declaring(info.name, "signals", sig_name) != "" or (not selector and _signals.has(sig_name) and not _signals[sig_name].has("world")):
			return {"kind": "signal", "purr_event": "Godot.Signals." + sig_name, "sig_name": sig_name}
		for cls: String in shared_components:
			shared = shared_signal(cls, sig_name)
			if shared != "":
				var each := "`#@on(%s)`, or " % signal_said(shared) if _signals[shared].space != "" else ""
				_error(sig_expr.line, sig_expr.col, "PGD0097", "`%s` is a signal of %s, which %s isn't. Hear each of the match with %sa component's own in a static function of a script that extends SimulatedSystem: `#@on(%s.%s)`." % [sig_name, cls, info.name, each, cls, sig_name])
				return {}
		_error(sig_expr.line, sig_expr.col, "PGD0097", "Unknown signal `%s` on %s. Declare `signal %s(...)` or choose an existing signal." % [sig_name, info.name, sig_name])
		return {}
	# `agent.target_reached`, of the PurrNavigationAgent3D in a field
	var of_agent := PurrLowerAgent.signal_of(self, info, sig_expr, bkind)
	if not of_agent.is_empty():
		return of_agent if of_agent.kind != "" else {}
	var of_all := _shared_of_all(sig_expr)
	if not of_all.is_empty():
		return of_all if of_all.kind != "" else {}
	# `Simulated.tick` / `Simulated.player_joined` / `Simulated.player_left`
	if sig_expr.k == "attr" and sig_expr.obj.k == "name" and sig_expr.obj.id == "Simulated":
		if sig_expr.name == "tick":
			if bkind != "on":
				_error(sig_expr.line, sig_expr.col, "PGD0097", "`Simulated.tick` is the match's alone. Write `_process` to run code every frame on this machine.")
				return {}
			return {"kind": "tick", "purr_event": "", "sig_name": "tick"}
		if sig_expr.name in ["player_joined", "player_left"]:
			return {"kind": "global_event", "purr_event": "PlayerJoined" if sig_expr.name == "player_joined" else "PlayerLeft", "sig_name": sig_expr.name}
	# `Chunks.loading` / `Chunks.unloading`
	if sig_expr.k == "attr" and sig_expr.obj.k == "name" and sig_expr.obj.id == "Chunks" and sig_expr.name in ["loading", "unloading"]:
		uses_chunks = true
		return {"kind": "chunk_event", "purr_event": "Chunks.Loading" if sig_expr.name == "loading" else "Chunks.Unloading", "sig_name": sig_expr.name}
	# `<Autoload>.<signal>`
	if sig_expr.k == "attr" and sig_expr.obj.k == "name" and _autoloads.has(sig_expr.obj.id):
		var wsig: String = sig_expr.name
		if _signals.get(wsig, {}).get("world", "") == sig_expr.obj.id:
			return {"kind": "world_signal", "purr_event": "Godot.Signals." + wsig, "sig_name": wsig}
		_error(sig_expr.line, sig_expr.col, "PGD0083", "`%s.%s` isn't a signal of %s. Declare `signal %s(...)` in %s." % [sig_expr.obj.id, wsig, sig_expr.obj.id, wsig, sig_expr.obj.id])
		return {}
	_error(sig_expr.line, sig_expr.col, "PGD0097", "Name a signal of this node (`#@on(damaged)`), of the whole match (`#@on(Simulated.player_joined)`) or of an events autoload (`#@on(Events.round_over)`).")
	return {}


func _parse_order_chain(info: Dictionary, resolved: Dictionary, fn_name: String, chain: Array) -> Array:
	var out := []
	var saw_before_tick := false
	var saw_after_tick := false
	for ch in chain:
		if not ch.name in ["after", "before"]:
			_error(ch.line, ch.col, "PGD0098", "`Simulated.on(...)` takes no `.%s(...)`. Write `#@simulate @after(_move)` or `@before(_move)` above the function instead." % ch.name)
			continue
		if ch.args.size() != 1:
			_error(ch.line, ch.col, "PGD0098", "`@%s(...)` needs one function of this script, simulated class, `Stages.TICK`, `Stages.ANIMATION` or `Stages.PHYSICS`." % ch.name)
			continue
		var arg: Dictionary = ch.args[0]
		if arg.k == "attr" and arg.obj.k == "name" and arg.obj.id == "Stages" and arg.name in ["TICK", "ANIMATION", "PHYSICS"]:
			if resolved.kind != "tick":
				_error(arg.line, arg.col, "PGD0098", "`@%s(Stages.%s)` only orders `tick` handlers, not `%s`." % [ch.name, arg.name, resolved.sig_name])
				continue
			if arg.name == "TICK":
				if ch.name == "before":
					saw_before_tick = true
				else:
					saw_after_tick = true
				if saw_before_tick and saw_after_tick:
					_error(arg.line, arg.col, "PGD0098", "`%s` can't run both before and after `Stages.TICK`. Remove one." % fn_name)
					continue
			out.append({"dir": ch.name, "kind": "stage", "target": arg.name, "line": ch.line, "col": ch.col})
		elif arg.k == "name":
			var target: String = arg.id
			if target == info.name:
				_error(arg.line, arg.col, "PGD0098", "`@%s(%s)` orders `%s` against itself. Choose a different handler." % [ch.name, target, fn_name])
				continue
			if target == fn_name:
				_error(arg.line, arg.col, "PGD0098", "`%s` can't run %s itself. Choose a different handler." % [fn_name, ch.name])
				continue
			if _classes.has(target) or _systems.has(target):
				out.append({"dir": ch.name, "kind": "class", "target": target, "line": ch.line, "col": ch.col})
			elif not _find_func_any(info.name, target).is_empty():
				out.append({"dir": ch.name, "kind": "func", "target": target, "line": ch.line, "col": ch.col})
			else:
				_error(arg.line, arg.col, "PGD0098", "`@%s(%s)` can't find `%s`. Use a function of %s or a simulated class." % [ch.name, target, target, info.name])
		else:
			_error(arg.line, arg.col, "PGD0098", "`@%s(...)` needs a function of this script, a simulated class, `Stages.TICK`, `Stages.ANIMATION` or `Stages.PHYSICS`." % ch.name)
	return out


# Propagate what an ancestor has the match run to child classes that override (or copy) the bound function
func _inherit_bindings(ordered: Array) -> void:
	for c in ordered:
		if not _classes.has(c.name) or _classes[c.name].chain.size() < 2:
			continue
		var info: Dictionary = _classes[c.name]
		var chain: Array = info.chain
		var own_funcs := {}
		for f in c.funcs:
			if f.read:
				own_funcs[f.name] = true
		for k in info.copies:
			own_funcs[k] = true
		for i in chain.size() - 1:
			var anc: Dictionary = _classes[chain[i]]
			for b in anc.bindings:
				if not own_funcs.has(b.fn):
					continue
				var again: Array = info.bindings.filter(func(eb): return eb.fn == b.fn and eb.sig_name == b.sig_name)
				if not again.is_empty():
					if again[0].order.is_empty():   # marked again: it runs where the one it replaces would
						again[0].order = b.order.duplicate(true)
					continue
				info.bindings.append(b.duplicate(true))
				info.bound_sim[b.fn] = true


# Assign unique Purr system/handler names and index tick/event handlers so `@after`/`@before` resolve in any file order
func _index_order_targets(ordered: Array, system_scripts: Array = []) -> void:
	_entries.clear()
	_entry_names.clear()
	var before := 0
	var owners: Array = []
	for c in ordered:
		if _classes.has(c.name):
			owners.append(_classes[c.name])
	for c in system_scripts:
		if _systems.has(c.name):
			owners.append(_systems[c.name])
	for info in owners:
		var seen := {}
		for b in info.bindings:
			var base_name := "%s_%s" % [info.name, b.fn]
			var count: int = seen.get(base_name, 0)
			seen[base_name] = count + 1
			b["sys_name"] = base_name if count == 0 else "%s_%d" % [base_name, count]
			var on := _entry_of(b)
			_entries.get_or_add(on + b.fn, {}).get_or_add(info.name, []).append([before, b.sys_name])
			_entry_names.get_or_add(on + info.name, []).append(b.fn)
			before += 1

	# A child can run a copied handler, an override or the nearest ancestor's system
	for info in owners:
		for b in info.bindings:
			for o in b.order:
				if o.kind != "func":
					continue
				o.owner = _order_owner(info, _entries.get(_entry_of(b) + o.target, {}))


# What the handlers that a binding's order can name are kept by: those of its event, or the ticks
static func _entry_of(binding: Dictionary) -> String:
	return ":" if binding.kind in ["tick", "agent_safe"] else binding.purr_event + ":"


func _order_owner(info: Dictionary, entries: Dictionary) -> String:
	var chain: Array = info.get("chain", [info.name])
	for i in range(chain.size() - 1, -1, -1):
		if entries.has(chain[i]):
			return chain[i]
	return info.name


# The handlers `fns` of a class and of those that extend it, in the order they were declared
func _entries_under(on: String, cls: String, fns: Array) -> Array:
	var out := []
	for fn: String in fns:
		var its: Dictionary = _entries.get(on + fn, {})
		var below := under(cls)
		for one: String in ([cls] + below).filter(func(c: String) -> bool: return its.has(c)) if below.size() < its.size() else its.keys().filter(func(c: String) -> bool: return _is_under(c, cls)):
			out.append_array(its[one])
	out.sort()
	return out.map(func(e: Array) -> String: return e[1])


func _signal_events() -> void:
	if _signals.size() == shared_events.size():   # (the .purr files' are the match's already)
		return
	_emit("\n// The scripts' signals: a signal emitted on a node is an event the match sends to its entity, an events autoload's\n// to the whole match\nnamespace Godot.Signals\n{", "", 0)
	for name in _signals:
		var s: Dictionary = _signals[name]
		if s.has("called"):
			continue
		var fields := PackedStringArray()
		for p in s.params:
			fields.append("%s %s;" % [p.purr, word(p.name)])
		_emit("    event %s { %s }" % [word(name), " ".join(fields)], s.file, s.line)
	_emit("}", "", 0)


# A signal whose name starts with `_` is this machine's where no simulated code emits it or is run by it: the match has no
# event of it
func _drop_shown_signals() -> void:
	for name: String in _signals.keys():
		if not name.begins_with("_"):
			continue
		var used := RegEx.create_from_string("Godot\\.Signals\\.%s\\b" % name)
		var declared := -1
		var kept := false
		for i in _out.size():
			if _out[i].begins_with("    event %s {" % name):
				declared = i
			elif used.search(_out[i]) != null:
				kept = true
				break
		if kept or declared < 0:
			continue
		_signals.erase(name)
		_out.remove_at(declared)
		_from.remove_at(declared)


# A class's functions, constants and enums are `<Class>_<name>` in Purr, so two classes can make one name of two:
# `Foo_bar`'s `x` and `Foo`'s `bar_x`
func _check_joined_names(classes: Array) -> void:
	var made := {}
	for c in classes:
		made[c.name] = [c.name, ""]
	for c in classes:
		var enums: Array = c.get("enums", []).values() if c.get("enums", []) is Dictionary else c.get("enums", [])
		for own in c.funcs + c.consts + enums:
			if own.get("name", "") == "":
				continue
			var name := "%s_%s" % [c.name, own.name]
			if made.has(name) and made[name][0] != c.name:
				_file = c.file
				_error(own.get("line", 1), own.get("col", 1), "PGD0137", "`%s` of `%s` and %s are both `%s` in the match. Rename one of them." % [
					own.name, c.name, "`%s` of `%s`" % [made[name][1], made[name][0]] if made[name][1] != "" else "the class `%s`" % made[name][0], name])
			else:
				made[name] = [c.name, own.name]



# These names cross the scene and event boundary unchanged. Diagnose them at the declaration.
func check_name(at: Dictionary) -> void:
	if at.name in ["Godot", "Math", "Debug", "Random"] and at.get("k", "") != "func":
		_error(at.line, at.col, "PGD0102", "`%s` is a name the match's own code uses. Rename it, for example to `my_%s`." % [at.name, at.name.to_lower()])
	if (at.name.begins_with("purr_") and not at.has("part")) or (at.name.begins_with(PurrGDParser.SHAPE_FIELD) and not at.has("shapes")) \
			or (at.name.begins_with(PurrGDParser.RAY_FIELD) and not at.has("rays")) or (at.name.begins_with(PurrGDParser.NAV_FIELD) and not at.has("navs")) \
			or (at.name.begins_with(PurrLowerNode.FIELD) and not at.has("made")):
		_error(at.line, at.col, "PGD0102", "`%s` is reserved in simulated code. Rename it, for example to `my_%s`." % [at.name, at.name])


# ---- Names that are Purr's words ----
# `system`, `parallel`, `fail`: such a name is `@system` where Purr declares it or has it alone, and as it is after a
# `.`. A function's parameters and locals are renamed so in its tree, as it's parsed; the others where they're written.

const PurrWords := preload("purr_words.gd")


## `name` as Purr has it where it's declared, or alone
static func word(name: String) -> String:
	return "@" + name if PurrWords.WORDS.has(name) else name


static var _words_named: RegEx   # Purr's words that a GDScript name can be
static var _words_marked: RegEx


static func _word_marks() -> RegEx:
	if _words_marked == null:
		var words := PackedStringArray(PurrWords.WORDS.keys().filter(func(w): return not w in PurrGDParser.KEYWORDS))
		_words_named = RegEx.create_from_string("\\b(?:%s)\\b" % "|".join(words))
		_words_marked = RegEx.create_from_string("@(?=(?:%s)\\b)" % "|".join(words))
	return _words_marked


static func _unmarked(said: String) -> String:
	return _word_marks().sub(said, "", true).replace(PART, "")


# ---- Names that are a part's ----
# What a function of the match is handed has a name of its own in the Purr: `body`, `time`, `enemy` for an Enemy's fields
# (_params). A parameter or a local a script calls that is `purr_of_body` in its tree, which no script can write
# (check_name). Where it's written it is `body` again, and `my_body` in a function that is handed a `body` (_emit_body). The
# same of a name the lowering gives something within a line: `world.Edit<Enemy>(other, edited) { ... }`.

const PART := "purr_of_"
const PARTS := ["body", "character", "vehicle", "layers", "filter", "transform", "time", "timeScale", "devices", "world", "physics",
	"viewTime", "chunksStreaming", "anim", "pathAgent", "keptAngles", "me", "sender", "playerInput", "sceneLoads", "edited", "v", "given0", "given1", "given2"]
var _part_names := {}   # the names of the classes' fields, _comp_name
static var _part_declared: RegEx
static var _part_handed: RegEx
static var _part_given: RegEx


func _is_part(name: String) -> bool:
	return name in PARTS or _part_names.has(name) or name.begins_with("every") or name.ends_with("Statics")


## A function's own `name` as its tree has it
func local_name(name: String) -> String:
	return PART + name if _is_part(name) else word(name)


# Whether a script may declare a parameter or a local of a part's name: what comes after `var`, `for`, `(`, a comma or alone
func _declares_part(source: String) -> bool:
	if _part_declared == null:
		_part_declared = RegEx.create_from_string("(?m)\\b(?:var|for)\\s+(\\w+)|(?:^|[(,])[ \\t]*(\\w+)\\s*(?=[:,)=])")
	return _part_declared.search_all(source).any(func(m: RegExMatch) -> bool: return _is_part(m.get_string(1) + m.get_string(2)))


# A function's text with its own names apart from those of what it's handed, which `head` ends with, and of the lowering's own
static func _told_apart(head: String, texts: Array) -> Array:
	if not texts.any(func(text: String) -> bool: return text.contains(PART)):
		return texts
	if _part_handed == null:
		_part_handed = RegEx.create_from_string("query \\([^)]*\\)| (\\w+)(?=[,)])")
		_part_given = RegEx.create_from_string(", (edited)\\)|\\bfloat2 (v) = |\\bvar (given\\d) = ")
	var others := {}
	for m in _part_handed.search_all(head):
		others[m.get_string(1)] = true
	for text: String in texts:
		for m in _part_given.search_all(text):
			others[m.get_string(1) + m.get_string(2) + m.get_string(3)] = true
	for name: String in others:
		if name == "" or not texts.any(func(text: String) -> bool: return text.contains(PART + name)):
			continue
		var own := "my_" + name
		while texts.any(func(text: String) -> bool: return text.contains(own)):
			own += "_"
		var named := RegEx.create_from_string("\\b%s\\b" % (PART + name))
		texts = texts.map(func(text: String) -> String: return named.sub(text, own, true))
	return texts


func _escape_locals(c: Dictionary, source: String) -> void:
	_word_marks()
	if _words_named.search(source) == null and not _declares_part(source):
		return
	for f in c.funcs:
		if not f.read:
			continue
		var held := {}
		for p in f.params:
			_escape_name(p, held)
		_escape_suite(f.body, held)


# A declaration's name, and that it's one from here on
func _escape_name(at: Dictionary, held: Dictionary) -> void:
	held.erase(at.name)
	var own := local_name(at.name)
	if own != at.name:
		held[at.name] = own
		at.name = own
		at["part"] = true


func _escape_suite(body: Array, outer: Dictionary) -> void:
	var held := outer.duplicate()
	for s: Dictionary in body:
		match s.k:
			"var":
				_escape_words(s.value, held)
				_escape_name(s, held)
			"for":
				_escape_words(s.iter, held)
				var inside := held.duplicate()
				_escape_name(s, inside)
				_escape_suite(s.body, inside)
			"while":
				_escape_words(s.cond, held)
				_escape_suite(s.body, held)
			"if":
				for b in s.branches:
					_escape_words(b[0], held)
					_escape_suite(b[1], held)
				if s.else_body != null:
					_escape_suite(s.else_body, held)
			"match":
				_escape_words(s.subject, held)
				for b in s.branches:
					var inside := held.duplicate()
					_escape_words(b.patterns, inside)
					_escape_words(b.guard, inside)
					_escape_suite(b.body, inside)
			_:
				_escape_words(s, held)


# The names in an expression that are the function's own. What a lambda of a view holds is its text, which stays, and the
# words of it, which are marked as the names are
func _escape_words(e: Variant, held: Dictionary) -> void:
	if e is Array:
		for part in e:
			_escape_words(part, held)
		return
	if not e is Dictionary:
		return
	match e.get("k", ""):
		"name":
			if held.has(e.id):
				e.id = held[e.id]
		"bind":
			_escape_name(e, held)
		"lambda":
			var inside := held.duplicate()
			for p in e.params:
				if e.has("value"):
					_escape_name(p, inside)
				else:
					inside.erase(p.name)
			_escape_words(e.get("value"), inside)
			if not inside.is_empty():
				e.toks = _escaped_toks(e.toks, inside)
		"call":
			if e.callee.k != "name":   # a function's own name isn't a local's
				_escape_words(e.callee, held)
			_escape_words(e.args, held)
		_:
			for part in e.values():
				if part is Dictionary or part is Array:
					_escape_words(part, held)


static func _escaped_toks(toks: Array, held: Dictionary) -> Array:
	var own := {}
	for i in range(1, toks.size()):
		if toks[i - 1].text in ["var", "for"]:
			own[toks[i].text] = true
	var out := toks.duplicate()
	for i in toks.size():
		var t: Dictionary = toks[i]
		if t.k == "ident" and held.has(t.text) and not own.has(t.text) and not (i > 0 and toks[i - 1].text == ".") \
				and not (i + 1 < toks.size() and toks[i + 1].text == "("):
			out[i] = t.merged({"text": held[t.text]}, true)
	return out


# What a first value makes one of, as the script writes it: `Modules.Cooldown` of `Modules.Cooldown.new()`, or ""
static func _written_new(e: Dictionary) -> String:
	if e.k != "call" or e.callee.k != "attr" or e.callee.name != "new":
		return ""
	var of: Dictionary = e.callee.obj
	if of.k == "attr" and of.obj.k == "name":
		return "%s.%s" % [of.obj.id, of.name]
	return of.id if of.k == "name" else ""


# Whether a field's numbers are scenes' (scene_of): a PackedScene's, an Array's of them, and a Dictionary's keys that are, or
# its values where no key is a whole number of its own
static func _numbers_scenes(t: String) -> bool:
	var g := parse_generic(t)
	return t == "PackedScene" or (g.size() == 2 and g[1] == "PackedScene") \
		or (g.size() == 3 and (g[1] == "PackedScene" or (g[2] == "PackedScene" and g[1] != "int")))


func _field_decl_line(c: Dictionary, f: Dictionary, is_static: bool) -> String:
	check_name(f)
	var t := _purr_type(f.type)
	if PurrLowerShape.SHAPES.has(f.type.trim_prefix("Array[").trim_suffix("]")) and (not f.has("shapes") or f.type.begins_with("Array[")):
		_error(f.line, f.col, "PGD0121", "`%s` holds no node's Shape. The match resizes the one a collision shape has: `@onready var %s: %s = $CollisionShape%s.shape`." % [f.name, f.name, f.type.trim_prefix("Array[").trim_suffix("]"), "2D" if flat else "3D"])
		return ""
	if t == "":
		if f.type == "":
			if f.value != null and f.value.k == "array":
				_type_error(f.line, f.col, "PGD0005", "`%s`" % f.name, "Array", "var %s: Array[int] = []" % f.name)
			elif f.value != null and f.value.k == "dictionary":
				_type_error(f.line, f.col, "PGD0005", "`%s`" % f.name, "Dictionary", "var %s: Dictionary[int, int] = {}" % f.name)
			elif f.value != null and outside_said(_written_new(f.value)) != "":
				_error(f.line, f.col, "PGD0123", outside_said(_written_new(f.value)))
			elif unheld(f.value) != "":
				_error(f.line, f.col, "PGD0005", instead("`%s`" % f.name, unheld(f.value)))
			elif f.value != null and f.value.k == "call" and f.value.callee.k == "name" and f.value.callee.id in ["preload", "load"]:
				var path: String = f.value.args[0].text if f.value.args.size() == 1 and f.value.args[0].k == "str" else ""
				if path.get_extension() in ["tscn", "scn"]:
					_error(f.line, f.col, "PGD0003", "Write `%svar %s: PackedScene = %s(\"%s\")`, with its type." % ["static " if is_static else "", f.name, f.value.callee.id, path])
				else:
					_error(f.line, f.col, "PGD0005", "`%s` can't hold a Resource in the match. Name it `_%s` to use it outside simulated code." % [f.name, f.name])
			elif f.value != null and f.get("inferred", false):
				_error(f.line, f.col, "PGD0003", "The type of `%s` can't be told from its value. Write it, for example `%svar %s: int = 0`, and set it in `spawned` where it takes a function." % [f.name, "static " if is_static else "", f.name])
			else:
				_error(f.line, f.col, "PGD0003", "Give `%s` a type or infer it with `%svar %s := value`." % [f.name, "static " if is_static else "", f.name])
		elif resources.why(f.type) != "":
			_error(f.line, f.col, "PGD0005", "`%s` can't be a `%s`: %s. Or name it `_%s` to use it outside simulated code." % [f.name, f.type, resources.why(f.type), f.name])
		elif _resource_in(f.type) != "":
			_error(f.line, f.col, "PGD0005", "`%s` can't hold a Resource (`%s`) in the match. Put the values it needs in fields, such as `@export var damage := 3`, or name it `_%s` to use it outside simulated code." % [f.name, _resource_in(f.type), f.name])
		else:
			_type_error(f.line, f.col, "PGD0005", "`%s`" % f.name, f.type, "%svar %s: int = 0" % ["static " if is_static else "", f.name])
		return ""
	if "TrackedTransform" in t:
		_error(f.line, f.col, "PGD0005", "`%s` can't be a %s, which is what a player's input holds. Keep its `position` in a Vector3 and its `rotation` in a Quaternion." % [f.name, f.type])
		return ""
	var marks := PackedStringArray()
	if f.has("correction"):
		marks.append(f.correction)
	if f.has("result"):
		marks.append("MatchResult")
	if _numbers_scenes(f.type):
		marks.append("Number(\"GodotScene\")")
	var line := "    %s%s %s" % ["[%s] " % ", ".join(marks) if not marks.is_empty() else "", t, word(f.name)]
	if f.value != null and has_player_type(f.type):   # an int field that holds a player: its first value, a player's number or nobody's
		var ctx := _ctx_of({}, "const")
		ctx.const_class = c.name
		ctx.note_nobody("%s.%s" % [c.get("slot", "%s:%s" % ["static" if is_static else "field", c.name]), f.name], f.name, f.value)
		var number = ctx.nobody_number(f.value)
		if f.type == "PlayerID" and number is int:
			return line + (" = PlayerID(%d);" % (number - 1) if number > 0 else ";")
	if f.value != null:
		if (f.value.k == "array" and f.value.items.is_empty()) \
				or (PACKED_ARRAYS.has(f.type) and _empty_packed_array(f.value) == f.type):
			pass   # Purr List<T> defaults to empty
		elif f.value.k == "dictionary" and f.value.pairs.is_empty():
			pass
		elif f.value.k == "dictionary" and ("PlayerID" in t or "Entity" in t):
			_error(f.line, f.col, "PGD0005", "Start `%s` empty (`= {}`) and fill it in `early_spawned` or `spawned`: the match has no players or nodes before then." % f.name)
			return ""
		else:
			var v := _expr_const(f.value, f.type, c.name)
			if v != "":
				line += " = " + v
	elif f.type == "PackedScene":
		line += " = -1"
	return line + ";"


# A class's name is its component's, its functions' prefix and what the runner binds to the scene, so one of the
# language's own can't be: what it has built in, its words, and what every Godot game's match declares
static func _reserved_class(name: String) -> bool:
	return PurrWords.BUILTIN.has(name) or PurrWords.ENGINE.has(name) or PurrWords.WORDS.has(name) or PurrWords.LEADING.has(name) \
		or name in ["Main", "GodotSource", "GodotScene"] or name.begins_with("purr_")


func _class(c: Dictionary) -> void:
	if _reserved_class(c.name):
		_error(c.line, 1, "PGD0102", "`%s` is reserved for a simulation type. Rename the class, for example to `Game%s`." % [c.name, c.name])
	var info: Dictionary = _classes[c.name]
	var body := PackedStringArray()
	var from := []
	for f in c.fields:
		if f.name.begins_with("_") or f.type in PARTS_OF_NODE:
			continue
		var line := _field_decl_line(c, f, false)
		if line != "":
			body.append(line)
			from.append(f.line)
	var static_body := PackedStringArray()
	var static_from := []
	for sf in c.get("statics", []):
		if sf.name.begins_with("_") and not sf.get("in_match", false):
			continue
		# A tree's own state goes in the class's component: where the node is in that tree
		var form: Dictionary = _behavior_trees.get("%s.%s" % [c.name, sf.name], {})
		if not form.is_empty() and not form.bad:
			body.append("    BehaviorTrees.Mind %s;" % form.place)
			from.append(sf.line)
		if not form.is_empty() or sf.type == "BehaviorTree" or _is_bt_expr(sf.value):
			continue   # one that's bad was refused as it was discovered, with what to write
		var line := _field_decl_line(c, sf, true)
		if line != "":
			static_body.append(line)
			static_from.append(sf.line)
	if not c.consts.is_empty():
		_emit("", c.file, c.line)
		_consts(c)
	# What code tells a PurrCar counts in that tick, as what it tells the car itself does
	var pedals: bool = c.name == PurrLowerVehicle.PEDALS
	_emit("\n%scomponent %s\n{" % ["[Before(Box3D.PhysicsStages.Step)]\n" if pedals else "", c.name], c.file, c.line)
	for i in body.size():
		_emit(body[i], c.file, from[i])
	_component_ends[c.name] = _out.size()
	_emit("}", c.file, c.line)
	if not static_body.is_empty():
		_emit("\nsingleton %sStatics\n{" % c.name, c.file, c.line)
		for i in static_body.size():
			_emit(static_body[i], c.file, static_from[i])
		_emit("}", c.file, c.line)
	# Emit bound systems and event handlers
	for b in info.bindings:
		var f := _without_input(_func_for_class(info, b.fn))
		if f.is_empty():
			continue
		var file := _file
		_file = _classes[f.cls].file if _classes.has(f.get("cls", "")) else _file
		match b.kind:
			"tick":
				_tick(info, f, b)
			"entity_event":
				_handler(info, f, b.purr_event, "", [], b)
			"body_event":
				_handler(info, f, b.purr_event, "t", ["other"], b)
			"joint_broke":
				var jfields := ["other", "force", "torque"]
				if f.params.size() == 0:
					_handler(info, f, b.purr_event, "", [], b)
				elif f.params.size() == 1:
					_handler(info, f, b.purr_event, "jb", ["other"], b)
				else:
					_handler(info, f, b.purr_event, "jb", jfields, b)
			"agent_event":
				_handler(info, f, b.purr_event, "told" if PurrLowerAgent.carries(b.sig_name).size() > 0 else "", PurrLowerAgent.carries(b.sig_name).keys(), b)
			"agent_safe":
				_safe(info, f, b)
			"signal":
				var names := []
				for p in _signals[b.sig_name].params:
					names.append(p.name)
				_handler(info, f, b.purr_event, "e", names, b)
			"changed":
				_changed_handler(info, f, b)
			"global_event":
				_global(info, f, b.purr_event, _player_event(f, b.purr_event), b)
			"world_signal":
				var params := []
				for p in _signals[b.sig_name].params:
					params.append({"name": p.name, "type": _ctx_type(p.type)})
				_global(info, f, b.purr_event, params, b)
			"chunk_event":
				_chunk_handler(info, f, b.purr_event, b)
		_file = file
	# Emit commands
	for cmd in info.commands:
		var f := _func_for_class(info, cmd.fn)
		if f.is_empty():
			continue
		var file := _file
		_file = _classes[f.cls].file if _classes.has(f.get("cls", "")) else _file
		_command(info, f, cmd)
		_file = file
	# Emit helper functions (non-`_` functions not bound as event/tick/command/local), and what calls those that say what is
	# predicted
	for f in c.funcs + info.copies.values():
		if not f.read or f.name.begins_with("_") and not info.filters.has(f.name) or f.get("rpc", false):
			continue
		if info.bound_sim.has(f.name) or info.bound_local.has(f.name):
			continue
		var file := _file
		_file = _classes[f.cls].file if _classes.has(f.get("cls", "")) else _file
		if info.filters.has(f.name):
			filters.note(self, _helper_lines(info, f), info.name, f)
			filters.emit(self, info, f)
		elif is_worker(f, info.name):
			_worker(info.name, _new_ctx(info, f, "helper"), f, info.file)
		else:
			_helper(info, f)
		_file = file


func _func_for_class(info: Dictionary, fn_name: String) -> Dictionary:
	if info.copies.has(fn_name):
		return info.copies[fn_name]
	for f in info.funcs:
		if f.name == fn_name and f.read:
			return f
	return _nearest(info.chain, fn_name)


# A field's first value: a literal or a constructor of literals, or preload() of a scene
func _expr_const(e: Dictionary, type: String, cls := "") -> String:
	var ctx := _ctx_of({}, "const")
	ctx.const_class = cls
	if type == "Array[PlayerID]" and e.k == "array":
		var parts := PackedStringArray()
		for item in e.items:
			var ir: Array = ctx.expr(item)
			if ir[0] == "":
				return ""
			parts.append(ctx._as_player_id(ir))
		return "[%s]" % ", ".join(parts)
	var kept := _ctx_type(type, cls)
	var r: Array = ctx.expr(ctx._numbers_in(e, kept))
	if r[1] == "":
		return ""
	return ctx._kept_as(r, kept)


## The Purr type a constant array of the type `t` holds (`const STEPS: Array[int] = [1, 2]`), "" for one it can't: Purr
## keeps plain values in a table the match only reads, and text isn't one
func const_list_of(t: String, cls: String) -> String:
	var g := parse_generic(_ctx_type(t, cls)) if t.begins_with("Array[") or PACKED_ARRAYS.has(t) else []
	if g.size() != 2 or g[1] == "String" or not (TYPES.has(g[1]) or g[1].begins_with("Enum:") or g[1] == "PackedScene" or resources.is_one(g[1])):
		return ""
	return purr_of_ctx(g[1])


## Whether a constant is a scene, `const BULLET := preload("res://bullet.tscn")`: its number is written where its name is
static func scene_const(k: Dictionary) -> bool:
	var e: Variant = k.value
	return e != null and e.k == "call" and e.callee.k == "name" and e.callee.id in ["preload", "load"] and e.args.size() == 1 and e.args[0].k == "str" \
			and (str(e.args[0].text).ends_with(".tscn") or str(e.args[0].text).ends_with(".scn"))


## ...or one of the project's Resources, `const SWORD := preload("res://sword.tres")`, which is written there too
func is_loaded_const(k: Dictionary) -> bool:
	return scene_const(k) or resources.is_one(k.type)


## Whether a constant is this machine's: its name starts with `_` and it's nothing the match holds, `const _SPARKS :=
## preload("res://sparks.tscn")`
func shown_const(k: Dictionary, cls: String) -> bool:
	return k.name.begins_with("_") and not k.get("in_match", false) and not TYPES.has(k.type) \
			and (const_list_of(k.type, cls) == "" or _mixed(k.value))


# Whether an array has both text and something else written in it, `[1, "two"]`, which no typed list holds
func _mixed(e: Variant) -> bool:
	if e == null or e.k != "array":
		return false
	var texts: int = e.items.filter(func(i: Dictionary) -> bool: return i.k == "str").size()
	return texts > 0 and texts < e.items.size()


# A script's `const NAME := value`: a constant of the game, `<Class>_<NAME>`, named in the class's code as NAME and
# elsewhere as `<Class>.NAME`
func _consts(c: Dictionary) -> void:
	for k in c.consts:
		if k.get("in_match", false) or shown_const(k, c.name) or is_loaded_const(k):
			continue
		var t: String = k.type   # inferred in _declare where it wasn't written
		var held := const_list_of(t, c.name)
		if _mixed(k.value):
			_error(k.line, k.col, "PGD0031", "A constant array holds values of one type. If only this machine uses `%s`, start its name with `_`." % k.name)
			continue
		if held != "" and k.value != null and k.value.k == "array" and not k.value.items.is_empty():
			var list := _expr_const(k.value, t, c.name)
			if list != "":
				_emit("const List<%s> %s_%s = %s;" % [held, c.name, k.name, list], c.file, k.line)
			continue
		if not TYPES.has(t):
			if t == "Array" or t.begins_with("Array[") or (k.value != null and k.value.k == "array"):
				_error(k.line, k.col, "PGD0031", "A constant array holds numbers, bools, vectors, colors or an enum's members, all of one type: `const %s: Array[int] = [1, 2, 3]`. A simulated node's or component's can hold text. Keep anything else in a typed field, or a display-only array in a plain script." % k.name)
			elif k.value != null and k.value.k == "dictionary":
				_error(k.line, k.col, "PGD0031", "A constant dictionary goes in a simulated node's or component's script, with keys of one type and values of one: `const %s: Dictionary[int, int] = {1: 50}`." % k.name)
			elif k.value != null and k.value.k == "call" and k.value.callee.k == "name" and k.value.callee.id in ["preload", "load"]:
				_error(k.line, k.col, "PGD0031", "`%s` holds a Resource, which a constant of the match can't. If only this machine uses it, start its name with `_`." % k.name)
			else:
				_error(k.line, k.col, "PGD0031", "Give `%s` a supported constant type (%s)." % [k.name, ", ".join(TYPES.keys())])
			continue
		var v := _expr_const(k.value, t, c.name)
		if v == "":
			continue
		_emit("const %s %s_%s = %s;" % [TYPES[t], c.name, k.name, v], c.file, k.line)


# ---------------------------------------------------------------------------
# The simulation's functions of a class

## The parameters for what `n` needs, of a system, an event or (`helper`) what a function is given
func _params(info: Dictionary, n: RefCounted, ctx_kind: String) -> Array:
	var name: String = info.name
	var comp := _comp_name(name)
	var out := []
	if n.comp == 2:
		out.append("mut %s %s" % [name, comp])
	elif n.comp == 1:
		out.append("%s %s" % [name, comp])
	elif ctx_kind != "helper":
		out.append("with " + name)
	for p in n.parents:
		out.append("%s%s %s" % ["mut " if n.parents[p] == 2 else "", p, _comp_name(p)])
	for st in n.statics:
		out.append("%s%s %s" % ["mut " if n.statics[st] == 2 else "", _statics_type(st), _statics_name(st)])
	if n.xf > 0:
		var xf := "%s.Body body" % box() if BASES[info.base] != "" else "Transform transform"
		out.append(("mut " if n.xf == 2 else "") + xf)
		_place_asked[name] = true
	if n.angles > 0:
		out.append("%sGodot.%s %s" % ["mut " if n.angles == 2 else "", "KeptAngle" if put_flat(info.base) else "KeptAngles", PurrLowerAngles.OWN])
	if n.character > 0:
		out.append(("mut " if n.character == 2 else "") + "Godot.Character2D character")
	if n.character3d > 0:
		out.append(("mut " if n.character3d == 2 else "") + "Godot.Character3D character")
	if n.vehicle > 0:
		out.append(("mut " if n.vehicle == 2 else "") + "Vehicles.Vehicle vehicle")
	if n.time:
		out.append("Time time")
	if n.time_scale > 0:
		out.append("%sTime.Scale timeScale" % ("mut " if n.time_scale == 2 else ""))
	if n.devices:
		out.append("Devices devices")
	out.append_array(_input_params(n))
	if n.world > 0:
		out.append(("mut " if n.world == 2 else "") + "World world")
	if n.physics:
		out.append("%s.Physics physics" % box())
	if n.view_time:
		out.append("ViewTime viewTime")
	if n.layers == 2:
		out.append("mut Godot.Layers layers")
		out.append("mut %s.CollisionFilter filter" % box())
	elif n.layers == 1:
		out.append("Godot.Layers layers")
	if n.chunks_streaming > 0:
		out.append("%sChunks.Streaming chunksStreaming" % ("mut " if n.chunks_streaming == 2 else ""))
	if n.animator > 0:
		out.append("%sAnimator.Animated anim" % ("mut " if n.animator == 2 else ""))
	if n.agent > 0:
		out.append("%sNavigation.Follower %s" % ["mut " if n.agent == 2 else "", PurrLowerAgent.OWN])
	for q in n.queries:
		out.append("query (%s) %s" % [("%s %s" % [q, _comp_name(q)]) if n.queries[q] else "with " + q, _every(q)])
	if ctx_kind == "helper" and n.me:
		out.append("Entity me")
	return out


# ...as a function's clause, " given (mut Enemy enemy, Time time)": nothing where its own lines name nothing
func _given(info: Dictionary, n: RefCounted) -> String:
	var own := _params(info, n, "helper")
	return "" if own.is_empty() else " given (%s)" % ", ".join(own)


static func animator_hash(s: String) -> int:
	var crc: int = 0xFFFFFFFF
	for b in s.to_utf8_buffer():
		crc ^= b
		for _k in 8:
			crc = ((crc >> 1) ^ 0xEDB88320) if (crc & 1) != 0 else (crc >> 1)
	var u: int = (~crc) & 0xFFFFFFFF
	return u - 0x100000000 if u >= 0x80000000 else u


static func _comp_name(cls: String) -> String:
	var name := _in_name(cls.substr(0, 1).to_lower() + cls.substr(1))
	return "sim_" + name if PurrWords.WORDS.has(name) or name in PARTS or name.begins_with("purr_") else name


# The query of a class's nodes in a function's parameters
static func _every(cls: String) -> String:
	return "every" + _in_name(cls)


# A class as part of a name of the match's: one of a .purr file's may be in a namespace, Duel.Player
static func _in_name(cls: String) -> String:
	return cls.replace(".", "_")


# The singletons simulated code is handed: a class's `static var`s, and which scene the match has (SCENES, purrc's own)
const SCENES := "SceneLoads.Scenes"


static func _statics_type(of: String) -> String:
	return of if of in [SCENES, PurrLowerNode.REACHED] else of + "Statics"


static func _statics_name(of: String) -> String:
	return "sceneLoads" if of == SCENES else "godotReached" if of == PurrLowerNode.REACHED else _comp_name(of) + "Statics"


# A PurrLowerCtx, and its Needs, made by the script loaded here: this class doesn't name PurrLowerCtx, which names it, as
# a cycle of names leaks both scripts at exit
func _ctx_of(info: Dictionary, kind: String) -> RefCounted:
	var ctx: RefCounted = _ctx_script.new(self, info, kind)
	ctx.side = {"file": _file, "sites": [], "viewed": []}
	sides.roots.append(ctx.side)
	return ctx


func _needs_new() -> RefCounted:
	return _ctx_script._Needs.new()


func _new_ctx(info: Dictionary, f: Dictionary, kind: String, declared = null) -> RefCounted:
	var ctx := _ctx_of(info, kind)
	ctx.fname = f.name
	ctx.fclass = f.get("cls", info.get("name", ""))
	var scope_cls: String = info.get("name", ctx.fclass)
	ctx.scope_class = scope_cls
	ctx.taken = f.params
	ctx.assigned = _assigned_too(f.body, declared)
	var is_helper_fn: bool = kind == "helper" and (info.is_empty() or not info.get("bound_sim", {}).has(f.name))
	if is_helper_fn:
		ctx.ret_type = ret_ctx_type(scope_cls, f.name, f.ret)
	for pi in f.params.size():
		var p: Dictionary = f.params[pi]
		check_name(p)
		var t: String = param_ctx_type(scope_cls, f.name, pi, p.type) if is_helper_fn else _ctx_type(p.type)
		if kind == "command":
			ctx.command_params[p.name] = true
		ctx.locals[p.name] = "Input:" + p.type if is_input(p.type) else (t if t != "" else p.type)
		if is_helper_fn:
			ctx.local_keys[p.name] = "param:%s.%s.%d" % [scope_cls, f.name, pi]
		if p.type != "":
			ctx.local_raw_types[p.name] = p.type
	_name_input(ctx, f)
	return ctx


const MUTATING_METHODS := ["append", "push_back", "push_front", "insert", "remove_at", "erase", "pop_back",
	"clear", "sort", "reverse", "resize", "add", "remove", "build", "append_array", "assign", "pop_front", "pop_at", "fill",
	"shuffle", "sort_custom", "merge", "get_or_add",
	"add_box", "add_grid", "add_sphere", "add_cylinder", "weld", "recalculate_normals", "recalculate_tangents",
	"transform", "flip_winding"]


# Handlers also collect declarations on this walk, before replacing signal arguments with event fields.
func _event_name(preferred: String, declared: Dictionary) -> String:
	if preferred == "" or not declared.has(preferred) and not _part_names.has(preferred):
		return preferred
	var name := "purrEvent"
	while declared.has(name):
		name += "_"
	return name


# The names assigned or mutated in place anywhere in a body: a local of one is `mut`
static func _assigned(stmts: Array, declared = null) -> Dictionary:
	var out := {}
	for s in stmts:
		match s.k:
			"assign":
				var t := _place_base(s.target)
				if t.k == "name":
					out[t.id] = true
				if s.value != null:
					_assigned_expr(s.value, out)   # `reached = nav.find_path(a, b, corners) == ...` fills `corners`
			"expr":
				_assigned_expr(s.e, out)
			"var":
				if declared != null:
					declared[s.name] = true
				if s.value != null:
					_assigned_expr(s.value, out)
			"if":
				for b in s.branches:
					_assigned_expr(b[0], out)
					out.merge(_assigned(b[1], declared))
				if s.else_body != null:
					out.merge(_assigned(s.else_body, declared))
			"while", "for":
				if declared != null and s.k != "while":
					declared[s.name] = true
				_assigned_expr(s.cond if s.k == "while" else s.iter, out)
				out.merge(_assigned(s.body, declared))
			"return":
				if s.value != null:
					_assigned_expr(s.value, out)
			"match":
				for b in s.branches:
					out.merge(_assigned(b.body, declared))
	return out


# The same of a function's locals and parameters, and of what each has another name for: `var mine := list`
func _assigned_too(stmts: Array, declared = null) -> Dictionary:
	var out := _assigned(stmts, declared)
	var pairs: Array = _ctx_script._all_stmts(stmts)
	pairs.reverse()
	for pair in pairs:
		var s: Dictionary = pair[0]
		if s.k == "var" and s.value != null and out.has(s.name) and _changed_at(stmts, s.name) >= 0:
			var from := PurrLowerLists.written(s.value)
			if from.k == "name":
				out[from.id] = true
	return out


static func _assigned_expr(e: Dictionary, out: Dictionary) -> void:
	if e.k == "call" and e.callee.k == "attr" and e.callee.name in MUTATING_METHODS:
		var t := _place_base(e.callee.obj)
		if t.k == "name":
			out[t.id] = true
	if e.k == "call" and e.callee.k == "attr" and e.callee.name == "find_path" and e.args.size() >= 3:
		var c: Dictionary = e.args[2]
		while c.k == "attr" or c.k == "index":
			c = c.obj
		if c.k == "name":
			out[c.id] = true
	# ...wherever the call is in the expression: a comparison, an argument, a condition (a lambda's body is its own)
	if e.k == "lambda":
		return
	for key in e:
		var part = e[key]
		if part is Dictionary and part.has("k"):
			_assigned_expr(part, out)
		elif part is Array:
			for item in part:
				if item is Dictionary and item.has("k"):
					_assigned_expr(item, out)


func _emit_body(ctx: RefCounted, f: Dictionary, file: String, head: String, pre: Array) -> void:
	file = _file if _file != "" else file   # an ancestor's file, for its function copied as a child's
	var key: String = "%s.%s" % [ctx.info.get("name", ctx.fclass), f.name]
	if not ctx.calls.is_empty():
		_calls[key] = ctx.calls
	if ctx.firsts.has("wheels"):
		_made_uses[key] = ctx.firsts.wheels
	var texts := _told_apart(head, [head] + pre + ctx.code.map(func(l: Dictionary) -> String: return l.text))
	_emit(texts[0] + "\n{", file, f.line)
	for i in pre.size():
		_emit("    " + texts[1 + i], file, f.line)
	for i in ctx.code.size():
		var l: Dictionary = ctx.code[i]
		_emit(texts[1 + pre.size() + i], file, l.line, l.get("col", 1))
	_emit("}", file, f.line)


# A tick is a `[Tick]`, which purrc puts on its side of the physics and the animators' steps by what it does, as for
# every engine; `Stages.TICK` makes it the first or the last of them. The rest is what the
# script orders
func _order_attrs(info: Dictionary, binding: Dictionary) -> String:
	var befores := []
	var afters := []
	var is_tick: bool = binding.kind in ["tick", "agent_safe"]
	var on := _entry_of(binding)
	var place := ""
	var animation := ""
	if binding.kind == "agent_safe":
		afters.append("Navigation.AvoidanceStages.Solve")
		if physics:
			befores.append("%s.PhysicsStages.Step" % box())
	for o in binding.order:
		var list := befores if o.dir == "before" else afters
		if o.kind == "stage":
			if o.target == "PHYSICS":
				if physics:
					list.append("%s.PhysicsStages.Step" % box())
			elif o.target == "ANIMATION":
				animation += "[%s(Animator.AnimatorStages.Step)]\n" % ("Before" if o.dir == "before" else "After")
			elif o.target == "TICK":
				place = "(First)" if o.dir == "before" else "(Last)"
		elif o.kind == "func":
			# ...and those that run in its place, for the classes under its own that write it again
			var matched := _entries_under(on, o.owner, [o.target])
			if matched.is_empty():
				_error(o.line, o.col, "PGD0098", "`@%s(%s)` needs `%s` to run on `%s` too, in %s." % [o.dir, o.target, o.target, binding.sig_name, info.name])
			else:
				list.append_array(matched)
		elif o.kind == "class":
			var matched := _entries_under(on, o.target, _uniq(_entry_names.get(on + o.target, [])))
			if matched.is_empty():
				_error(o.line, o.col, "PGD0098", "`@%s(%s)` has nothing to order: %s has no `%s` handler." % [o.dir, o.target, o.target, binding.sig_name])
			else:
				list.append_array(matched.filter(func(n: String) -> bool: return n != binding.sys_name))
	var attrs := "[Tick%s]\n" % place if is_tick else ""
	for line in _order_lines(befores, afters):
		attrs += line + "\n"
	if animation != "":   # where the build has the animator: a name outside the #if would bring it into every game
		attrs += "#if PACKAGE_ANIMATOR\n%s#endif\n" % animation
	return attrs


func _is_under(cls: String, of: String) -> bool:
	return cls == of or _classes.has(cls) and of in _classes[cls].chain


static func _order_lines(befores: Array, afters: Array) -> Array:
	var out := []
	var uniq_b := _uniq(befores)
	var uniq_a := _uniq(afters)
	if not uniq_b.is_empty():
		out.append("[Before(%s)]" % ", ".join(uniq_b))
	if not uniq_a.is_empty():
		out.append("[After(%s)]" % ", ".join(uniq_a))
	return out


static func _uniq(items: Array) -> Array:
	var out := []
	for x in items:
		if not out.has(x):
			out.append(x)
	return out


# `#@simulate`: a system, once a tick for each entity of the class
func _tick(info: Dictionary, f: Dictionary, binding: Dictionary) -> void:
	if f.params.size() != 1 or (f.params[0].type != "float" and f.params[0].type != ""):
		# (Godot has an `_integrate_forces` of its own, which takes no tick length)
		_error(f.line, 1, "PGD0007", "`%s` must take the tick length: `func %s(delta: float) -> void:`." % [f.name, "_push" if f.name == "_integrate_forces" else f.name])
		return
	var ctx := _new_ctx(info, f, "system")
	ctx.locals[f.params[0].name] = "float"
	ctx.delta_name = f.params[0].name
	ctx.run(f.body)
	var pre := []
	if ctx.delta_used:
		ctx.needs.time = true
		pre.append("float %s = time.delta;" % f.params[0].name)
	var attrs := _order_attrs(info, binding)
	_emit_body(ctx, f, info.file, "\n%ssystem %s(%s)" % [attrs, binding.sys_name, ", ".join(_params(info, ctx.needs, "system") + _withouts(info, f.name) + [PurrLowerOff.AWAKE])], pre)


# `#@on(agent.velocity_computed)`: a system too, once a tick for each of the class whose code told its agent how it wants to
# go, after the agents have gone around each other and before the physics
func _safe(info: Dictionary, f: Dictionary, binding: Dictionary) -> void:
	if f.params.size() != 1 or not f.params[0].type in ["Vector3", ""]:
		_error(f.line, 1, "PGD0053", "`%s` must take the velocity to go by: `func %s(safe_velocity: Vector3) -> void:`." % [f.name, f.name])
		return
	var ctx := _new_ctx(info, f, "system")
	ctx.locals[f.params[0].name] = "Vector3"
	ctx.run(f.body)
	ctx.needs.agent = maxi(ctx.needs.agent, 1)
	PurrLowerAgent.says(ctx, PurrBuildNavigation.HEARS, f.line, 1, f.name)
	_emit_body(ctx, f, info.file, "\n%ssystem %s(%s)" % [_order_attrs(info, binding), binding.sys_name,
		", ".join(_params(info, ctx.needs, "system") + _withouts(info, f.name) + [PurrLowerOff.AWAKE])], _safe_given(ctx, f, PurrLowerAgent.OWN))


# What such a system begins with, `a` the agent
static func _safe_given(ctx: RefCounted, f: Dictionary, a: String) -> Array:
	var out := ["if (!Navigation.Computed(%s)) return;" % a]
	if _uses_change_value(f.body, f.params[0].name):
		out.append("%sfloat3 %s = %s.safe;" % ["mut " if ctx.assigned.has(f.params[0].name) else "", f.params[0].name, a])
	return out


## Whether a node of `cls` has its function `name` hear its agent's velocity. Code may call that one itself, as Godot's docs
## do where avoidance is off
func hears_velocity(cls: String, name: String) -> bool:
	return _classes[cls].chain.any(func(of: String) -> bool:
		return _classes[of].bindings.any(func(b: Dictionary) -> bool: return b.kind == "agent_safe" and b.fn == name))


# `without Boss` for each class that writes this function of `info`'s again (`extends Enemy`, its own tick/handler)
static func _withouts(info: Dictionary, name: String) -> Array:
	var out := []
	for x in info.get("overridden", {}).get(name, []):
		out.append("without " + x)
	return out


# A handler of an event sent to the entity: `early_spawned`, `spawned`, `destroyed`, a script's signal, `body_entered`
func _handler(info: Dictionary, f: Dictionary, event: String, var_name: String, fields: Array, binding: Dictionary) -> void:
	var declared := {}
	var ctx := _new_ctx(info, f, "event", declared)
	var_name = _event_name(var_name, declared.merged(ctx.assigned))
	var own := []
	if f.params.size() != fields.size():
		_error(f.line, 1, "PGD0053", "`%s` must take %d parameter%s to match its signal: %s." % [f.name, fields.size(), "" if fields.size() == 1 else "s", ", ".join(fields) if not fields.is_empty() else "none"])
		return
	for i in fields.size():
		var p: Dictionary = f.params[i]
		var t: String = ctx.locals.get(p.name, "")
		if event == "Box3D.JointBroke":
			var jtypes := {"other": "Entity", "force": "Vector3", "torque": "Vector3", "joint": "Entity"}
			t = jtypes.get(fields[i], "Entity")
		elif event.begins_with("Box3D.") or event.begins_with("Box2D."):
			t = "Entity"
		elif binding.kind == "agent_event":
			t = PurrLowerAgent.carries(binding.sig_name)[fields[i]]
			if not p.type in ["", "Variant", t]:
				_error(p.line, p.col, "PGD0053", "`%s` hands `%s` a %s. Write `%s: %s`." % [binding.sig_name, f.name, t, p.name, t])
				return
			if t == PurrLowerAgent.DETAILS:
				t = PurrLowerAgent.told_as(binding.sig_name)
				ctx.locals[p.name] = t
				ctx.renamed[p.name] = var_name
				continue
		elif binding.get("sig_name", "") != "" and _signals.has(binding.sig_name):
			var sp: Dictionary = _signals[binding.sig_name].params[i]
			var sp_t := _ctx_type(sp.type)
			if t == "" or t == p.type or has_player_type(sp_t):
				t = sp_t
		_event_value(ctx, p.name, t, var_name, fields[i], own)
	ctx.run(f.body)
	if event == "EarlySpawned":
		_early.append([info.name, f.name, _file])
	var attrs := _order_attrs(info, binding)
	var head := "%sevent(%s%s)" % ["async " if ctx.awaits else "", event, (" " + var_name) if var_name != "" else ""]
	_emit_body(ctx, f, info.file, "\n%s%s %s(%s)" % [attrs, head, binding.sys_name, ", ".join(_params(info, ctx.needs, "event") + _withouts(info, f.name))], own)


# A value an event brings, `amount`: `e.amount`, or a variable of its own where the handler changes it, as an event can't be.
# An array or a dictionary is the same one there
func _event_value(ctx: RefCounted, name: String, type: String, event: String, field: String, own: Array) -> void:
	var purr := purr_of_ctx(type) if ctx.assigned.has(name) else ""
	ctx.locals[name] = type
	ctx.event = event
	if purr != "":
		own.append("mut %s %s = %s.%s;" % [purr, name, event, field])
	else:
		ctx.renamed[name] = "%s.%s" % [event, field]


# A handler of early_spawned that uses a wheel or a collision shape, itself or in a helper it calls: the scene's links
# are filled after it (_links), so each would be null, and what it's told nothing's
func _check_early() -> void:
	for handler: Array in _early:
		var key: String = "%s.%s" % [handler[0], handler[1]]
		var came := {key: {}}   # each function it comes to: its own line that does
		var left := [key]
		while not left.is_empty():
			var of: String = left.pop_front()
			if _made_uses.has(of):
				var use: Dictionary = _made_uses[of]
				var at: Dictionary = use if of == key else came[of]
				_file = handler[2]
				if use.ray:
					_error(at.line, at.col, "PGD0130", "The RayCast nodes code asks are made after `early_spawned`, so `%s` would have none of them. Write `#@on(spawned)` above it, which runs before the first tick." % handler[1])
				elif use.ground != "":
					_error(at.line, at.col, PurrLowerAgent.CODE, "The %s nodes code reaches are made after `early_spawned`, so `%s` would have none of them. Write `#@on(spawned)` above it, which runs before the first tick." % [use.ground.trim_prefix("Array[").trim_suffix("]"), handler[1]])
				elif use.shape:
					_error(at.line, at.col, "PGD0121", "The collision shapes code reaches are made after `early_spawned`, so `%s` would have none of them. Write `#@on(spawned)` above it, which runs before the first tick, or tick `Disabled` in the Inspector." % handler[1])
				else:
					_error(at.line, at.col, "PGD0118", "A car's wheels are made after `early_spawned`, so `%s` would have none of them. Write `#@on(spawned)` above it, which runs once the whole car is there, before its first tick." % handler[1])
				break
			for to: String in _calls.get(of, {}):
				if not came.has(to):
					came[to] = _calls[of][to] if of == key else came[of]
					left.append(to)
	_file = ""


# An underscore parameter can still be read, including in a view lambda (kept as tokens).
static func _uses_change_value(node, id: String) -> bool:
	if node is Dictionary:
		if node.get("k") == "name":
			return node.id == id
		if node.get("k") == "ident":
			return node.text == id
		node = node.values()
	if node is Array:
		for child in node:
			if (child is Dictionary or child is Array) and _uses_change_value(child, id):
				return true
	return false


func _changed_handler(info: Dictionary, f: Dictionary, binding: Dictionary) -> void:
	var fowner: String = binding.get("field_owner", info.name)
	var ctx_t := _ctx_type(binding.field_type, fowner)
	var purr_t := _purr_type(binding.field_type, fowner)
	var ctx := _new_ctx(info, f, "event")
	var pre := []
	for i in f.params.size():
		var id: String = f.params[i].name
		ctx.locals[id] = ctx_t
		if id.begins_with("_") and not _uses_change_value(f.body, id):
			continue
		var member := "old" if i == 0 and f.params.size() == 2 else "value"
		pre.append("%s %s = purrChange.%s;" % [purr_t, id, member])
	ctx.run(f.body)
	var each: bool = binding.get("is_static", false)   # nobody's own: every node of the class hears it
	if each and _refuse_per_node(ctx, f, "a change of the static `%s`" % binding.get("sig_name", "field")):
		return
	var attrs := _order_attrs(info, binding) + ("[Each]\n" if each else "")
	var head := "%sevent(%s%s)" % ["async " if ctx.awaits else "", binding.purr_event, "" if pre.is_empty() else " purrChange"]
	_emit_body(ctx, f, info.file, "\n%s%s %s(%s)" % [attrs, head, binding.sys_name, ", ".join(_params(info, ctx.needs, "event") + _withouts(info, f.name))], pre)


# The handler's event, as the developer wrote it
func _heard_by(event: String) -> String:
	match event:
		"PlayerJoined":
			return "`Simulated.player_joined`"
		"PlayerLeft":
			return "`Simulated.player_left`"
	if event.begins_with("Godot.Signals."):
		return "the match-wide signal `%s`" % event.substr(14)
	if _signals.has(event):
		return "the match-wide signal `%s`" % signal_said(event)
	if event.begins_with("Chunks."):
		return "`Chunks.%s`" % event.substr(7).to_snake_case()
	return "a match-wide event"


# What a handler of a match-wide event can't have of each node, said at the line that asks for it: true when it said so
func _refuse_per_node(ctx: RefCounted, f: Dictionary, heard: String) -> bool:
	var n: RefCounted = ctx.needs
	if not n.inputs.is_empty():
		var at_i: Dictionary = ctx.firsts.get("input", {"line": f.line, "col": 1})
		_error(at_i.line, at_i.col, "PGD0117", "`%s` handles %s, which runs for every node at once, not for a player's node, so it has no player's input. Read it in the node's tick and keep what you need in a field." % [f.name, heard])
		return true
	if n.screen:   # As Unity's for an [On<Events.PlayerJoined>]: the camera is a player's, and this is every node's at once
		var at_s: Dictionary = ctx.firsts.get("screen", {"line": f.line, "col": 1})
		_error(at_s.line, at_s.col, "PGD0111", "`%s` handles %s, which runs for every node at once, not for a player's node, so it can't ask the camera. Ask it in the node's tick and keep what you need in a field." % [f.name, heard])
		return true
	return false


# What a handler of player_joined or player_left takes of its event: the player, and of a join, where it asks for it
# (`func _joined(player: int, rejoined: bool)`), whether they were in the match before
static func _player_event(f: Dictionary, event: String) -> Array:
	var takes := [{"name": "player", "type": "PlayerID"}]
	if event == "PlayerJoined" and f.params.size() > 1 and f.params[1].type in ["", "bool"]:
		takes.append({"name": "rejoined", "type": "bool"})
	return takes


# A handler of an event the whole match hears (PlayerJoined, PlayerLeft, an events autoload's signal): purrc runs it for
# each entity of the class ([Each]). `params_of`: the event's fields in order, [{name, type}], the handler's parameters
# standing for them
func _global(info: Dictionary, f: Dictionary, event: String, params_of: Array, binding: Dictionary) -> void:
	if f.params.size() != params_of.size():
		var sig: String = event.trim_prefix("Godot.Signals.")
		if _signals.has(sig):
			_error(f.line, 1, "PGD0053", "`%s` must take %d parameter%s to match its signal: %s." % [f.name, params_of.size(), "" if params_of.size() == 1 else "s", _signature(_signals[sig].params)])
		else:
			_error(f.line, 1, "PGD0053", ("`%s` must take the player: `func %s(player: int) -> void:`" +
				(", or the player and whether they were in the match before: `func %s(player: int, rejoined: bool) -> void:`." % f.name if event == "PlayerJoined" else ".")) % [f.name, f.name])
		return
	var declared := {}
	var ctx := _new_ctx(info, f, "event", declared)
	var event_name := _event_name("e", declared)
	for i in params_of.size():
		ctx.locals[f.params[i].name] = params_of[i].type
		ctx.renamed[f.params[i].name] = event_name + "." + params_of[i].name
	ctx.run(f.body)
	if _refuse_per_node(ctx, f, _heard_by(event)):
		return
	_emit_body(ctx, f, info.file, "\n%s[Each]\n%sevent(%s %s) %s(%s)" % [_order_attrs(info, binding), "async " if ctx.awaits else "", event, event_name,
		binding.sys_name, ", ".join(_params(info, ctx.needs, "event") + _withouts(info, f.name))], [])


# `#@command @sender` / `@with_ownership`: a command sent by a machine to the entity
func _command(info: Dictionary, f: Dictionary, cmd: Dictionary) -> void:
	var start := 1 if cmd.with_sender else 0
	var values := []
	for i in range(start, f.params.size()):
		var p: Dictionary = f.params[i]
		if is_input(p.type):
			_error(p.line, p.col, "PGD0117", "`%s` is a command, which runs for what a player sent, so it has no tick's input. Take the values it needs (`yaw: float`) and send them: `Simulated.send_command(node.%s, [input.yaw])`." % [f.name, f.name])
			return
		var t := _purr_type(p.type) if p.type != "" else ""
		if t == "" or not is_command_type(p.type):
			if p.type == "Array" or p.type == "Dictionary":
				_type_error(p.get("line", f.line), p.get("col", 1), "PGD0055", "Command `%s` parameter `%s`" % [f.name, p.name], p.type, "%s: Array[int]" % p.name)
			elif p.type.begins_with("Dictionary[") or p.type.begins_with("Array[") or p.type == "PackedStringArray":
				_error(p.get("line", f.line), p.get("col", 1), "PGD0055", "Command `%s` cannot send `%s: %s`. Use a value, string, simulated node or array of values." % [f.name, p.name, p.type])
			else:
				_error(p.get("line", f.line), p.get("col", 1), "PGD0055", "Give `%s` parameter `%s` a supported type, for example `%s: float`." % [f.name, p.name, p.name])
			return
		values.append("%s %s" % [t, p.name])
	var hparams := []
	if cmd.with_sender:
		hparams.append("PlayerID sender")
	var ctx: RefCounted
	if info.cmd_by_class.has(f.name):
		hparams.append("with " + info.name)
	else:
		ctx = _command_ctx(info, f, cmd)
		hparams.append_array(_params(info, ctx.needs, "command"))
	if cmd.with_ownership:
		hparams.append("with ownership")
	hparams.append_array(_withouts(info, f.name))
	var head := "\n%s%scommand(%s) %s_%s(%s)" % ["[Secret]\n" if cmd.get("secret", false) else "", "dev " if cmd.get("dev", false) else "", ", ".join(values), info.name, f.name, ", ".join(hparams)]
	if ctx != null:
		_emit_body(ctx, f, info.file, head, [])
		return
	# Classes under this one write again what it calls: the function of the node's class, as it would run there
	if cmd.with_sender:
		values.append("PlayerID sender")
	var cases := []
	for of: String in [info.name] + info.cmd_by_class[f.name]:
		var made := "%s_%s" % [of, _unused_name(f.name + "_run")]
		ctx = _command_ctx(_classes[of], f, cmd, true)
		_emit_body(ctx, f, info.file, "\n%svoid %s(%s)%s" % ["async " if ctx.awaits else "", made, ", ".join(values), _given(_classes[of], ctx.needs)], [])
		cases.append([of, made, ctx.awaits])
	var any := "%s_%s" % [info.name, _unused_name(f.name + "_any")]
	var passed := values.map(func(v: String) -> String: return v.get_slice(" ", v.get_slice_count(" ") - 1))
	_emit("%s\n{\n    %s(%s);\n}" % _told_apart(head, [head, any, ", ".join(passed)]), _file, f.line)
	_pick_class(info.name, any, values, "void", cases, _file, f.line)
	_by_class["%s.%s" % [info.name, f.name]] = {"fn": any, "variants": [], "names": cases.map(func(one: Array) -> String: return one[1]) + [any]}


# A command's code, its sender the one Purr hands it; `of_class`, as the function of one class's nodes
func _command_ctx(info: Dictionary, f: Dictionary, cmd: Dictionary, of_class := false) -> RefCounted:
	var ctx := _new_ctx(info, f, "command")
	ctx.by_class = of_class
	if cmd.with_sender:
		var sp: Dictionary = f.params[0]
		ctx.locals[sp.name] = "PlayerID"
		ctx.renamed[sp.name] = "sender"
	ctx.run(f.body)
	return ctx


# A name for a function made here that none of the scripts' has
func _unused_name(name: String) -> String:
	while has_function(name):
		name += "_"
	return name


## The function a call for a node of `of` or a class under it goes to, where they write `name` again. `variants`: [[class,
## function], ...], the one a node of `of` itself runs first
func by_class(of: String, name: String, variants: Array) -> String:
	var key := "%s.%s" % [of, name]
	if not _by_class.has(key):
		var fn := "%s_%s" % [of, _unused_name(name + "_any")]
		_by_class[key] = {"fn": fn, "variants": variants, "names": [fn]}
	return _by_class[key].fn


func _emit_by_class() -> void:
	for key: String in _by_class:
		var any: Dictionary = _by_class[key]
		if any.variants.is_empty():   # A command's, written with it
			continue
		var cls: String = any.variants[0][0]
		var f: Dictionary = any.variants[0][1]
		var params := []
		var args := []
		for i in f.params.size():
			params.append("%s%s %s" % ["mut " if written_params(cls, f.name).has(i) else "",
				_param_type(param_gd_type(cls, f.name, i, f.params[i].type), cls), f.params[i].name])
			args.append(f.params[i].name)
		var rtype := ret_gd_type(cls, f.name, f.ret)
		var waits: bool = any.variants.any(func(v: Array) -> bool: return _ctx_script._stmts_have_await(v[1].body))
		var cases := []
		for v: Array in any.variants:
			var fn := "%s_%s" % [v[0], f.name]
			if waits and not _ctx_script._stmts_have_await(v[1].body):   # over at once, as awaiting it is in Godot
				var over := "%s_%s" % [v[0], _unused_name(f.name + "_over")]
				_emit("\nasync void %s(%s) { %s(%s); }" % [over, ", ".join(params), fn, ", ".join(args)], _classes[v[0]].file, v[1].line)
				any.names.append(over)
				fn = over
			cases.append([v[0], fn, waits])
		_pick_class(key.get_slice(".", 0), any.fn, params, "void" if rtype in ["", "void"] else _purr_type(rtype, cls), cases, _classes[cls].file, f.line)


# `cases`: [[class, its function, whether it waits], ...], the one for a node of `of` itself first
func _pick_class(of: String, fn: String, params: Array, ret: String, cases: Array, file: String, line: int) -> void:
	var order := range(1, cases.size())   # the deepest class first
	order.sort_custom(func(a: int, b: int) -> bool:
		var da: int = _classes[cases[a][0]].chain.size()
		var db: int = _classes[cases[b][0]].chain.size()
		return da > db or (da == db and a < b))
	var picks := PackedStringArray()
	for i: int in order:
		picks.append("%s: %s" % [cases[i][0], cases[i][1]])
	picks.append(cases[0][1])
	_emit("\n%s %s(%s) given (Entity<%s> purrTarget) = %s;" % ["Task" if cases.any(func(one: Array) -> bool: return one[2]) else ret, fn,
		", ".join(params), of, ", ".join(picks)], file, line)


static func _is_plain_helper(info: Dictionary, f: Dictionary) -> bool:
	return f.read and (not f.name.begins_with("_") or info.filters.has(f.name)) and not f.get("rpc", false) \
		and not info.bound_sim.has(f.name) and not info.bound_local.has(f.name)


# An ancestor's bound function that a child calls with `super`: also written as a helper of that class (`<Class>_<fn>_Super`)
func _want_super(cls: String, f: Dictionary) -> void:
	var key: String = "%s.%s" % [cls, f.name]
	if not _super_targets.has(key):
		_super_targets[key] = f


func _helper(info: Dictionary, f: Dictionary, fn_name := "") -> void:
	if fn_name != "":
		_helper_lines(info, f, fn_name)
		return
	var said := errors
	errors = []
	var from := _out.size()
	for e in f.get("unread", []):
		_error(e.line, e.col, e.code, e.message)
	var ctx := _helper_lines(info, f)
	_side_of(ctx, info.name, f, from)
	errors = said


# Keeps what a helper was found to do until every function is known: whether it's wrong is where it's called (PurrLowerSides)
func _side_of(ctx: RefCounted, cls: String, f: Dictionary, from: int) -> void:
	var spawns := 0
	for l in ctx.code:
		if spawns == 0 and RegEx.create_from_string("\\bSpawn\\(").search(l.text):
			spawns = l.line
	sides.roots.erase(ctx.side)
	filters.note(self, ctx, cls, f)
	sides.helpers["%s.%s" % [cls, f.name]] = {"name": f.name, "cls": cls, "f": f, "file": _file, "from": from, "to": _out.size(),
		"errs": errors, "sites": ctx.side.sites, "viewed": ctx.side.viewed, "spawns": spawns}


func _helper_lines(info: Dictionary, f: Dictionary, fn_name := "") -> RefCounted:
	var ctx := _new_ctx(info, f, "helper")
	ctx.run(f.body)
	var params := []
	var pre := []
	for pi in f.params.size():
		var p: Dictionary = f.params[pi]
		var ptype := param_gd_type(info.name, f.name, pi, p.type)
		var t := _param_type(ptype, info.name)
		if t == "":
			_type_error(p.get("line", f.line), p.get("col", 1), "PGD0056", "`%s` parameter `%s`" % [f.name, p.name], ptype, "%s: float" % p.name)
			if ClassDB.class_exists(ptype) and not errors.is_empty():
				errors.back().local = ptype
			return ctx
		params.append(_param_text(info.name, f, pi, t, pre))
	var ret := "void"
	var rtype := ret_gd_type(info.name, f.name, f.ret)
	if rtype != "" and rtype != "void":
		ret = _purr_type(rtype, info.name)
		if ret == "":
			_error(f.line, 1, "PGD0057", "`%s` can't return %s. Return a type the match supports, such as `float` or `Vector3`." % [f.name, rtype], rtype if ClassDB.class_exists(rtype) else "")
			return ctx
	if ctx.awaits and _asks_input(f):
		return ctx
	if ctx.awaits and ret != "void":
		_error(f.line, 1, "PGD0058", "`%s` can't both await and return a value. Remove the return value." % f.name)
		return ctx
	var out_name := fn_name if fn_name != "" else "%s_%s" % [info.name, f.name]
	_emit_body(ctx, f, info.file, "\n%s%s %s(%s)%s" % ["async " if ctx.awaits else "", ret, out_name, ", ".join(params), _given(info, ctx.needs)], pre)
	return ctx


# ---------------------------------------------------------------------------
# The main scene: its simulated nodes and static bodies, spawned as the match begins

## The scene changes under `node` (a statement, an expression, or an array of them), lambdas' included: each
## `get_tree().change_scene_to_file(...)` and its kin, appended to `out`
func _scene_changes_in(node, out: Array) -> void:
	if node is Array:
		for item in node:
			if item is Dictionary or item is Array:
				_scene_changes_in(item, out)
	elif node is Dictionary:
		var k: String = node.get("k", "")
		if k == "call" and _ctx_script.scene_change_of(node) != "":
			out.append(node)
		elif k == "call" and node.callee.k == "attr" and node.callee.name in PurrLowerMade.ADDS and PurrLowerMade.tree_of(node.callee.obj) in ["current_scene", "owner"]:
			keeps_any = keeps_any or node.callee.name == "add_sibling"   # (beside the scene's root is under the tree's)
			if PurrLowerMade.tree_of(node.callee.obj) == "current_scene":
				_scene_changes_in(node.args, out)   # (it reads nothing of the scene)
				return
		elif k == "call" and PurrLowerNode.path_of(node).get("from", "") == "scene":   # (the scene's fill says which)
			_scene_changes_in(node.args, out)
			return
		# `get_tree().current_scene`, read: the match's scene, which SceneLoads keeps (PurrLowerCtx._scene_read)
		elif k == "attr" and node.name == "current_scene" and _ctx_script.is_get_tree(node.obj):
			levels_used = true
		elif k != "" and PurrLowerMade.tree_of(node) == "root":
			keeps_any = true
		# `Match.time_since_level_load`: the match's time since it last changed scene, which SceneLoads keeps
		elif k == "attr" and node.name == "time_since_level_load" and node.obj.get("k", "") == "name" and node.obj.id == "Match":
			levels_used = true
		for key in node:
			if key != "toks" and (node[key] is Dictionary or node[key] is Array):
				_scene_changes_in(node[key], out)
		# ...and in a view's lambda (`Simulated.view(func(): ...)`), whose body is kept as its tokens
		var toks = node.get("toks")
		if toks is Array:
			for i in range(toks.size() - 2):
				if toks[i].get("text", "") == "Match" and toks[i + 1].get("text", "") == "." and toks[i + 2].get("text", "") == "time_since_level_load":
					levels_used = true


# The scenes simulated code names by a constant, read before the game is lowered: their bodies decide the physics and
# its dimensions, as the main scene's do. A change to a path or a PackedScene worked out as the game runs may load any
# of the project's scenes with a node of the match (levels_finder) or that code names (_levels)
func _find_levels(classes: Array) -> void:
	for c in classes:
		_file = c.file
		var found := []
		for f in c.funcs:
			_scene_changes_in(f.body, found)
		for e in found:
			var change: String = _ctx_script.scene_change_of(e)
			levels_used = true
			levels_change = true
			if change == "reload_current_scene" or e.args.size() != 1:
				continue
			var arg: Dictionary = e.args[0]
			if change == "change_scene_to_file":
				if arg.k == "str":
					level_of(str(arg.text), arg.line, arg.col)
				else:
					levels_named = true
			elif arg.k == "call" and arg.callee.k == "name" and arg.callee.id in ["preload", "load"] and arg.args.size() == 1 and arg.args[0].k == "str":
				level_of(str(arg.args[0].text), arg.args[0].line, arg.args[0].col)
			else:
				levels_packed = true
	_file = ""
	if levels_named and levels_finder.is_valid():
		for path in levels_finder.call():
			level_of(path)


# Every function is lowered: says where the match's side and this machine's meet, and takes out what only this machine calls
func _settle_sides() -> void:
	filters.settle(self)
	for tree: Dictionary in _behavior_trees.values():
		for cls: String in tree.runs:
			var at := {"file": tree.file, "sites": [], "viewed": []}
			for m: String in tree.leaves:
				at.sites.append({"key": "%s.%s" % [nearest_run(cls, m)[0], m], "line": tree.line, "col": tree.get("col", 1)})
			sides.roots.append(at)
	var gone := {}
	for key: String in sides.settle(self):
		gone[key] = sides.helpers[key]
	var cuts := gone.values()
	cuts.sort_custom(func(a: Dictionary, b: Dictionary) -> bool: return a.from < b.from)
	var out := PackedStringArray()   # (put together once, as each cut by itself would copy all that is written)
	var from := []
	var at := 0
	for h: Dictionary in cuts + [{"from": _out.size(), "to": _out.size()}]:
		out.append_array(_out.slice(at, h.from))
		from.append_array(_from.slice(at, h.from))
		at = h.to
	_out = out
	_from = from
	for key: String in _by_class.keys():
		if _by_class[key].variants.any(func(v: Array) -> bool: return gone.has("%s.%s" % [v[0], v[1].name])):
			_by_class.erase(key)


# Local bodies are arbitrary GDScript. Check known reads and assignments without parsing their expressions
# as simulated code. At this point all scripts and inherited fields have been declared.
func _check_local_methods(classes: Array) -> void:
	for cls: String in _classes:
		for f in _classes[cls].funcs:
			if f.read and not sides.changes(self, "%s.%s" % [cls, f.name]).is_empty():
				sides.names[f.name] = true
	var changing := PurrLowerNames.new(sides.names.keys())
	var named := PurrLowerNames.new(_classes.keys())
	var holders := PurrLowerNames.new(nobody.holders(self))
	for c in classes:
		if not _classes.has(c.name):
			continue
		_file = c.file
		for f in c.funcs:
			_misplaced_guess_marks(f.get("view_tokens", []))
			if not f.read and f.has("view_tokens"):
				# PGD0021 already explains how to turn this local function into a helper.
				var called: bool = _called_local.has(c.name + "." + f.name) and not _classes[c.name].bound_local.has(f.name)
				_check_view_access(c.name, f.view_tokens, called, _classes[c.name].bound_local.has(f.name) or _classes[c.name].view_calls.has(f.name), nobody.handed(c.name, f.name, f.view_tokens))
			elif f.read and f.has("tokens") and not sides.uses(self, "%s.%s" % [c.name, f.name]).is_empty():
				# This machine's by what it does: what it hands on to be called is read as its other code is, `tween.tween_callback(refill)`
				var said := errors
				errors = []
				_check_view_access(c.name, f.tokens)
				var its := errors
				errors = said
				for e in its:
					if e.code == "PGD0099":
						say(e)
			for e in f.get("scene_changes", []):
				_error(e.line, e.col, "PGD0112", "`%s` in `%s` would change the scene on this machine alone, and the match would go on in the old one. Change it in simulated code (a function with `#@simulate` or `#@on(...)` above it), or send a command whose function changes it: `Simulated.send_command(node.restart, [])`." % [e.name, f.name])
	for s in plain_scripts + other_scripts:
		if GUESS_MARKS.keys().any(func(mark: String) -> bool: return s.text.contains("Simulated." + mark)) or s.text.contains("Simulated." + OLD_GUESS_MARK):
			_file = s.path
			var marks := PurrGDParser.new()
			_misplaced_guess_marks(marks.read(s.text, _tokens))
		if (has_physics_read(s.text) or s.text.contains("free(") or changing.any_in(s.text)) and _names_a_body(s.text, named) or holders.any_in(s.text):
			_file = s.path
			var parser := PurrGDParser.new()
			var tokens := parser.read(s.text, _tokens)
			if parser.errors.is_empty():
				_check_view_access("", tokens)
	_file = ""


# Whether a script names a type whose velocity or contacts are the match's: a receiver is followed from its type's name
# (_check_physics_read), so one that names none has nothing to say. Most of a game's plain scripts are left at that.
func _names_a_body(source: String, classes: PurrLowerNames) -> bool:
	return source.contains("SimulatedCharacterBody") or source.contains("SimulatedRigidBody") or source.contains(PurrLowerVehicle.BASE) or classes.any_in(source)


static func has_physics_read(source: String) -> bool:
	return RegEx.create_from_string("velocity|is_on_|_normal|engine_force|steering|brake|get_rpm|get_skidinfo|is_in_contact|get_contact_").search(source) != null


# Record parameter names even in signatures with typed containers and defaults. A local of unknown type still
# shadows a field. Return the first token after the parameter list.
func _view_parameters(tokens: Array, start: int, names: Dictionary) -> int:
	var depth := 0
	for i in range(start, tokens.size()):
		var t: Dictionary = tokens[i]
		if t.k == "op":
			if t.text in ["(", "[", "{"]:
				depth += 1
			elif t.text in [")", "]", "}"]:
				depth -= 1
				if depth == 0:
					return i + 1
		elif depth == 1 and t.k == "ident" and tokens[i - 1].text in ["(", ","]:
			names[t.text] = _view_type(tokens, i)
	return tokens.size()


func _view_type(tokens: Array, i: int) -> String:
	if i + 2 < tokens.size() and tokens[i + 1].text == ":" and tokens[i + 2].k == "ident":
		return tokens[i + 2].text
	return ""


const _CONTACT_READS := ["is_on_floor", "is_on_wall", "is_on_ceiling", "is_on_floor_only",
	"is_on_wall_only", "is_on_ceiling_only", "get_floor_normal", "get_wall_normal", "get_platform_velocity"]
const _WHEEL_READS := ["is_in_contact", "get_skidinfo", "get_rpm", "get_contact_body", "get_contact_point", "get_contact_normal"]
const _CAR_READS := ["engine_force", "steering", "brake"]
const _RAY_READS := ["is_colliding", "get_collision_point", "get_collision_normal", "get_collider"]


# Follow only named, typed receivers. A native CharacterBody or an unknown Variant may be ordinary Godot physics.
func _check_physics_read(cls: String, tokens: Array, at: int, names: Dictionary, inner: Dictionary) -> void:
	var t: Dictionary = tokens[at]
	var wheel: bool = t.text in _WHEEL_READS
	var ray: bool = t.text in _RAY_READS
	var contact: bool = wheel or ray or t.text in _CONTACT_READS
	if at + 1 >= tokens.size() or (contact and tokens[at + 1].text != "("):
		return
	var end := at + 1
	while end + 1 < tokens.size() and tokens[end].text == "." and tokens[end + 1].k == "ident":
		end += 2
	if end < tokens.size() and tokens[end].text in _ctx_script._VIEW_ASSIGN_OPS:
		return
	var first := at
	while first >= 2 and tokens[first - 1].text == ".":
		first -= 2
	if first > 0 and tokens[first - 1].text in ["$", "%", "func", "var", "const", "for"]:
		return
	var root: String = tokens[first].text
	if first >= 2 and root == ")" and tokens[first - 2].text == "as":
		cls = tokens[first - 1].text
		first += 2
	elif first < at and root == "self":
		first += 2
	elif inner.has(root) or names.has(root):
		cls = inner.get(root, names.get(root, ""))
		first += 2
	var held := ""   # the simulated class whose field reaches it
	while first < at:
		var field: String = tokens[first].text
		var table := "local_fields" if field.begins_with("_") else "fields"
		var owner := declaring(cls, table, field)
		if owner == "":
			return
		held = cls if table == "fields" or not ray and not PurrLowerBelt.FIELDS.has(t.text) else ""   # (a `_` field's ray or belt is this machine's)
		cls = _classes[owner][table][field].type
		first += 2
	var base: String = _classes[cls].base if _classes.has(cls) else cls
	if ray:
		if cls in PurrLowerRay.TYPES and held != "":   # One no simulated node holds is this machine's own
			_error(t.line, t.col, "PGD0115", "`%s` asks Godot's own RayCast here, which meets this machine's copies. Save what the match's met in a simulated field in the tick (`sample = %s.%s()`) and read that field here." % [
				t.text, tokens[at - 2].text, t.text])
		return
	if wheel or (cls == "VehicleWheel3D" and t.text in _CAR_READS):
		if cls != "VehicleWheel3D" or held == "":   # A wheel no simulated node holds may be a plain car's
			return
		_error(t.line, t.col, "PGD0115", "`%s` asks Godot's own wheel here, which the match doesn't turn. Save the match's value in a simulated field in the tick (`sample = %s`) and read that field here." % [
			t.text, "%s.%s%s" % [tokens[at - 2].text, t.text, "()" if wheel else ""]])
		return
	if t.text in _CAR_READS:
		if base == PurrLowerVehicle.BASE:
			_error(t.line, t.col, "PGD0115", "`%s` of a simulated car is the match's, and this machine's node doesn't have it. Save it in a simulated field in the tick (`sample = %s`) and read that field here." % [t.text, t.text])
		return
	if PurrLowerBelt.FIELDS.has(t.text):
		if base not in PurrLowerBelt.BODIES or held == "" and not _classes.has(cls):   # One no simulated node holds is this machine's own
			return
	elif contact or t.text == "velocity":
		if base not in ["SimulatedCharacterBody2D", "SimulatedCharacterBody3D"]:
			return
	elif base != "SimulatedRigidBody2D" and base not in RIGID_3D:
		return
	var sample := "after move_and_slide() (`sample = %s()`)" % t.text if contact else "(`sample = %s`)" % t.text
	_error(t.line, t.col, "PGD0115", "`%s` reads Godot's local physics here. Save the match value in a simulated field in the tick %s and read that field here." % [t.text, sample])


# `heard`: whether the match calls the function, with nodes of its own (a handler with `@local`, a view call)
# `players`: its parameters that are handed what a player's place holds (PurrLowerNobody.handed)
func _check_view_access(cls: String, tokens: Array, called_local := false, heard := false, players := {}) -> void:
	var made = null   # made_here, once a node is freed
	var names := {}
	var scopes := []
	var inner := {}    # loop variables and lambda parameters belong to the following block
	var i := _view_parameters(tokens, 0, names) if cls != "" else 0
	while i < tokens.size():
		var t: Dictionary = tokens[i]
		i += 1
		if t.k == "ident" and _found_changes == null and not tokens[i - 2].text in ["var", "const", "for", "func"]:
			nobody.compared(self, cls, tokens, i - 1, [names, inner], players)
		if t.k == "indent":
			scopes.append(names)
			names = names.duplicate()
			names.merge(inner, true)
			inner = {}
		elif t.k == "dedent" and not scopes.is_empty():
			names = scopes.pop_back()
		elif t.k == "newline" and (i == tokens.size() or tokens[i].k != "indent"):
			inner = {}
		elif t.k == "kw" and t.text in ["var", "const", "for"] and i < tokens.size() and tokens[i].k == "ident":
			var scope: Dictionary = inner if t.text == "for" else names
			nobody.names(self, cls, tokens, i, t.text == "for", [names, inner], players)
			scope[tokens[i].text] = _view_type(tokens, i)
			# A common HUD reference is `var player := get_node("Player") as Player`.
			if i + 1 < tokens.size() and tokens[i + 1].text == ":=":
				var stop := i + 2
				while stop < tokens.size() and tokens[stop].k != "newline" and tokens[stop].text != ";":
					stop += 1
				if stop >= i + 4 and tokens[stop - 2].text == "as" and tokens[stop - 1].k == "ident":
					scope[tokens[i].text] = tokens[stop - 1].text
		elif t.k == "kw" and t.text == "func" and i < tokens.size() and tokens[i].text == "(":
			i = _view_parameters(tokens, i, inner)
		elif cls == "" and t.k == "kw" and t.text == "func" and i + 1 < tokens.size() and tokens[i + 1].text == "(":
			i = _view_parameters(tokens, i + 1, inner)
		elif _found_changes == null and not called_local and t.k == "ident" and t.text in FREES and i < tokens.size() and tokens[i].text == "(":
			if made == null:
				made = made_here(tokens, heard)
			var whose := freed(cls, tokens, i - 1, names, inner, made)
			if whose != "":
				_error(t.line, t.col, "PGD0099", "`%s` would only free this machine's copy of %s, and the match brings it back. Free it in a simulated handler, or send a command that does." % [t.text, whose])
		elif _found_changes != null and t.k == "ident" and t.text in PurrLowerSides.CHANGES and i < tokens.size() and tokens[i].text == "(":
			if _receiver(cls, tokens, i - 1, names, inner) != "":
				_found_changes.append({"does": "calls `%s`" % t.text, "line": t.line})
		elif _found_changes != null and t.k == "ident" and t.text in ["view", "view_verified", "snap", "finish"] and i > 2 and tokens[i - 2].text == "." \
				and tokens[i - 3].text == ("Match" if t.text == "finish" else "Simulated"):
			_found_changes.append({"does": "calls `%s.%s`" % [tokens[i - 3].text, t.text], "line": t.line})
			if t.text != "finish" and t.text != "snap":   # what a view shows is this machine's: read past it
				var depth := 0
				while i < tokens.size():
					depth += 1 if tokens[i].text == "(" and tokens[i].k == "op" else -1 if tokens[i].text == ")" and tokens[i].k == "op" else 0
					i += 1
					if depth <= 0:
						break
		elif _found_changes == null and not called_local and t.k == "ident" and sides.names.has(t.text):
			_check_view_call(cls, tokens, i - 1, names, inner)
		elif _found_changes == null and t.k == "ident" and (t.text in _CONTACT_READS or t.text in _WHEEL_READS or t.text in _CAR_READS or t.text in _RAY_READS or t.text in ["velocity", "linear_velocity", "angular_velocity"] or belts and PurrLowerBelt.FIELDS.has(t.text)):
			_check_physics_read(cls, tokens, i - 1, names, inner)
		elif not called_local and cls != "" and t.k == "op" and (t.text in _ctx_script._VIEW_ASSIGN_OPS or t.text == "**="):
			_check_view_target(cls, tokens, i - 2, names, inner)
		elif not called_local and cls != "" and t.k == "ident" and t.text in MUTATING_METHODS and i > 2 and tokens[i - 2].text == "." \
				and i < tokens.size() and tokens[i].text == "(":
			_check_view_target(cls, tokens, i - 3, names, inner, true)


# The simulated class of what the word at `at` is asked of: the script's own where it stands alone, and "" for what isn't one
# or can't be told
func _receiver(cls: String, tokens: Array, at: int, names: Dictionary, inner: Dictionary) -> String:
	if at > 0 and (tokens[at - 1].k == "kw" or tokens[at - 1].text in ["$", "%"]) and tokens[at - 1].text in ["func", "var", "const", "for", "signal", "$", "%"]:
		return ""
	if at == 0 or tokens[at - 1].text != ".":
		return "" if names.has(tokens[at].text) or inner.has(tokens[at].text) else cls
	var first := at
	while first >= 2 and tokens[first - 1].text == ".":
		first -= 2
	var root: String = tokens[first].text
	if root == ")" and first >= 2 and tokens[first - 2].text == "as":   # (node as Player).hurt()
		cls = tokens[first - 1].text
	elif inner.has(root) or names.has(root):
		cls = inner.get(root, names.get(root, ""))
	elif _classes.has(root):
		cls = root
	elif root != "self":
		first -= 2
	first += 2
	while first < at:
		var field: String = tokens[first].text
		var table := "local_fields" if field.begins_with("_") else "fields"
		var owner := declaring(cls, table, field)
		if owner == "":
			return ""
		cls = _classes[owner][table][field].type
		first += 2
	return cls if _classes.has(cls) else ""


## Godot's own ways to free a node
const FREES := ["queue_free", "free"]


## The names in this machine's code (`tokens`) of nodes it made itself, a preview to free as it likes: `var ghost :=
## crate.instantiate() as Crate`. What calls a function that isn't `heard` may hand it one, so its parameters are too
func made_here(tokens: Array, heard: bool) -> Dictionary:
	var made := {}
	for i in tokens.size():
		var t: Dictionary = tokens[i]
		if not heard and (i == 0 or t.k == "kw" and t.text == "func"):
			_view_parameters(tokens, i, made)
		if t.k == "ident" and t.text in ["instantiate", "new", "duplicate"] and i + 1 < tokens.size() and tokens[i + 1].text == "(":
			var first := i
			while first > 0 and not tokens[first - 1].k in ["newline", "indent", "dedent"] and tokens[first - 1].text != ";":
				first -= 1
			while first < i and (tokens[first].k != "ident" or tokens[first - 1].text == "@"):
				first += 1
			made[tokens[first].text] = true
	return made


## Which of the match's nodes the `queue_free` at `at` is called on, in words, "" for none: one this machine's code made
## (`made`) or keeps in a `_` field is its own
func freed(cls: String, tokens: Array, at: int, names: Dictionary, inner: Dictionary, made: Dictionary) -> String:
	if _receiver(cls, tokens, at, names, inner) == "":
		return ""
	var first := at
	while first >= 2 and tokens[first - 1].text == ".":
		first -= 2
	var path := PackedStringArray()
	for i in range(first, at, 2):
		if tokens[i].k != "ident" and tokens[i].text != "self" or tokens[i].text.begins_with("_"):
			return ""
		path.append(tokens[i].text)
	if path.is_empty() or path.size() == 1 and path[0] == "self":
		return "this node"
	return "" if made.has(path[0]) else "`%s`" % ".".join(path)


# A function that changes the match, called in this machine's code or handed on to be called there (`pressed.connect(refill)`)
func _check_view_call(cls: String, tokens: Array, at: int, names: Dictionary, inner: Dictionary) -> void:
	var t: Dictionary = tokens[at]
	var next: String = tokens[at + 1].text if at + 1 < tokens.size() else ""
	var of := _receiver(cls, tokens, at, names, inner)
	if of == "" or next in _ctx_script._VIEW_ASSIGN_OPS or next == ":":
		return
	var run := nearest_run(of, t.text)
	if run.is_empty() or declaring(of, "fields", t.text) != "":
		return
	if next != "(":
		# Named to the simulation, which calls it itself: `Simulated.on(tick, move)`, `Simulated.send_command(reset, [])`
		var first := at
		while first > 0 and not tokens[first - 1].k in ["newline", "indent", "dedent"]:
			first -= 1
		if tokens.slice(first, at).any(func(one: Dictionary) -> bool: return one.k == "ident" and one.text == "Simulated"):
			return
	var change := sides.changes(self, "%s.%s" % [run[0], t.text])
	if change.is_empty():
		return
	var sent: bool = _classes[run[0]].cmd_names.has(t.text)
	if sent and next in [",", ")"] and _handed_to_own(tokens, at):
		return   # a function of the project's sends it, `send_later(thing.add, [1])`
	_error(t.line, t.col, "PGD0099", "`%s` %s (%s), and this code is this machine's. %s" % [t.text, change.does, sides.where(change, _file),
		"Send it: `Simulated.send_command(%s, [...])`." % t.text if sent else "Call it from a simulated handler, or send a command that does."])


# Whether the name at `at` is an argument of a function the project itself has, and not of one of Godot's, which would run
# it: `pressed.connect(refill)`, `tween.tween_callback(refill)`
func _handed_to_own(tokens: Array, at: int) -> bool:
	var depth := 0
	var i := at - 1
	while i > 0 and not (depth == 0 and tokens[i].k == "op" and tokens[i].text in ["(", "[", "{"]):
		if tokens[i].k in ["newline", "indent", "dedent"]:
			return false
		if tokens[i].k == "op":
			depth += int(tokens[i].text in [")", "]", "}"]) - int(tokens[i].text in ["(", "[", "{"])
		i -= 1
	if i <= 0 or tokens[i].text != "(" or tokens[i - 1].k != "ident":
		return false
	var called: String = tokens[i - 1].text
	for j in range(1, tokens.size()):
		if tokens[j].text == called and tokens[j - 1].k == "kw" and tokens[j - 1].text == "func":
			return true
	var declared := RegEx.create_from_string("(?m)^[ \\t]*(static[ \\t]+)?func[ \\t]+%s[ \\t]*\\(" % called)
	return not functions_named(called).is_empty() \
		or plain_scripts.any(func(script: Dictionary) -> bool: return declared.search(script.text) != null)


# Walk back from an assignment, skipping subscripts. Require a statement boundary so a declaration, a parameter
# default or a dictionary literal such as {hp = 5} cannot be mistaken for an assignment to the node. `called`: a call
# that changes a list where it is, `items.append(x)`, which may be anywhere in a line.
func _check_view_target(cls: String, tokens: Array, end: int, names: Dictionary, inner: Dictionary, called := false) -> void:
	var path := PackedStringArray()
	var i := end
	while i >= 0:
		if tokens[i].k == "op" and tokens[i].text == "]":
			var depth := 1
			i -= 1
			while i >= 0 and depth > 0:
				if tokens[i].k == "op":
					if tokens[i].text == "[":
						depth -= 1
					elif tokens[i].text == "]":
						depth += 1
				i -= 1
			continue
		if tokens[i].k != "ident" and tokens[i].text != "self":
			return
		path.append(tokens[i].text)
		i -= 1
		if i < 0 or tokens[i].text != ".":
			break
		i -= 1
	if path.is_empty() or i < 0 or not called and not tokens[i].k in ["newline", "indent", "dedent"] and tokens[i].text != ":":
		return
	path.reverse()
	if _view_state(cls, path, names, inner, called):
		var at: Dictionary = tokens[i + 1]
		if _found_changes != null:
			_found_changes.append({"does": "changes `%s`" % ".".join(path), "line": at.line})
			return
		var found := "" if called else PurrLowerNode.assigned_at(tokens, end + 1)
		if found != "" and path.size() == 1:   # `_ready` finds a node, as scripts of Godot do
			_error(at.line, at.col, "PGD0099", "`%s` is the match's, so this machine's code can't set it. %s" % [path[0],
				"Move this line to a function with `#@on(spawned)` above it." if found.contains("current_scene")
				else "Find the node where the field is declared: `@onready var %s: %s = %s`." % [path[0], _classes.get(cls, {}).get("fields", {}).get(path[0], {}).get("type", "Node3D"), found]])
			return
		_error(at.line, at.col, "PGD0099", "Change `%s` in a simulated handler or send a command. Views can only read match state." % ".".join(path))


# `called`: whether it's a list, a dictionary or another value of the match's that a call changes, and not a node, whose
# method of that name is its own
func _view_state(cls: String, path: PackedStringArray, names: Dictionary, inner: Dictionary, called := false) -> bool:
	var first := path[0]
	var start := 0
	var value := func(of: String, table: String, field: String) -> bool:
		var type: String = _classes[of][table][field].type
		return not called or type != "" and not (_classes.has(type) or BASES.has(type) or type in NODE_TYPES)
	if first == "self":
		start = 1
	elif inner.has(first) or names.has(first):
		cls = inner.get(first, names.get(first, ""))
		start = 1
	elif first == "Match":
		return path.size() > 1 and not called
	elif _classes.has(first):
		var of := declaring(first, "statics", path[1]) if path.size() > 1 else ""
		return of != "" and value.call(of, "statics", path[1])
	for j in range(start, path.size()):
		var field := path[j]
		var base: String = _classes[cls].base if _classes.has(cls) else cls
		var placed: bool = field in ["position", "global_position", "transform", "global_transform", "basis", "global_basis",
				"quaternion", "rotation", "global_rotation", "rotation_degrees", "global_rotation_degrees", "scale", "global_scale"]
		if not BASES.has(base):
			# A node of Godot's own that a simulated field holds: its place is the match's, and a wheel's settings, but not
			# how it looks
			if PurrLowerShape.SHAPES.has(base):
				return j > start and PurrLowerShape.SIZES.has(field)
			return base in NODE_TYPES and j > start and (placed or (base in PurrLowerBelt.BODIES and PurrLowerBelt.FIELDS.has(field)) or (base in PurrLowerShape.TYPES and field in ["disabled", "shape"]) or (base in PurrLowerRay.TYPES and PurrLowerRay.SETTINGS.has(field)) or (base in PurrLowerObstacle.TYPES and PurrLowerObstacle._of(base).has(field)) or (base == PurrLowerTiles.LAYER and field in PurrLowerTiles.SETTINGS) or (base == "VehicleWheel3D" and \
				[PurrLowerVehicle.SAID, PurrLowerVehicle.TAKES, PurrLowerVehicle.SETTINGS].any(func(names: Dictionary) -> bool: return names.has(field))))
		if field == "owner_id" or (base != "SimulatedComponent" and placed):
			return true
		if base == PurrLowerVehicle.BASE and PurrLowerVehicle.SAID.has(field):
			return true
		if BASES[base] != "" and (field in ["linear_velocity", "angular_velocity", "velocity", "collision_layer", "collision_mask", "monitoring", "rewind"] or PurrLowerBelt.FIELDS.has(field)):
			return true
		var kind := "local_fields" if field.begins_with("_") else "fields"
		var owner := declaring(cls, kind, field)
		if owner == "":
			owner = declaring(cls, "statics", field)
			return owner != "" and value.call(owner, "statics", field)
		var type: String = _classes[owner][kind][field].type
		# A `_` field's node of Godot's own is this machine's, not the match's
		if j == path.size() - 1 or not (_classes.has(type) or BASES.has(type) or (kind == "fields" and (type in NODE_TYPES or PurrLowerShape.SHAPES.has(type)))):
			return kind == "fields" and value.call(owner, kind, field)
		cls = type
	return false


# The scenes simulated code changes to: each one's nodes, filled as the main scene's are
# when the match loads it, and the change, sent to the world and done at the end of the tick: every scene the match has
# goes, the new one comes, a fresh copy, and each player joins it again (Scene.JoinAgain), so a spawner that gave each
# player a body gives them one there. What isn't in a scene (a node code made in no scene's code) stays.
func _levels() -> void:
	if not levels_used:
		return
	_main_level()
	if levels_packed:
		for sc in scenes.duplicate():
			if not sc.get("found", false):
				level_of(sc.path)
	levels[0].nodes = nodes
	levels[0].components = components
	for k in range(1, levels.size()):
		_level_file = levels[k].path
		_scene(levels[k].scene, k)
	_level_file = ""
	var packed := PackedStringArray()
	if levels_packed:
		for i in scenes.size():
			if _level_index.has(scenes[i].path):
				packed.append("        if (scene == %d) return %d;\n" % [i, _level_index[scenes[i].path]])
	if menu:
		_emit(menu_code(levels.size()), "", 0)
	_emit(levels_code(levels.map(func(l: Dictionary) -> String: return l.path), levels_named, levels_packed, packed, _has_built, "Main" if levels_joined else ""), "", 0)


# The host supplies the level before the first tick. Guests see it in the ordinary scene snapshot.
# The first level receives the ordinary PlayerJoined event. SceneLoads.To would also
# rejoin players, spawning the host twice.
const MENU_PARAMS := ", mut GodotOpening opening, mut SceneLoads.Scenes scenes"
const MENU_START := """    opening.began = true;
    scenes.current = opening.level > 0 ? opening.level : 1;
    scenes.Beside(scenes.current);"""


static func menu_code(count: int) -> String:
	return """
singleton GodotOpening
{
    [Number("SceneLoads")] int level;
    bool began;
}
namespace Godot.Levels
{
    command(int level) Begin(mut SceneLoads.Scenes scenes, mut GodotOpening opening, PlayerID sender)
    {
        if (opening.began || level < 1 || level >= %d || !scenes.Starts(sender)) return;
        opening.level = level;
    }
}
""" % count


## What the engine's names of its scenes are to the match, shared by both languages' builds (a C# game's too:
## PurrBuildCSharp): Godot.Levels, which gives SceneLoads (purrc's own: it opens the
## scene, keeps which the match has and has each player join it again) the number of the scene code names. `paths`: the
## levels by number, the main scene first; `named` and `packed` whether code changes to a path or a PackedScene worked out
## as the game runs, `packed_cases` the lines of OfScene (`if (scene == <PackedScene's number>) return <level>;`, by the prefab it is
## in a C# game, `csharp`); `built`
## whether the main scene's fill keeps GodotBuilt; `joined` the main scene's name in the match, where code adds nodes to the
## current scene that may be in none, "" for a game that doesn't
static func levels_code(paths: Array, named: bool, packed: bool, packed_cases: PackedStringArray, built: bool, joined := "", csharp := false) -> String:
	var parts := PackedStringArray()
	if named:
		var lines := PackedStringArray()
		for k in paths.size():
			lines.append("        if (path == \"%s\") return %d;" % [_escape_str(paths[k]), k])
		parts.append("    int Numbered(string path)\n    {\n%s\n        return -1;\n    }\n\n    void Named(string path)\n    {\n        var level = Numbered(path);\n        if (level < 0)\n        {\n            Debug.Log(\"Purr: can't change to \" + path + \": the build has no scene of the match there. Save the scene with a simulated node in it, or name the scene in a %s of simulated code, and build again\");\n            return;\n        }\n        SceneLoads.To(level);\n    }" % ["\n".join(lines), "ChangeSceneToFile" if csharp else "change_scene_to_file"])
	if packed:
		parts.append("    int OfScene(%s scene)\n    {\n%s        return -1;\n    }\n\n    void Packed(%s scene)\n    {\n        var level = OfScene(scene);\n        if (level < 0)\n        {\n            Debug.Log(\"Purr: %s was given no scene: set the PackedScene in the Inspector\");\n            return;\n        }\n        SceneLoads.To(level);\n    }"
			% ["Prefab" if csharp else "int", "".join(packed_cases), "Prefab" if csharp else "int", "ChangeSceneToPacked" if csharp else "change_scene_to_packed"])
	# What simulated code reads of the scene the match has: get_tree().current_scene's scene_file_path and name
	var path_lines := PackedStringArray()
	var name_lines := PackedStringArray()
	for k in paths.size():
		path_lines.append("        if (scenes.current == %d) return \"%s\";" % [k, _escape_str(paths[k])])
		name_lines.append("        if (scenes.current == %d) return \"%s\";" % [k, _escape_str(scene_root_name(paths[k]))])
	parts.append("    // get_tree().current_scene.scene_file_path and .name of simulated code: the scene the match has\n    string ScenePath(SceneLoads.Scenes scenes)\n    {\n%s\n        return \"\";\n    }\n\n    string SceneName(SceneLoads.Scenes scenes)\n    {\n%s\n        return \"\";\n    }" % ["\n".join(path_lines), "\n".join(name_lines)])
	if joined != "":
		parts.append("""    // get_tree().current_scene.add_child(node): the node is that scene's, and goes with it, though what makes it was kept from
    // another and is in none
    void Join(Entity node, SceneLoads.Scenes scenes)
    {
        if (!scenes.loaded.Has(scenes.current)) return;
        Scene.Move(node, scenes.loaded[scenes.current]);
        node.SetParent(default);
    }

    event(EarlySpawned) Begun(with %s, mut SceneLoads.Scenes scenes) { if (!scenes.loaded.Has(0)) scenes.loaded[0] = this; }""".replace("\r", "") % joined)
	if built:
		parts.append("    [After(SceneLoads.Opens)] event(SceneLoads.Open) Opened(SceneLoads.Scenes scenes, mut GodotBuilt built)\n    {\n        if (scenes.current != 0) built.nodes = 0; // the main scene's nodes aren't there for a build while the game plays to fix\n    }")
	return "\n// The scenes simulated code changes to, as Godot names them, by their numbers in SceneLoads (0: the main scene)\nnamespace Godot.Levels\n{\n%s\n}" % "\n\n".join(parts)


## The name of a scene's root node, which Godot's `current_scene.name` is: as the scene file has it, or the file's name
## in PascalCase where there's no scene there to read (Godot's own name for a new scene's root)
static func scene_root_name(path: String) -> String:
	if path != "" and ResourceLoader.exists(path):
		var packed := load(path) as PackedScene
		if packed != null and packed.get_state().get_node_count() > 0:
			return str(packed.get_state().get_node_name(0))
	return path.get_file().get_basename().to_pascal_case()


## The project's main scene by its res:// path, which a running scene is known by (the editor's Set as Main Scene saves
## a uid://); as the setting has it where the project doesn't know the uid
static func main_scene_path() -> String:
	var path := str(ProjectSettings.get_setting("application/run/main_scene", ""))
	if path.begins_with("uid://"):
		var uid := ResourceUID.text_to_id(path)
		if ResourceUID.has_id(uid):
			return ResourceUID.get_id_path(uid)
	return path


## The scene a problem of a scene's node is in: the level being filled, or the main scene
func _scene_file() -> String:
	return _level_file if _level_file != "" else (main_scene if main_scene != "" else main_scene_path())


## The number of a scene simulated code changes to, by its res:// path (the main scene is 0), read the first time it's
## named; -1 after saying what's wrong where it's named
func level_of(path: String, line := 0, col := 1) -> int:
	levels_used = true
	_main_level()
	if _level_index.has(path):
		return _level_index[path]
	if not (path.ends_with(".tscn") or path.ends_with(".scn")):
		_error(line, col, "PGD0113", "`%s` isn't a scene: change to a scene file, `get_tree().change_scene_to_file(\"res://level_2.tscn\")`." % path)
		return -1
	var found = level_reader.call(path) if level_reader.is_valid() else []
	if found == null:
		_error(line, col, "PGD0113", "There's no scene at `%s` to change to. Save the scene there, or name a scene the project has (paths start with res:// and keep the file's case)." % path)
		return -1
	var k := levels.size()
	_level_index[path] = k
	levels.append({"path": path, "scene": found, "nodes": [], "components": []})
	return k


func _main_level() -> void:
	if not levels.is_empty():
		return
	var main := _scene_file()
	_level_index[main] = 0
	levels.append({"path": main, "scene": [], "nodes": [], "components": []})


## The class, or the ancestor, whose code keeps its node when the scene changes: its entry in keeps, {} for none
func keeper(cls: String) -> Dictionary:
	if keeps.has(cls):
		return keeps[cls]
	for anc in _classes.get(cls, {}).get("chain", []):
		if keeps.has(anc):
			return keeps[anc]
	return {}


## Keeps the first line of `cls`'s code, or of another's, that has the own place of a node of `cls`
func note_place(cls: String, at: Dictionary, file: String, asked := false) -> void:
	if not _place_lines.has(cls):
		_place_lines[cls] = {"file": _file if _file != "" else file, "line": at.get("line", 0), "col": at.get("col", 1)}
	if asked:
		_place_asked[cls] = true


# A physics body whose script is a plain node's (`extends SimulatedIdentity`) and has its place in simulated code: that
# place is a Transform's, and this node's is its body's, so the code would never run for it. An error where the code has
# it, naming the node and what to extend; and one of a simulated script on a joint or a car's wheel, which has none
func _on_a_body(n: Dictionary, scene_file: String) -> void:
	var cls: String = n.get("class", "")
	var body: Dictionary = n.get("body", {})
	if n.has("lost"):
		var here := _file
		_file = scene_file
		_error(0, 0, "PGD0120", n.lost)
		_file = here
	if not _classes.has(cls) or BASES[_classes[cls].base] != "" or body.is_empty():
		return
	for c: String in _classes[cls].chain:
		if not _place_asked.has(c):
			continue
		var at: Dictionary = _place_lines.get(c, {"file": _classes.get(c, {}).get("file", ""), "line": 0, "col": 0})
		var native: String = body.get("native_class", "")
		var own := "Simulated" + native
		var first: String = _classes[cls].chain[0]   # what extends the simulated base itself
		var fix := "Make %s extend %s instead of %s." % [first, own, _classes[cls].base]
		if not BASES.has(own) and not (static_bases and native.begins_with("StaticBody")):
			var moved: String = "AnimatableBody2D" if n.get("flat", false) else "AnimatableBody3D"
			fix = "Change the node to an %s and make %s extend Simulated%s." % [moved, first, moved]
		var was := _file
		_file = at.file
		_error(at.line, at.col, "PGD0120", "This is the place of a plain node, and %s in %s, which has %s, is a %s: the match keeps its place in its body, which this code never reaches. %s" % [
			"the root" if n.get("path", ".") == "." else n.path, scene_file, cls, native, fix])
		_file = was
		return


# A node of a scene whose code keeps it when the scene changes, where the scene file shows it isn't at the top: an error
# naming the node, the node at the top it's under, the line that keeps it and the fix (an error, as
# Unity's DontDestroyOnLoad of an object under another is). `top`: the node it's under at its scene's top, "" for a
# scene code instantiates, whose root it is under
func _keeps_nested(n: Dictionary, scene_file: String, instanced := false) -> void:
	var cls: String = n.get("class", "")
	var k := keeper(cls)
	if k.is_empty():
		return
	var path: String = n.get("path", "")
	var was := _file
	_file = scene_file
	if path == "." and not instanced:
		_error(0, 0, "PGD0114", "%s is its scene's root, which a scene change frees with the scene, so the `%s` of %s (%s:%d) can't keep it. Keep a node at the top of the scene, a child of its root." % [path, keep_call, cls, k.file, k.line])
	elif instanced or path.contains("/"):
		var top := "this scene's root" if instanced else path.get_slice("/", 0)
		_error(0, 0, "PGD0114", "%s has %s, whose code keeps it with `%s` (%s:%d), but it isn't at the top of its scene: it is under %s. Only a node at the top of its scene is kept when the scene changes. Keep %s instead, or make %s a child of the scene's root." % [
			path, cls, keep_call, k.file, k.line, top, "the root" if instanced else top, path.get_file()])
	_file = was


func _scene(scene: Array, level := 0) -> void:
	var scene_file: String = levels[level].path if level > 0 else _scene_file()
	PurrLowerVehicle.link(self, scene, scene_file)
	PurrLowerShape.link(self, scene, scene_file, true)
	PurrLowerNode.link(self, scene, scene_file)
	PurrLowerRay.link(self, scene, scene_file)
	tiles.settle(scene, scene_file)
	_unlike_godot(PurrLowerCarried.settle(scene, {}, moves, _classes_on, _links_on), scene_file)
	navigation.settle(scene_file, scene)
	for n in scene:
		_keeps_nested(n, scene_file)
		_on_a_body(n, scene_file)
		_check_unresolved_links(n, scene_file)
	var main := level == 0
	var params := "with Main"
	if physics and main:
		params += ", mut %s.Physics physics" % box()
	if main and scene.any(func(n): return not n.has("joint")):
		params += ", mut GodotBuilt built"
		_has_built = true
	if physics and flat and main:
		_emit("\n" + PurrLowerScene.pixels(self), "", 0)
	_emit("" if main else "\n" + PurrLowerScene.level(level, levels[level].path), "", 0)
	if main and menu:
		params += MENU_PARAMS
	if not reached_from_scene.is_empty():
		params += ", mut %s reached" % PurrLowerNode.REACHED
	var head := _out.size()
	_emit("%s\n{" % ("event(EarlySpawned) FillMain(%s)" % params if main else PurrLowerScene.level_fill(level, not reached_from_scene.is_empty())), "", 0)
	for line: String in PurrLowerNode.begin(self):
		_emit("    " + line, "", 0)
	if main and menu:
		_emit(MENU_START, "", 0)
	elif levels_used:
		_emit("    " + PurrLowerScene.stands_for(level), "", 0)
	for line in PurrLowerScene.walked(self, scene_file):
		_emit("    " + line, "", 0)
	if physics and main:
		for line in PurrLowerScene.world(self, gravity_2d if flat else gravity, top_spin):
			_emit("    " + line, "", 0)
	var shown: Array = nodes if main else levels[level].nodes
	var comps_shown: Array = components if main else levels[level].components
	var at := {}   # a shown node's path: its place in `shown`
	var number := func(path: String) -> int: return _node_id(path if main else "%s::%s" % [levels[level].path, path])
	for n: Dictionary in scene:
		if not n.has("joint"):
			n["id"] = number.call(n.path)
	for line in PurrLowerScene.lines(self, scene, {
		"held": func(n: Dictionary) -> bool: return _held(n),
		"values": func(n: Dictionary) -> Array: return _own_values(n) + _component_values(n, comps_shown, {"owner_id": n.id}),
		"node_of": func(n: Dictionary) -> String:
			if _still(n):
				return "GodotFixed { node = %d }" % n.id if main else ""   # not shown: there for Godot_Refill to find
			at[n.path] = shown.size()
			shown.append(_scaled({"path": n.path, "class": PurrLowerObstacle.shown_as(navigation, n), "parent": at.get(PurrLowerCarried.up(n), -1), "id": n.id}, n))
			return "GodotSource { node = %d }" % n.id,
		"shape_of": func(path: String) -> String:
			if path == "":
				return ""
			var id: int = number.call(path)
			shown.append({"path": path, "class": "Godot.CollisionShape", "parent": -1, "id": id})
			if main:
				_listed.append({"id": id, "lines": []})
			return "GodotSource { node = %d }" % id,
		"fields": func(n: Dictionary) -> Array: return _linked(n) + ([n.path] if n.has("sought") else []),
		"links": func(n: Dictionary, names: Dictionary) -> Array: return _links(n, names) + PurrLowerNode.put(self, n, names[n.path]),
		"joint": func(j: Dictionary, bodies: Dictionary, world: String) -> Array: return _joint(j, bodies, world),
		# One a build while the game plays adds is spawned then, where it's alone: no parent, nothing under it, no joint
		"done": func(n: Dictionary, its: Array, alone: bool) -> void:
			if main:
				_listed.append({"id": n.id, "lines": its if alone else [], "reached": PurrLowerNode.put(self, n, "row.entity")}),
	}):
		_emit("    " + line, "", 0)
	for one: Dictionary in shown:   # what each number stands for, over the fill
		_out.insert(head, PurrLowerScene.numbered_node(one.id, one.path, "" if main else levels[level].path))
		_from.insert(head, {"file": "", "line": 0})
		head += 1
	if params.contains("GodotBuilt"):
		_emit("    built.nodes = %d;" % _listed_hash(), "", 0)
		_emit("}", "", 0)
		_refill()
	else:
		_emit("}", "", 0)


# Whether the match has a scene's node (what it can't have of it is said), `scene` the one code makes that it is in
func _held(n: Dictionary, scene := "") -> bool:
	if n.has("wheel"):
		return true
	return _shapes_held(n, scene) and (n.get("class", "") == "" or _classes.has(n["class"]))


# The components of a node's own class and its bases'
func _own_values(n: Dictionary) -> Array:
	return [] if n.get("class", "") == "" else _chain_values(n["class"], n, n.get("animator", {}))


# The names of the simulated classes a node has: its own, its SimulatedComponent children's, and their bases'
func _classes_on(n: Dictionary) -> Array:
	var out := []
	for holder: Dictionary in [n] + n.get("components", []):
		out.append_array(_classes.get(holder.get("class", ""), {}).get("chain", []))
	return out


# What the fields of a node's classes are set to: {"<Class>.<field>": the paths of the nodes}. Those the match has, as a `_`
# field's is this machine's
func _links_on(n: Dictionary) -> Dictionary:
	var out := {}
	for holder: Dictionary in [n] + n.get("components", []):
		var links: Dictionary = holder.get("links", {})
		for name: String in links:
			for c: String in _classes.get(holder.get("class", ""), {}).get("chain", []).filter(func(c: String) -> bool: return _links_in(c, name)):
				out.get_or_add("%s.%s" % [c, name], []).append_array((links[name] if links[name] is Array else [links[name]]).filter(func(p: String) -> bool: return p != ""))
	return out


# Whether a node is scenery, which nothing moves but a node above it and no code of the match's is on: the runner has
# nothing to show of it
static func _still(n: Dictionary) -> bool:
	return not n.has("wheel") and not n.has("sought") and not n.has("moved") and not n.has("spawner") and not PurrBuildTiles.has(n) and n.get("class", "") == "" and n.get("components", []).is_empty() and n.body.get("type", "") == "Static"


# The components of a node's SimulatedComponent children, which go on its entity, with the Inspector's values; each is
# listed in `shown` for the runner, with `whose` its entity is
func _component_values(n: Dictionary, shown: Array, whose: Dictionary) -> Array:
	var out := []
	for comp in n.get("components", []):
		var cls: String = comp.get("class", "")
		if _classes.has(cls):
			out.append_array(_chain_values(cls, comp))
			shown.append({"path": comp.path, "class": cls}.merged(whose))
	return out


static func unresolved_link_message(owner: String, name: String, path: String, target: String) -> String:
	return "`%s.%s` on %s has NodePath(\"%s\") but Godot loaded it as null. Reassign the node in the Inspector, or check the path and include `%s` in the node header's `node_paths`." % [owner, name, path, target, name]


func _check_unresolved_links(n: Dictionary, scene_file: String) -> void:
	for holder in [n] + n.get("components", []):
		for name in holder.get("unresolved_links", {}):
			var owner := declaring(holder.get("class", ""), "fields", name)
			if owner == "":
				continue
			var field: Dictionary = _classes[owner].fields[name]
			if not field.get("export", false) or _purr_type(field.type, owner) != "Entity":
				continue
			var was := _file
			_file = scene_file
			_error(0, 0, "PGD0106", unresolved_link_message(owner, name, holder.path, holder.unresolved_links[name]))
			_file = was


# The paths of them all
func _linked(n: Dictionary) -> Array:
	var out := []
	for paths: Array in _links_on(n).values():
		out.append_array(paths)
	return out


# Whether the match has field `name` of class `cls` itself, as the entity of the node it's set to
func _links_in(cls: String, name: String) -> bool:
	return _classes[cls].fields.has(name) and _purr_type(_classes[cls].fields[name].type, cls) in ["Entity", "List<Entity>"]


# Queue links after all spawns so even cyclic references have handles. EarlySpawned has already run when these
# commands drain. Replacing the component here would undo everything its handler wrote.
func _links(n: Dictionary, names: Dictionary, scene := "") -> Array:
	var out := []
	for holder in [n] + n.get("components", []):
		var links: Dictionary = holder.get("links", {})
		if links.is_empty() or not _classes.has(holder.get("class", "")):
			continue
		for c in _classes[holder["class"]].chain:
			var given := []
			for name in links:
				if not _links_in(c, name):
					continue
				var paths: Array = links[name] if links[name] is Array else [links[name]]
				var missing := paths.filter(func(p): return p != "" and not names.has(p))
				if not missing.is_empty():
					_file = scene if scene != "" else _scene_file()
					_error(0, 0, "PGD0106", "`%s` of %s is set to %s, which has no place in the match. Use a Node3D or a Node2D, such as a Marker3D, or name the field `_%s` to keep it on this machine." % [name, holder.get("path", scene), missing[0], name])
					_file = ""
					continue
				var held := paths.map(func(p): return names[p] if p != "" else "default")
				given.append([name, "[%s]" % ", ".join(held) if links[name] is Array else held[0]])
			if not given.is_empty():
				out.append([c, given.map(func(g: Array) -> Array: return [word(g[0]), g[1]])] if scene != "" else link_line(names[n.path], c, given))
	return out


## The line that gives the entity in the variable `on` the nodes in the fields of its component `cls`, `given` as
## [field, its value] each, a list's in brackets, and the field's type where it says a class (C#'s
## `Entity<LinkedGun>`), which the event's field has too. One event and handler for every component with the same slots
## (link_handlers): it leaves a slot alone that code already filled
func link_line(on: String, cls: String, given: Array) -> String:
	return "%s.Send(GodotLinks.Set%d { %s });" % [on, _link_handler(cls, given, "event").id, ", ".join(given.map(func(g): return "%s = %s" % [word(g[0]), g[1]]))]


## The line that gives a scene's root what the code that made it said (`from`, a whole `cls`), where the scene's prefab fills
## some of its fields (`given`) with nodes of its own: those the code left alone stay (given_bit)
func _given_line(on: String, cls: String, given: Array, from: String) -> String:
	var told: Array = _given_nodes.get(cls, [])
	var asks := given.any(func(g: Array) -> bool: return g[0] in told)
	return "GodotLinks.Give%d(%s%s) at %s;" % [_link_handler(cls, given, "give").id, from, ", given" if asks else "", on]


## The bit that says code set field `name` of a scene's root it makes as a `cls`, before its Spawn: to nothing too, where the
## scene has a node of its own in it
func given_bit(cls: String, name: String) -> int:
	if not _given_nodes.has(cls):
		_given_nodes[cls] = []
	if not name in _given_nodes[cls]:
		_given_nodes[cls].append(name)
	return 1 << _given_nodes[cls].find(name)


## The events and handlers link_line's lines need, as Purr
func link_handlers() -> Array:
	return _link_handlers.values().map(func(handler: Dictionary) -> String: return handler.code)


# What fills the slots `given` of a component of class `cls`: Set<id>, an event for those code left empty, or Give<id>, a
# function that gives the component all but those the code left empty (`how`)
func _link_handler(cls: String, given: Array, how: String) -> Dictionary:
	var key := how + ":" + cls + ":" + ",".join(given.map(func(g): return g[0]))
	if _link_handlers.has(key):
		return _link_handlers[key]
	var id := _link_handlers.size()
	var told: Array = _given_nodes.get(cls, []) if how == "give" else []
	var asks := given.any(func(g: Array) -> bool: return g[0] in told)
	var fields := PackedStringArray()
	var body := PackedStringArray()
	for g in given:
		var field: String = g[0]
		var many: bool = g[1].begins_with("[")
		fields.append("%s %s" % [g[2] if g.size() > 2 else "List<Entity>" if many else "Entity", word(field)])
		if how == "give":
			var left: String = ("linked.%s.count == 0" if many else "linked.%s == default") % word(field)
			body.append("if (%s%s) linked.%s = was.%s;" % ["(given & %d) == 0 && " % given_bit(cls, field) if field in told else "", left, word(field), word(field)])
			continue
		var unset := "linked.%s.count == 0" % field if many else "linked.%s == default" % field
		body.append("    if (%s) linked.%s = e.%s;" % [unset, field, field])
	var code := "\nnamespace GodotLinks { event Set%d { %s; } }\nevent(GodotLinks.Set%d e) Godot_Link%d(mut %s linked)\n{\n%s\n}" % [
		id, "; ".join(fields), id, id, cls, "\n".join(body)]
	if how == "give":
		code = "\nnamespace GodotLinks\n{\n    void Give%d(%s value%s) given (mut %s linked)\n    {\n        var was = linked;\n        linked = value;\n        %s\n    }\n}" % [id, cls, ", int given" if asks else "", cls, "\n        ".join(body)]
	_link_handlers[key] = {"id": id, "code": code}
	return _link_handlers[key]


# A node's number in GodotSource and GodotFixed, the same in every build while its path is: so a build while the game
# plays (Godot_Refill) knows which of the match's entities are nodes it still has
func _node_id(path: String) -> int:
	var id := path.hash() & 0x7fffffff
	while _ids.has(id):
		id = (id + 1) & 0x7fffffff
	_ids[id] = true
	return id


# The main scene's nodes this build has, as one number (never 0)
func _listed_hash() -> int:
	var ids := _listed.map(func(l): return l.id)
	ids.sort()
	var reached := "".join(_listed.map(func(l): return "".join(l.get("reached", []))))   # (a path that code finds one by since)
	var h := (str(ids) + reached + navigation.of_scene(_scene_file())).hash() & 0x7fffffff
	return h if h != 0 else 1


# The main scene's nodes as a build while the game plays has them (the editor builds as a scene is saved, and the
# running game swaps the build in): a node added is spawned, where it's alone, and one removed destroyed
func _refill() -> void:
	var h := _listed_hash()
	_emit("\nsingleton GodotBuilt { int nodes; } // The main scene's nodes the match was filled from (a number for them all)", "", 0)
	_emit("component GodotFixed { int node; } // Which node of the main scene a body that isn't shown stands for", "", 0)
	if _listed.is_empty():
		return
	_emit("\n// The main scene's nodes as this build has them, where the match was filled from others: one added is spawned, one\n// removed destroyed\nsystem Godot_Refill(mut GodotBuilt built, query (GodotSource source) shown, query (GodotFixed fixed) still%s)\n{" % (
		(", query (with Main) own" if navigation.asked else "") + (", mut %s reached" % PurrLowerNode.REACHED if not reached_from_scene.is_empty() else "")), "", 0)
	_emit("    if (built.nodes == 0 || built.nodes == %d) return;\n    built.nodes = %d;" % [h, h], "", 0)
	var cases := PackedStringArray()
	for k in _listed.size():
		var l: Dictionary = _listed[k]
		if not l.lines.is_empty():
			_emit("    mut bool seen_%d = false;" % k, "", 0)
			cases.append("            case %d: seen_%d = true; %sbreak;" % [l.id, k, "".join(l.get("reached", []).map(func(s): return s + " "))])
		else:
			cases.append("            case %d: %sbreak;" % [l.id, "".join(l.get("reached", []).map(func(s): return s + " "))])
	for q in [["shown", "source"], ["still", "fixed"]]:
		# A scene's own entity (a level's, -2 and below: Godot.Levels) is no node
		var gone := "if (row.%s.node >= 0) row.entity.Destroy();" % q[1] if levels_used and q[0] == "shown" else "row.entity.Destroy();"
		_emit("    foreach (var row in %s)\n    {\n        switch (row.%s.node)\n        {\n%s\n            default: %s break;\n        }\n    }" % [q[0], q[1], "\n".join(cases), gone], "", 0)
	for k in _listed.size():
		var l: Dictionary = _listed[k]
		if not l.lines.is_empty():
			_emit("    if (!seen_%d)\n    {\n%s\n    }" % [k, "\n".join(l.lines.map(func(s): return "        " + s))], "", 0)
	if navigation.asked:   # and what of it is walked
		var surfaces := navigation.of_scene(_scene_file())
		_emit("    foreach (var row in own) row.entity.%s;" % ("Remove(Navigation.Surfaces)" if surfaces == "" else "Add(%s)" % surfaces), "", 0)
	_emit("}", "", 0)


# The entities of a joint of the main scene, or of a scene code instantiates (`scene` its path), where `bodies` and the joint
# are placed in its root's frame (PurrLowerJoints)
func _joint(j: Dictionary, bodies: Dictionary, world: String, scene := "") -> Array:
	_file = scene if scene != "" else _scene_file()
	var made := PurrLowerJoints.made(self, j, bodies, world)
	_file = ""
	return made


## A shown node's entry in godot.json, with a body's scale where it has one: the runner places the node with it, as
## Godot's physics writes a RigidBody3D's transform back with none. One that grows with the node above it has its node's own
static func _scaled(entry: Dictionary, n: Dictionary) -> Dictionary:
	if PurrBuildAnimator.places(n):
		entry["on_bone"] = true
	if n.has("pointed"):
		entry["placed"] = true
	if n.has("grows"):
		return entry
	if n.get("flat", false):
		var f: Vector2 = n.get("scale", Vector2.ONE)
		if not n.get("body", {}).is_empty() and not f.is_equal_approx(Vector2.ONE):
			entry["scale"] = [f.x, f.y]
		return entry
	var s: Vector3 = n.get("scale", Vector3.ONE)
	if not n.get("body", {}).is_empty() and not s.is_equal_approx(Vector3.ONE):
		entry["scale"] = [s.x, s.y, s.z]
	return entry


## The components that place a node: its body and shapes, or its Transform; [] for a node that's neither. `under`: a line
## says next which node it's under
func _place(n: Dictionary, position: String, rotation: String, under := false) -> Array:
	var parts := _place_2d(n, position, rotation) if n.get("flat", false) else _place_3d(n, position, rotation)
	if n.get("angles", false) and not parts.is_empty():
		parts.append(_angles_at(n, rotation, under))
		if not n.get("body", {}).get("synced", true):
			parts.append("Godot.Unsynced")
	if not _body_tags.is_empty() and not n.get("body", {}).is_empty():
		# A frozen rigid body still has its original class. Tile collisions have no native node.
		var native: String = n.body.get("native_class", "")
		for tag in _body_tags:
			if tag.begins_with("Simulated") and n.get("class", "") == "":
				continue
			if native != "" and ClassDB.is_parent_class(native, _body_tags[tag]):
				parts.append("Godot." + tag)
	return parts


# The angles kept of a node from its start. In 2D that's `angle`, with the whole rounds its scene has it turned by, and its
# own where it's `under` another, or on a plain one (PurrLowerPlain). (Godot's scenes have how a 3D one is turned.)
static func _angles_at(n: Dictionary, angle: String, under := false) -> String:
	if not n.get("flat", false):
		return "Godot.KeptAngles"
	var body: bool = not n.get("body", {}).is_empty()
	if angle == "rotation":   # where code puts it
		return "Godot.KeptAngle { set = rotation, of = %s }" % ("rotation" if body else "Godot.Angle(Godot.Turn(rotation))")
	var its := float(angle)
	if n.has("turned"):
		var whole := its + roundi((n.turned - its) / TAU) * TAU
		its = n.turned if (under or n.get("on_plain", false)) and not body or absf(n.turned - whole) < 0.001 else whole
	return "Godot.KeptAngle" if absf(its) <= PI else "Godot.KeptAngle { set = %s, of = %s }" % [_float(its), angle if body else "Godot.Started"]


func _place_3d(n: Dictionary, position: String, rotation: String) -> Array:
	var body: Dictionary = n.get("body", {})
	if body.is_empty():
		# No class of its own: a plain Node3D is an entity only where it carries components, or a field is set to it
		if n.get("class", "") == "" and n.get("components", []).is_empty() and not n.has("spawner") and not n.has("pointed"):
			return []
		return ["Transform { localPosition = %s, localRotation = %s, localScale = %s }" % [position, rotation, _float3(n.scale)]]
	var settings := body_settings_3d(body)
	var b := PackedStringArray(["type = " + settings[0][1], "position = " + position, "rotation = " + rotation])
	for s in settings.slice(1):
		b.append("%s = %s" % s)
	var out := ["Box3D.Body { %s }" % ", ".join(b)]
	if body.type == "Kinematic":
		_helpers_used["Animate3D"] = true
		out.append("Box3D.Target")
	out.append_array(PurrLowerBelt.components(body, "Box3D", belts))
	var controls := body_controls_3d(body)
	if controls != "":
		out.append(controls)
	if body.has("vehicle"):
		uses_vehicles = true
		out.append("Vehicles.Vehicle")
		if body.vehicle.values().any(func(v: float) -> bool: return v != 0.0):
			_said_for_nothing(n, body.vehicle)
	out.append(PurrLowerLayers.body(body))
	var shapes := _shapes(n)
	if not shapes.is_empty():
		out.append_array(shapes[0])   # the first shape of each kind is the body's own; _parts gives the rest
	if body.type == "Character":
		out.append(_character_3d(n))
	return out


# A VehicleBody3D's Engine Force, Steering and Brake as the Inspector has them reach no wheel, in Godot itself: only what
# code sets there is each wheel's
func _said_for_nothing(n: Dictionary, vehicle: Dictionary) -> void:
	var names := vehicle.keys().filter(func(name: String) -> bool: return vehicle[name] != 0.0).map(func(name: String) -> String: return name.capitalize())
	var w := {"file": _placing if _placing != "" else _scene_file(), "line": 0, "col": 0, "code": "PGD0119",
		"message": "%s's %s in the Inspector moves no wheel, as in Godot: a VehicleBody3D gives its wheels what code sets. Set it in the car's tick, or on each VehicleWheel3D in the Inspector." % [
			"The root" if n.get("path", ".") == "." else n.path, " and ".join(names)]}
	_warn(w)


# What of a scene is another way in the match than Godot has it (PGD0092)
func _unlike_godot(said: PackedStringArray, scene: String) -> void:
	for message in said:
		_warn({"file": scene, "line": 0, "col": 0, "code": "PGD0092", "message": message})


func _warn(w: Dictionary) -> void:
	if not warnings.has(w):
		warnings.append(w)


# What a script says in the calls that did before the attributes works as it did, and each is told as the attribute it is
func _say_obsolete(c: Dictionary) -> void:
	var gone := {}
	for again: Dictionary in PurrGDUpgrade.twice(c):
		gone[again.line] = true
		_error(again.line, again.col, PurrGDAttributes.CODE, again.message)
	for old: Dictionary in PurrGDUpgrade.old_calls(c, _guesses_in_init(c)):
		if not gone.has(old.line):
			_warn({"file": c.file, "line": old.line, "col": old.col, "code": PurrGDUpgrade.CODE, "message": PurrGDUpgrade.says(old)})


# Godot asks `_integrate_forces` of the bodies it moves itself, and the match moves a simulated one
func _say_uncalled(c: Dictionary) -> void:
	for f: Dictionary in c.funcs:
		if f.name == "_integrate_forces" and not f.read and _classes.get(c.name, {}).get("base", "") in ["SimulatedRigidBody2D"] + RIGID_3D:
			_warn({"file": c.file, "line": f.line, "col": 1, "code": "PGD0092", "message": ("`_integrate_forces` is never called: the match moves this body, not Godot. "
				+ "Put its forces in a function that runs every tick, `func _push(delta: float) -> void:` with `#@simulate` above it, and call `apply_central_force()` there.")})


# Attributes in a script the match runs nothing of, which would do nothing without a word: a plain script's, and an events
# autoload's
func _unread_attributes() -> void:
	for s: Dictionary in plain_scripts + events_scripts:
		if not PurrGDAttributes.may_have(s.text):
			continue
		_file = s.path
		var parser := PurrGDParser.new()   # (what it says of `#@...` that is no attribute is of another's comment here)
		var tokens := parser.read(s.text, _tokens)
		for its: Dictionary in PurrGDAttributes.read(s.text, tokens, parser) if parser.errors.is_empty() else []:
			var its_first: Dictionary = its.marks[0]
			var hears: bool = its_first.name == "on" and not its_first.args.is_empty() and its.marks.any(func(m: Dictionary) -> bool: return m.name == "local")
			_error(its_first.line, its_first.col, PurrGDAttributes.CODE, "`#@%s` does nothing here: %s isn't simulated%s. %s" % [its_first.name, s.path.get_file(),
				" (it extends SimulatedEvents, which only has signals)" if s.has("autoload") else "",
				"To hear a signal in this script, connect it in code: `Simulated.%s(%s%s, %s)`." % [
					"verified" if its.marks.any(func(m: Dictionary) -> bool: return m.name == "verified") else "local", "" if s.has("autoload") or its_first.args.size() > 1 else "node.",
					"".join(its_first.args.map(func(t: Dictionary) -> String: return t.text)), its.name] if hears
				else "Put `%s` in a script that extends SimulatedIdentity, a Simulated body, SimulatedComponent or SimulatedSystem." % its.name])
	_file = ""


static func _guesses_in_init(c: Dictionary) -> Array:
	for f in c.funcs:
		if f.name == "_init" and c.extends == "SimulatedInput":
			return guess_marks(f.get("view_tokens", f.get("guess_tokens", [])))
	return []


## The simulated scripts [{path, text}] that have old calls (PurrGDUpgrade), with them as attributes: each one's text by its
## path. One that can't be read is left as it is, which its check says
static func updated(scripts: Array) -> Dictionary:
	var out := {}
	var inherited := _inherited(scripts)
	for s: Dictionary in scripts:
		var c := PurrGDParser.new().parse(s.text, s.path, inherited[s.path])
		if not c.errors.is_empty() or not PurrGDUpgrade.twice(c).is_empty():
			continue
		var old := PurrGDUpgrade.old_calls(c, _guesses_in_init(c))
		var text: String = PurrGDUpgrade.rewritten(s.text, old) if not old.is_empty() else s.text
		if text != s.text:
			out[s.path] = text
	return out


func _character_3d(n: Dictionary) -> String:
	var c: Dictionary = n.body.get("character", {})
	var f := PackedStringArray()
	var vel: Vector3 = c.get("velocity", Vector3.ZERO)
	if vel != Vector3.ZERO:
		f.append("velocity = " + _float3(vel))
	f.append_array([
		"up = " + _float3(c.get("up", Vector3.UP)),
		"floorMaxAngle = " + _float(c.get("floor_max_angle", 0.785398)),
		"snap = " + _float(c.get("snap", 0.1)),
		"margin = " + _float(c.get("margin", 0.001)),
		"slides = %d" % int(c.get("slides", 4)),
		PurrLowerLayers.character(int(n.body.get("mask", 1))),
	])
	if not c.get("stop_on_slope", true):
		f.append("stopOnSlope = false")
	if c.get("on_leave", 0) != 0:
		f.append("onLeave = %d" % c.on_leave)
	if c.get("floating", false):
		f.append_array(["floating = true", "wallMinSlide = " + _float(c.get("wall_min_slide", 0.261799))])
	var shapes: Array = n.body.get("shapes", [])
	if not shapes.is_empty():
		var s := _moves_by(shapes, f)
		match s.get("kind", ""):
			"Box":
				f.append_array(["shape = 0", "size = " + _float3(s.size), "offset = " + _float3(s.offset)])
			"Sphere":
				f.append_array(["shape = 1", "radius = " + _float(s.radius), "offset = " + _float3(s.offset)])
			"Capsule":
				f.append_array(["shape = 2", "radius = " + _float(s.radius), "height = " + _float(s.height), "offset = " + _float3(s.offset)])
	return "Godot.Character3D { %s }" % ", ".join(f)


# The shape a character starts moving by: its first that's on, or its first where code has yet to turn one on
func _moves_by(shapes: Array, fields: PackedStringArray) -> Dictionary:
	if shapes.is_empty():
		return {}   # which _shapes_held says
	for s: Dictionary in shapes:
		if not s.has("off"):
			return s
	fields.append("off = true")
	return shapes[0]


static func animate_3d() -> String:
	return """
// Let characters read the authored pose first. Then send the deck there over the step so a rigid
// body at its edge feels both the translation and the turn. New bodies start at their authored pose.
[FixedStep, Stage(Box3D.PhysicsStages.Step, 0)]
system Godot_Animate3D(mut Box3D.Body body, mut Box3D.Target target)
{
    if (body.id == 0) return;
    if (body.position != body.stepPosition)
    {
        target.moves = true;
        target.position = body.position;
        body.position = body.stepPosition;
    }
    if (body.rotation.value != body.stepRotation.value)
    {
        target.turns = true;
        target.rotation = body.rotation;
        body.rotation = body.stepRotation;
    }
}""".replace("\r", "")


## Both frontends let characters ride the authored pose first, then move the deck through Box2D's step.
static func animate_2d() -> String:
	return """
[FixedStep, Stage(Box2D.PhysicsStages.Step, 0)]
system Godot_Animate2D(mut Box2D.Body body, mut Box2D.Target target)
{
    if (body.id == 0) return;
    if (body.position != body.stepPosition)
    {
        target.moves = true;
        target.position = body.position;
        body.position = body.stepPosition;
    }
    if (body.angle != body.stepAngle)
    {
        target.turns = true;
        target.angle = body.angle;
        body.angle = body.stepAngle;
    }
}""".replace("\r", "")


## A body with simulated nodes under it: the Transform theirs are under goes where the step leaves it. `carried`: whether
## bodies go with nodes too, whose Transform it is that says where they are (PurrLowerCarried)
static func follow_body(flat: bool, carried := false) -> String:
	var dim := "2D" if flat else "3D"
	return """
// A body a simulated node is nested under: its Transform, which the node's is under, where the step left it. The step's
// last system: every tick after the step finds the Transform there
[Stage(Box%s.PhysicsStages.Step, 1000)]
system Godot_FollowBody(Box%s.Body body, mut Transform transform%s)
{
    transform.localPosition = %s;
    transform.localRotation = %s;
}""".replace("\r", "") % [dim, dim, ", without GodotCarried" if carried else "", "float3(body.position.x, body.position.y, 0.0)" if flat else "body.position",
		"quaternion.AxisAngle(float3(0.0, 0.0, 1.0), body.angle)" if flat else "body.rotation"]


## Godot.ScenePart.node: which of its scene's parts it is, and the scene's number times this
const PART_SCENE := 65536

## What stands under the root of a scene code makes goes with it (Godot.ScenePart: packages/godot/scenes.purr). `hold`:
## whether others go with one that isn't the root, which takes them along (PurrLower.parts_hold)
static func parts_code(hold: bool) -> String:
	var out := """// A scene's root destroyed: what goes with it does (a body is placed in the world, under no parent)
event(Destroyed) Godot_PartsGo(with GodotScene, query (Godot.ScenePart part) parts)
{
    foreach (var p in parts)
    {
        if (p.part.holder == this) p.entity.Destroy();
    }
}"""
	if hold:
		out += """

event(Destroyed) Godot_HeldGo(with Godot.SceneHolds, query (Godot.ScenePart part) parts)
{
    foreach (var p in parts)
    {
        if (p.part.holder == this) p.entity.Destroy();
    }
}"""
	return out.replace("\r", "")


## A 3D body's Godot settings (PurrBuild._body) as Box3D.Body's fields, [name, value] each, its type first: those it has
## from the start, in GDScript's games and in C#'s (PurrBuildCSharp)
static func body_settings_3d(body: Dictionary) -> Array:
	var type: String = "Kinematic" if body.type in ["Area", "Character"] else body.type
	var b := [["type", "Box3D.BodyType." + type]]
	if type == "Dynamic":
		_dynamic_settings_3d(body, b)
	if body.get("rewind", false):
		b.append(["rewind", "true"])
	return b


static func _dynamic_settings_3d(body: Dictionary, b: Array) -> void:
	b.append(["mass", _float(body.get("mass", 1.0))])
	if body.has("center"):
		b.append_array([["automaticCenterOfMass", "false"], ["centerOfMass", _float3(body.center)]])
	if body.get("velocity", Vector3.ZERO) != Vector3.ZERO:
		b.append(["velocity", _float3(body.velocity)])
	if body.get("spin", Vector3.ZERO) != Vector3.ZERO:
		b.append(["angularVelocity", _float3(body.spin)])
	if body.get("gravity_scale", 1.0) != 1.0:
		b.append(["gravityScale", _float(body.gravity_scale)])
	if body.get("linear_damp", 0.0) != 0.0:
		b.append(["linearDamping", _float(body.linear_damp)])
	if body.get("angular_damp", 0.0) != 0.0:
		b.append(["angularDamping", _float(body.angular_damp)])
	if body.get("continuous", false):
		b.append(["bullet", "true"])
	if body.get("sleeping", false):
		b.append(["asleep", "true"])


## The Box3D.BodySettings a 3D body needs: its locked axes, Can Sleep off, and how slow the project lets one sleep. "" where it needs none
static func body_controls_3d(body: Dictionary) -> String:
	var l := PackedStringArray()
	for k in body.get("locks", []):
		l.append("%s = true" % k)
	var slow: float = body.get("sleep_speed", -1.0)
	if body.type == "Dynamic" and (not body.get("can_sleep", true) or slow == 0.0):
		l.append("sleeping = false")
	elif body.type == "Dynamic" and slow > 0.0:
		l.append("sleepSpeed = %s" % _float(slow))
	return "Box3D.BodySettings { %s }" % ", ".join(l) if not l.is_empty() else ""


# A rigid body's settings the match hasn't, said: an inertia of its own, and a force or torque the Inspector gives it
# for good. [code, sentence] each
static func _settings_held(body: Dictionary, path: String) -> Array:
	var problems := []
	if body.get("inertia", 0.0) > 0.0:
		problems.append(["PGD0092", "%s has custom inertia, which isn't supported. Set Inertia to 0, or lock its rotation to stop it turning." % path])
	if body.get("pushed", false):
		problems.append(["PGD0092", "%s has a Constant Force or Constant Torque, which the match doesn't apply. Set them to 0 and call `apply_central_force` or `apply_torque` in its script's tick." % path])
	return problems


## A 2D body's Godot settings (PurrBuild2D._body) as Box2D.Body's fields, [name, value] each, its type first: those it
## has from the start, in GDScript's games and in C#'s (PurrBuildCSharp)
static func body_settings_2d(body: Dictionary) -> Array:
	var type: String = {"Character": "Kinematic", "Area": "Kinematic"}.get(body.type, body.type)
	var b := [["type", "Box2D.BodyType." + type]]
	if body.type == "Dynamic":
		if body.get("velocity", Vector2.ZERO) != Vector2.ZERO:
			b.append(["velocity", _float2(body.velocity)])
		if body.get("spin", 0.0) != 0.0:
			b.append(["spin", _float(body.spin)])
		if body.get("gravity_scale", 1.0) != 1.0:
			b.append(["gravityScale", _float(body.gravity_scale)])
		if body.get("linear_damp", 0.0) != 0.0:
			b.append(["linearDamping", _float(body.linear_damp)])
		if body.get("angular_damp", 0.0) != 0.0:
			b.append(["angularDamping", _float(body.angular_damp)])
		b.append(["sleepSpeed", _float(body.get("sleep_speed", 2.0) if body.get("can_sleep", true) else 0.0)])
		if body.get("lock_rotation", false):
			b.append(["fixedRotation", "true"])
		if body.get("continuous", false):
			b.append(["bullet", "true"])
		if body.get("sleeping", false):
			b.append(["asleep", "true"])
	if body.get("rewind", false):
		b.append(["rewind", "true"])
	return b


## A 2D node's components (PurrBuild2D's description): its Box2D.Body at `position` and `angle` with Godot's settings,
## its filter's mark, its first shape of each kind (_shapes_2d), and a CharacterBody2D's Godot.Character2D
func _place_2d(n: Dictionary, position: String, angle: String) -> Array:
	var body: Dictionary = n.get("body", {})
	if body.is_empty():
		if n.get("class", "") == "" and n.get("components", []).is_empty() and not n.has("spawner") and not n.has("pointed"):
			return []
		var p2: Vector2 = n.get("position", Vector2.ZERO)
		var sc2: Vector2 = n.get("scale", Vector2.ONE)
		if position.begins_with("position"):   # a made scene's, put where code puts its root
			return [_carried_at(n, position, angle)]
		var q := Quaternion(Vector3.BACK, float(n.get("angle", 0.0)))
		return ["Transform { localPosition = float3(%s, %s, 0.0), localRotation = %s, localScale = float3(%s, %s, 1.0) }" % [
			_float(p2.x), _float(p2.y), _quat(q), _float(sc2.x), _float(sc2.y)]]
	var settings := body_settings_2d(body)
	var b := PackedStringArray(["type = " + settings[0][1], "position = " + position])
	if angle != "0.0":
		b.append("angle = " + angle)
	for s in settings.slice(1):
		b.append("%s = %s" % s)
	var out := ["Box2D.Body { %s }" % ", ".join(b), PurrLowerLayers.body(body)]
	if body.type == "Dynamic" and PurrLowerShape.any(n):
		out.append("Box2D.Weight { mass = %s }" % _float(body.get("mass", 1.0)))   # whichever of its shapes are on
	var shapes := _shapes(n)
	if not shapes.is_empty():
		out.append_array(shapes[0])   # the first shape of each kind is the body's own; _parts gives the rest
	if body.type == "Kinematic":
		_helpers_used["Animate2D"] = true
		out.append("Box2D.Target")
		if not body.get("animatable", false):   # a frozen RigidBody2D, which has a speed to ask for
			out.append("Godot.Frozen2D")
	out.append_array(PurrLowerBelt.components(body, "Box2D", belts))
	if body.type == "Character" and n.get("class", "") != "":
		out.append(_character(n))
	return out


# A simulated CharacterBody2D's Godot.Character2D: its velocity and Godot's settings of move_and_slide as the scene has
# them, and the one shape it moves by (_shapes_held said where it hasn't one Box2D casts)
func _character(n: Dictionary) -> String:
	var c: Dictionary = n.body.character
	var f := PackedStringArray()
	if c.velocity != Vector2.ZERO:
		f.append("velocity = " + _float2(c.velocity))
	f.append_array(["up = " + _float2(c.up), "floorMaxAngle = " + _float(c.floor_max_angle), "snap = " + _float(c.snap),
		"margin = " + _float(c.margin), "slides = %d" % c.slides])
	if not c.stop_on_slope:
		f.append("stopOnSlope = false")
	if c.get("on_leave", 0) != 0:
		f.append("onLeave = %d" % c.on_leave)
	if c.get("floating", false):
		f.append_array(["floating = true", "wallMinSlide = " + _float(c.get("wall_min_slide", 0.261799))])
	var shapes: Array = n.body.get("shapes", [])
	var s := _moves_by(shapes, f)
	f.append(PurrLowerLayers.character(int(n.body.get("mask", 1))))
	match s.get("kind", ""):
		"Box": f.append_array(["shape = 0", "size = " + _float2(s.size), "offset = " + _float2(s.offset)])
		"Circle": f.append_array(["shape = 1", "radius = " + _float(s.radius), "offset = " + _float2(s.offset)])
		"Capsule": f.append_array(["shape = 2", "a = " + _float2(s.a), "b = " + _float2(s.b), "radius = " + _float(s.radius)])
	return "Godot.Character2D { %s }" % ", ".join(f)


# A 2D body's shapes as Box2D's, grouped as _shapes' are: each solid one weighing the body's mass over its area (Box2D
# weighs a shape by its density and area, Godot spreads a body's mass over its shapes by their areas)
func _shapes_2d(n: Dictionary) -> Array:
	if PurrBuildTiles.has(n):
		return tiles.shapes(self, n)
	var body: Dictionary = n.get("body", {})
	var area := 0.0
	for s in body.get("shapes", []):
		area += float(s.get("area", 0.0))
	var density := float(body.get("mass", 1.0)) / area if body.get("type", "") == "Dynamic" and area > 0.0 else 1.0
	var linked := []
	var own := []
	var extra := []
	var kinds := {}
	# A OneWay is its entity's shapes' alike: the body's own where all of them are solid from the same side, else each
	# one-way shape is a part of its own. So is a Mixing: a tile map's layers each have a material. A tile that carries what's
	# on it is always a part, as what the body carries by is each of its shapes'
	var mixes := []
	var ways := {}
	for s in body.get("shapes", []):
		if not s.has("linked"):
			ways[s.get("one_way")] = true
	for s in body.get("shapes", []):
		if s.kind == "Unsupported":
			continue   # _shapes_held said it
		var f := PackedStringArray()
		# A capsule as short as it's wide is a circle, but where code can make it longer
		var kind: String = "Capsule" if PurrLowerShape.sizes_of(self, s) and s.has("linked") and s.kind == "Circle" and s.get("sized", {}).get("kind", 0) == 3 else s.kind
		if kind != s.kind:
			s.merge({"a": s.offset, "b": s.offset})
		match kind:
			"Box":
				f.append("size = " + _float2(s.size))
				if s.offset != Vector2.ZERO:
					f.append("offset = " + _float2(s.offset))
			"Circle":
				f.append("radius = " + _float(s.radius))
				if s.offset != Vector2.ZERO:
					f.append("offset = " + _float2(s.offset))
			"Capsule":
				f.append_array(["a = " + _float2(s.a), "b = " + _float2(s.b), "radius = " + _float(s.radius)])
			"Polygon":
				f.append("points = [%s]" % ", ".join(s.points.map(func(p): return _float2(p))))
			"Segment":
				f.append_array(["a = " + _float2(s.a), "b = " + _float2(s.b)])
			"Chain":   # The outline of a TileMapLayer's tiles
				f.append_array(["points = [%s]" % ", ".join(s.points.map(func(p): return _float2(p))), "loop = " + ("true" if s.loop else "false")])
		if not s.kind in ["Segment", "Chain"] and density != 1.0:
			f.append("density = " + _float(density))
		f.append("friction = " + _float(s.get("friction", 1.0)))
		if s.get("bounce", 0.0) != 0.0:
			f.append("bounce = " + _float(s.bounce))
		if body.get("type", "") == "Area":
			f.append("sensor = true")
		if s.has("off"):
			f.append("off = true")
		var text := "Box2D.%s { %s }" % [kind, ", ".join(f)]
		var mixing := PurrBuildFloors.mixing(s, "Box2D") + PurrLowerBelt.components(s, "Box2D")
		# Solid all around its up but straight sideways (an arc of a half turn would stop what comes at its sides)
		var way := ["Box2D.OneWay { angle = %s, arc = 3.1 }" % _float(s.one_way)] if s.has("one_way") else []
		if s.has("linked"):
			linked.append([s, [text] + mixing + way])
		elif kinds.has(s.kind) or (not way.is_empty() and ways.size() > 1) or s.has("layer") or s.has("belt") or (not own.is_empty() and mixing != mixes):
			extra.append([text] + mixing + way + [PurrLowerLayers.part(body, s)])
		else:
			if own.is_empty():
				own.append_array(way + mixing)
				mixes = mixing
			kinds[s.kind] = true
			own.append(text)
	n["linked_shapes"] = linked
	if own.is_empty() and extra.is_empty():
		return []
	return [own] + extra


# Whether the match holds each shape and setting of a 2D body: a shape Box2D has no kind for (a WorldBoundaryShape2D,
# a SeparationRayShape2D), a body's own center of mass or inertia, and a character with no one
# shape to move by are said
func _shapes_held_2d(n: Dictionary, scene := "") -> bool:
	var body: Dictionary = n.get("body", {})
	var path: String = n.get("path", scene)
	var problems := []
	for s in body.get("shapes", []):
		if s.kind == "Unsupported":
			problems.append(["PGD0087", "%s's %s is a %s, which isn't supported. Use a rectangle, circle, capsule, segment, convex or concave polygon shape." % [path, s.path, s["class"]]])
	if body.get("custom_center", false):
		problems.append(["PGD0092", "%s has a custom center of mass, which isn't supported. Set Center of Mass Mode to Auto." % path])
	problems.append_array(_settings_held(body, path))
	if body.get("type", "") == "Character" and n.get("class", "") != "":
		var all: Array = body.get("shapes", [])
		var shapes := all.filter(func(s: Dictionary) -> bool: return not s.has("off"))
		var other := all.filter(func(s: Dictionary) -> bool: return not s.kind in ["Box", "Circle", "Capsule"])
		if PurrLowerShape.any(n) and shapes.size() <= 1 and not other.is_empty():
			problems.append(["PGD0093", "%s has the shape %s, a %s. `move_and_slide` moves by a rectangle, circle or capsule CollisionShape2D, so each shape its code turns on is one of them." % [path, other[0].node, other[0].kind.to_lower()]])
		elif PurrLowerShape.any(n) and shapes.size() > 1:
			problems.append(["PGD0093", "%s starts with %d shapes on. `move_and_slide` moves by one at a time: tick `Disabled` in the Inspector on all but one, and let its code swap them." % [path, shapes.size()]])
		elif not PurrLowerShape.any(n) and (shapes.size() != 1 or not other.is_empty()):
			problems.append(["PGD0093", "%s has %s. `move_and_slide` needs exactly one rectangle, circle or capsule CollisionShape2D." % [path, "no shape" if shapes.is_empty() else "%d shapes" % shapes.size() if shapes.size() > 1 else "a %s" % shapes[0].kind.to_lower()]])
	if not problems.is_empty():
		_file = scene if scene != "" else _scene_file()
		for p in problems:
			_error(0, 0, p[0], p[1])
		_file = ""
	return problems.is_empty()


# Whether the match holds each shape of a main-scene node's body: a shape Box3D has no kind for, and a triangle mesh
# or a height field on a body that moves, are said (Box3D's are static, as Godot's are meant to be). One too large, or
# that nothing can be made of, purr says of the rows this writes (compiler/src/baked_shapes.c)
func _shapes_held(n: Dictionary, scene := "") -> bool:
	if n.get("flat", false):
		return _shapes_held_2d(n, scene)
	var body: Dictionary = n.get("body", {})
	var path: String = n.get("path", scene)
	var problems := _settings_held(body, path)
	for s in body.get("shapes", []):
		var problem := ""
		var code := "PGD0087"
		if s.kind == "Unsupported":
			problem = "%s's %s is a %s, which isn't supported. Use a box, sphere, capsule, cylinder, convex, concave polygon or height map shape." % [path, s.path, s["class"]]
		elif s.kind in ["Mesh", "HeightField"] and body.type != "Static":
			code = "PGD0088"
			problem = "%s has a %s, which only a StaticBody3D supports. Use ConvexPolygonShape3D, boxes, spheres or capsules on moving bodies." % [path, "%s's mesh" % s.from if s.has("from") else "ConcavePolygonShape3D" if s.kind == "Mesh" else "HeightMapShape3D"]
		elif s.kind == "HeightField" and scene != "":
			code = "PGD0088"
			problem = "%s can't contain a HeightMapShape3D, because code instantiates it. Put the terrain in the main scene." % scene
		if problem != "":
			problems.append([code, problem])
	# A SimulatedCharacterBody3D that can't move by what it has. Where code names one of its shapes it may turn on another
	# before it moves, and one its animation's root motion moves walks by any (PurrBuildAnimator._walks)
	if body.get("moved", false) and n.get("class", "") != "" and problems.is_empty() \
			and not n.get("animator_desc", n.get("animator", {})).get("apply_root_motion", false):
		var who := "The scene's root" if path == "." else path
		var shapes: Array = body.get("shapes", [])
		var by := _moves_by(shapes, PackedStringArray())
		var is_a: String = "ConvexPolygonShape3D" if by.get("sized", {}).get("kind", 0) != 4 else "CylinderShape3D, which the match has as a convex shape"
		if by.is_empty():
			problems.append(["PGD0093", "%s has no shape%s. `move_and_slide` moves by a box, sphere or capsule CollisionShape3D: add one." % [who,
				"" if body.get("shapes_off", []).is_empty() else " that's on, as `Disabled` is ticked in the Inspector"]])
		elif not (shapes if PurrLowerShape.any(n) else [by]).any(func(s: Dictionary) -> bool: return s.kind in ["Box", "Sphere", "Capsule"]):
			problems.append(["PGD0093", "%s moves by %s, a %s. `move_and_slide` moves by a box, sphere or capsule CollisionShape3D: use one of those, or put one first in the scene." % [who, by.get("node", "its shape"), is_a]])
	for p in problems:
		_file = scene if scene != "" else _scene_file()
		_error(0, 0, p[0], p[1])
		_file = ""
	return problems.is_empty()


# A HeightMapShape3D: a static body of its own, as Box3D's height field has no offset and starts at its body's origin
# where Godot's is centered on its node: the body is put at the grid's corner (one unit a cell, as Godot's)
func _height_fields(n: Dictionary, takes := false, called := "") -> PackedStringArray:
	var out := PackedStringArray()
	var fields := []   # those code can reach, which PurrLowerShape.spawns writes
	var scale: Vector3 = n.get("scale", Vector3.ONE)
	var at: Vector3 = n.position
	var turn: Quaternion = n.rotation
	for s in n.get("body", {}).get("shapes", []):
		if s.kind != "HeightField":
			continue
		var k: Vector3 = scale * (s.get("scale", Vector3.ONE) as Vector3)
		var way: Quaternion = turn * (s.rotation as Quaternion)
		# A mirrored one (a mirrored basis has every axis' scale below zero, in Godot's): a half turn about its x has its up
		# up again, and its points go the other way along x
		var mirrored := k.x < 0.0
		if mirrored:
			way = way * Quaternion(1, 0, 0, 0)
			k = k.abs()
		var corner := Vector3(-(s.columns - 1) / 2.0, 0.0, -(s.rows - 1) / 2.0) * k
		var place: Vector3 = at + turn * ((s.offset as Vector3) * scale) + way * corner
		var map := [s.columns, s.rows, s.heights, mirrored]
		var f := PackedStringArray([_fields_of(map, _terrain_fields.bind(s.columns, s.rows, s.heights, mirrored))])
		if not k.is_equal_approx(Vector3.ONE):
			f.append("scale = " + _float3(k))
		if s.has("friction"):
			f.append("friction = " + _float(s.friction))
		if s.get("bounce", 0.0) != 0.0:
			f.append("bounce = " + _float(s.bounce))
		if s.has("off"):
			f.append("off = true")
		var its := "Box3D.Body { type = Box3D.BodyType.Static, position = %s, rotation = %s }, %s, Box3D.HeightFieldCollider { %s }" % [
			_float3(place), _quat(way), PurrLowerLayers.body(n.body), ", ".join(f)]
		its = ", ".join([its] + PurrBuildFloors.mixing(s, "Box3D") + PurrLowerBelt.components(n.body, "Box3D"))
		if takes:
			its = ", ".join([its, "Transform { localPosition = %s, localRotation = %s, localScale = %s }" % [_float3(place), _quat(way), _float3(scale)],
				"GodotCarried"] + PurrLowerCarried.sized(self, n))
		if s.has("linked"):
			fields.append([s, its])
		else:
			out.append("%sSpawn(%s); // %s's height map" % ["var %s_%d = " % [called, out.size()] if called != "" else "", its, n.path])
	n["linked_fields"] = fields
	return out


## The shapes of a node's body past its first of a kind, each the components of a Box3D.Part's entity but its `Part`
func _parts(n: Dictionary) -> Array:
	return _shapes(n).slice(1)


## The line of the game that names each of `files` (mesh_files)
static func mesh_assets(files: Dictionary) -> PackedStringArray:
	var out := PackedStringArray()
	for file: String in files:
		out.append("asset List<byte> %s = \"meshes/%s\";" % [file.get_basename(), file])
	return out


# The fields of a mesh's faces or of a height map, as this build has them, or the last one had, or as `make` works them out
func _fields_of(map: Variant, make: Callable) -> String:
	if not mesh_fields.has(map):
		var made: Array = last_mesh_fields[map] if last_mesh_fields.has(map) else make.call()
		mesh_fields[map] = made
		if made.size() > 1:
			mesh_files[made[1]] = made[2]
	return mesh_fields[map][0]


# The name of a file of the build's, by its bytes
static func _file_of(called: String, bytes: PackedByteArray) -> String:
	var hashing := HashingContext.new()
	hashing.start(HashingContext.HASH_SHA256)
	hashing.update(bytes)
	return called + "_" + hashing.finish().hex_encode().left(32)


# A height map as its collider has it: a file, as Unity's export writes a terrain, but
# saying its squares are cut Godot's way (2). A height that isn't a number is Godot's way to cut a hole: every square it's
# a corner of is one. `mirrored`: its points the other way along x, so its squares are cut the other way (1).
func _terrain_fields(columns: int, rows: int, map: PackedFloat32Array, mirrored := false) -> Array:
	var heights := map.duplicate()
	if mirrored:
		for i in heights.size():
			heights[i] = map[i - 2 * (i % columns) + columns - 1]
	var low := INF
	var high := -INF
	var missing := PackedInt32Array()
	for i in heights.size():
		var h := heights[i]
		if is_nan(h):
			missing.append(i)
		else:
			low = minf(low, h)
			high = maxf(high, h)
	if low > high:
		low = 0.0
		high = 0.0
	if high <= low:
		high = low + 1.0
	var holes := PackedByteArray()
	if not missing.is_empty():
		holes.resize((columns - 1) * (rows - 1))
	for i in missing:
		heights[i] = low
		for z in range(maxi(i / columns - 1, 0), mini(i / columns, rows - 2) + 1):
			for x in range(maxi(i % columns - 1, 0), mini(i % columns, columns - 2) + 1):
				holes[x + z * (columns - 1)] = 1
	var bytes := "PURRTERR".to_ascii_buffer()
	bytes.append_array(PackedInt32Array([1 if mirrored else 2, columns, rows, holes.size()]).to_byte_array())
	bytes.append_array(PackedFloat32Array([1, 1, 1]).to_byte_array())
	bytes.append_array(heights.to_byte_array())
	bytes.append_array(holes)
	var file := _file_of("GodotTerrain", bytes)
	return ["baked = %s, minimumHeight = %s, maximumHeight = %s" % [file, _float(low), _float(high)], file + ".terrain", bytes]


# A mesh's triangles as its collider has them: written there, or a big one's file, as Unity's export writes one,
# which no number of is text for the compiler to read.
# Godot's faces are clockwise from the front, Box3D's counterclockwise: each triangle turned over. Godot has three points a
# triangle, and Box3D takes an edge for an inner one, which nothing catches on, by the points its two triangles share:
# each place is one point (-0.0 is 0.0's, by the sum)
func _mesh_fields(faces: PackedVector3Array) -> Array:
	var places := {}
	var corners := PackedInt32Array()
	corners.resize(faces.size() - faces.size() % 3)
	for t in range(0, corners.size(), 3):
		corners[t] = places.get_or_add(faces[t] + Vector3.ZERO, places.size())
		corners[t + 1] = places.get_or_add(faces[t + 2] + Vector3.ZERO, places.size())
		corners[t + 2] = places.get_or_add(faces[t + 1] + Vector3.ZERO, places.size())
	if places.size() * 12 + corners.size() * 4 < 4096:   # As the compiler has it (KEPT_LEAST)
		return ["vertices = [%s], indices = [%s]" % [", ".join(places.keys().map(func(p: Vector3) -> String: return _float3(p))),
			", ".join(Array(corners).map(func(i: int) -> String: return str(i)))]]
	var points := PackedFloat32Array()   # 32-bit whatever Godot's Vector3 is
	points.resize(places.size() * 3)
	var at := 0
	for p: Vector3 in places:
		points[at] = p.x
		points[at + 1] = p.y
		points[at + 2] = p.z
		at += 3
	var bytes := "PURRMESH".to_ascii_buffer()
	bytes.append_array(PackedInt32Array([1, places.size(), corners.size(), 0]).to_byte_array())
	bytes.append_array(points.to_byte_array())
	bytes.append_array(corners.to_byte_array())
	var file := _file_of("GodotMesh", bytes)
	return ["baked = " + file, file + ".mesh", bytes]


# A body's shapes, scaled as the node and the CollisionShape3D are, grouped so that the first group holds one of each
# kind (the body's own: Box3D takes one of each a body) and each group after it one shape (a part)
func _shapes(n: Dictionary) -> Array:
	if n.get("flat", false):
		return _shapes_2d(n)
	var body: Dictionary = n.get("body", {})
	var scale: Vector3 = n.get("scale", Vector3.ONE)
	var linked := []   # [shape, its components] of those code can reach
	var own := []
	var extra := []
	var kinds := {}
	for s in body.get("shapes", []):
		if s.kind in ["HeightField", "Unsupported"]:
			continue   # a height field is a static body of its own (_height_fields); what isn't held, _scene says
		var k: Vector3 = scale * (s.get("scale", Vector3.ONE) as Vector3)
		var f := PackedStringArray()
		match s.kind:
			"Hull":
				f.append("vertices = [%s]" % ", ".join(s.points.map(func(p): return _float3(p))))
				if not k.is_equal_approx(Vector3.ONE):
					f.append("scale = " + _float3(k))
			"Mesh":
				f.append(_fields_of(s.faces, _mesh_fields.bind(s.faces)))
				if not k.is_equal_approx(Vector3.ONE):
					f.append("scale = " + _float3(k))
			# A mirrored one, every axis' scale below zero, is as big as one that isn't
			"Box": f.append("size = " + _float3((s.size as Vector3) * k.abs()))
			"Sphere": f.append("radius = " + _float(s.radius * maxf(absf(k.x), maxf(absf(k.y), absf(k.z)))))
			"Capsule":
				f.append("radius = " + _float(s.radius * maxf(absf(k.x), absf(k.z))))
				f.append("height = " + _float(s.height * absf(k.y)))
		var offset: Vector3 = (s.offset as Vector3) * scale
		if offset != Vector3.ZERO:
			f.append("offset = " + _float3(offset))
		if s.kind != "Sphere" and not s.rotation.is_equal_approx(Quaternion.IDENTITY):
			f.append("rotation = " + _quat(s.rotation))
		if s.has("friction"):
			f.append("friction = " + _float(s.friction))
		if s.get("bounce", 0.0) != 0.0:
			f.append("bounce = " + _float(s.bounce))
		if (body.type == "Area" or s.get("sensor", false)) and s.kind != "Mesh":
			f.append("sensor = true")
		if s.has("off"):
			f.append("off = true")
		var text := "Box3D.%s { %s }" % [{"Hull": "HullCollider", "Mesh": "MeshCollider"}.get(s.kind, s.kind), ", ".join(f)]
		var mixing := PurrBuildFloors.mixing(s, "Box3D")
		if s.has("linked"):
			linked.append([s, [text] + mixing])
		elif kinds.has(s.kind):
			extra.append([text] + mixing + [PurrLowerLayers.part(body)])
		else:
			if own.is_empty():
				own.append_array(mixing)
			kinds[s.kind] = true
			own.append(text)
	n["linked_shapes"] = linked
	if own.is_empty():
		return []
	return [own] + extra


## The components of a node of `cls`, each of its chain's with the values `holder` (the node, or a component of it) has for
## that class's fields: `Enemy { hp = 3 }, Boss { rage = 1.0 }`
func _chain_values(cls: String, holder: Dictionary, anim_desc := {}) -> Array:
	var out := []
	for c in _classes[cls].chain:
		out.append(_class_values(c, holder))
	if _animator_classes.has(cls) or not anim_desc.is_empty():
		out.append(_animated(cls, anim_desc))
	return out


# The animator of a node of `cls`, whose controller is purr's to bake (PurrBuildAnimator.write)
func _animated(cls: String, desc: Dictionary) -> String:
	uses_animator = true
	for fault: Array in desc.get("faults", []):
		var e := {"file": "res://" + str(desc.at) if desc.at != "" else "", "line": 0, "col": 0, "code": fault[0][0], "message": fault[1]}
		if not errors.has(e):
			errors.append(e)
	desc = PurrBuildAnimator.apart(desc, baked_animators)
	if desc.get("purr_name", "") != "":
		var player := {"controller": desc.purr_name, "classes": Array(_classes[cls].chain)}
		if not animator_players.has(player):
			animator_players.append(player)
	return PurrBuildAnimator.component_expr(desc)


## The signals a clip's event can be, with what they carry, as purr takes them
func clip_events() -> Array:
	var out := []
	for signal_name: String in _signals:
		if _signals[signal_name].has("called"):
			continue
		var fields := []
		for p in _signals[signal_name].params:
			var type := str(p.get("type", ""))
			fields.append({"name": str(p.name), "type": "string" if type == "String" else type})
		out.append({"function": signal_name, "type": "Godot.Signals." + signal_name, "fields": fields})
	return out


# A scene gives a field for a player this number
func _scene_nobody(slot: String, name: String, number: int) -> void:
	var was := _file
	_file = _scene_file()
	nobody.note(self, slot, name, number, 0, 0)
	_file = was


# The value `v` a field of the GDScript type `t` has in the Inspector, or one in its list or dictionary, as Purr; "" for one
# Purr has no literal of (a node, which _links gives it). `said`: whether an int for no player is worth a word
func _shown_value(v: Variant, t: String, cls: String, name: String, said := true) -> String:
	var of := parse_generic(t)
	if of.size() == 2 and of[0] == "Array":
		if not v is Array:
			return ""
		var items := PackedStringArray()
		for one in v:
			items.append(_shown_value(one, of[1], cls, name + "[]"))
		return "" if "" in items else "[%s]" % ", ".join(items)
	if of.size() == 3 and of[0] == "Dictionary":
		if not v is Dictionary:
			return ""
		var pairs := PackedStringArray()
		for key in v:
			var held := [_shown_value(key, of[1], cls, name + "[]"), _shown_value(v[key], of[2], cls, name + "[]")]
			if "" in held:
				return ""
			pairs.append(": ".join(held))
		return "[%s]" % ", ".join(pairs)
	if t == "PackedScene":
		if v is PackedScene and v.resource_path != "":
			return str(scene_of(v.resource_path))
		return "-1" if name.ends_with("]") else ""   # (a field alone is -1 by itself)
	if resources.is_one(t):
		var row := resources.rows_of(v)
		return row if row != "default" or name.ends_with("]") else ""
	var ek := resolve_enum(t, cls)
	if ek != "":
		return "%s(%s)" % [_enums[ek].purr, _whole(v)] if typeof(v) == TYPE_INT else ""
	if t == "PlayerID":
		if typeof(v) != TYPE_INT:
			return ""
		if int(v) != 0 or said:   # `var seeker: int` alone is 0 before any script says who
			_scene_nobody("field:%s.%s" % [cls, name], "%s.%s" % [cls, name.get_slice("[", 0)], int(v))
		return "PlayerID(%d)" % (int(v) - 1) if int(v) > 0 else "default"
	return _value(v) if TYPES.has(t) or PACKED_ARRAYS.has(t) else ""


# A component with the values `holder` has for its fields, but for those that hold nodes, which its links say
func _class_values(cls: String, holder: Dictionary) -> String:
	var values: Dictionary = holder.get("fields", {}).duplicate()
	for name: String in holder.get("links", {}):
		if _links_in(cls, name):
			values.erase(name)
	return "%s { %s }" % [cls, ", ".join(_field_values(cls, values))]


func _field_values(cls: String, values: Dictionary) -> Array:
	var out := []
	var info: Dictionary = _classes[cls]
	for name in values:
		if not info.fields.has(name):
			continue
		var t: String = info.fields[name].type
		if shared_types.has(t) and not _enums.has(t) and not resources.is_one(t):   # a .purr struct
			var held := _scene_struct(t, name, values, info.fields)
			if held != "":
				out.append("%s = %s" % [word(name), held])
			continue
		var v := _shown_value(values[name], t, cls, name, info.fields[name].value != null)
		if v == "" and t.begins_with("Dictionary[") and values[name] is Dictionary and "Entity" in _purr_type(t, cls):
			var was := _file
			_file = _scene_file()
			_error(0, 0, "PGD0106", "`%s` of %s is a dictionary of nodes set in the Inspector, which the match can't fill. Export the nodes as an `Array` and fill the dictionary from it in simulated code." % [name, cls])
			_file = was
		if v != "":
			out.append("%s = %s" % [word(name), v])
	return out


# What a scene has in a field of the type, one of the lowering's own: "" for what it can't say, which starts as its class has it
func _scene_value(type: String, v: Variant) -> String:
	if type.begins_with("Enum:"):
		return "%s(%s)" % [_enums[type.substr(5)].purr, _whole(v)] if v is int else ""
	if type == "PlayerID":
		return ("PlayerID(%d)" % (v - 1) if v > 0 else "default") if v is int else ""
	var of := parse_generic(type)
	if of.size() == 2 and v is Array:
		var items: Array = v.map(func(one: Variant) -> String: return _scene_value(of[1], one))
		return "[%s]" % ", ".join(items) if not "" in items else ""
	if of.size() == 3 and v is Dictionary:
		var pairs: Array = v.keys().map(func(k: Variant) -> Array: return [_scene_value(of[1], k), _scene_value(of[2], v[k])])
		return "[%s]" % ", ".join(pairs.map(func(p: Array) -> String: return "%s: %s" % p)) if not pairs.any(func(p: Array) -> bool: return "" in p) else ""
	return _value(v)


# ...and in a .purr struct, whose fields are each a property of the node: `stats__armor`. `own`: the component's fields, none of
# which is one of those
func _scene_struct(type: String, path: String, values: Dictionary, own: Dictionary) -> String:
	var fields := PackedStringArray()
	for name: String in shared_types[type].fields:
		var at := path + "__" + name
		var of: String = shared_types[type].fields[name]
		var held := ""
		if shared_types.has(of) and not _enums.has(of):
			held = _scene_struct(of, at, values, own)
		elif not own.has(at):
			held = _scene_value(of, values.get(at))
		if held != "":
			fields.append("%s = %s" % [word(name), held])
	return "%s { %s }" % [type, ", ".join(fields)] if not fields.is_empty() else ""


## What nodes of the match can bring in it: `classes`, those they are with those they extend, and `scenes`, the paths of those
## that they or their code name, and so on. The scripts lowered are all the project's, and one on none of them never runs in this
## match. Each is true, or false for one that is only there if something calls a function any code may call
func _reach(nodes: Array) -> Dictionary:
	var classes := {}
	var paths := {}
	var said := {}   # the scenes something is known to name
	for by: String in _code_scenes:
		said.merge(_code_scenes[by])
	var take := func(left: Array, next: Array, sure: bool) -> void:
		while not left.is_empty() or not next.is_empty():
			while not next.is_empty():
				var path: String = next.pop_back()
				if not paths.has(path) and _scene_index.has(path):
					paths[path] = sure
					var info: Dictionary = _scene_info[_scene_index[path]]
					left.append_array([info] + info.get("nested", []))
			if left.is_empty():
				return
			var n: Dictionary = left.pop_back()
			next.append_array(_scenes_named(n))
			for cls: String in _classes_on(n):
				if not classes.has(cls):
					classes[cls] = sure
					next.append_array(_code_scenes.get(cls, {}).keys())
	for info: Dictionary in _scene_info:
		for n: Dictionary in [info] + info.get("nested", []):
			for path in _scenes_named(n):
				said[path] = true
	take.call(nodes.duplicate(), _scene_index.keys().filter(func(path: String) -> bool: return not said.has(path)), true)
	take.call([], _code_scenes.get("", {}).keys(), false)
	return {"classes": classes, "scenes": paths}


# The scenes that a node, its components and its spawner have in the Inspector, in a list and a data file too
static func _scenes_named(n: Dictionary) -> Array:
	var out := {}
	if n.has("spawner"):
		out[n.spawner.path] = true
	var left: Array = [n.get("fields", {})]
	for part: Dictionary in n.get("components", []):
		left.append(part.get("fields", {}))
	var seen := {}
	while not left.is_empty():
		var v: Variant = left.pop_back()
		if typeof(v) == TYPE_OBJECT and not is_instance_valid(v):   # (a node of the scene as it was read, which is gone)
			continue
		if v is PackedScene:
			out[v.resource_path] = true
		elif v is Array:
			left.append_array(v)
		elif v is Dictionary:
			left.append_array(v.keys() + v.values())
		elif v is Resource and v.get_script() != null and not seen.has(v):
			seen[v] = true
			for its: Dictionary in v.get_property_list():
				if its.usage & PROPERTY_USAGE_SCRIPT_VARIABLE:
					left.append(v.get(its.name))
	return out.keys()


## `scene_of` one that code names. `by`: whose it is, as `navigation_asks` says it
func scene_in_code(path: String, by: String) -> int:
	if not _code_scenes.has(by):
		_code_scenes[by] = {}
	_code_scenes[by][path] = true
	return scene_of(path)


## Whether code loads a scene by a path worked out as the game runs, or asks for every scene of a class
func finds_scenes() -> bool:
	return not _paths_asked.is_empty()


## The number of the scene at `path`, the text of one worked out as the game runs. `by` as in `scene_in_code`
func scene_by_path(path: String, by: String) -> String:
	_paths_asked[by] = true
	return "GodotScenes.Named(%s)" % path


## The numbers of every scene of the project with a `cls` at its root (Simulated.scenes). `by` as in `scene_in_code`
func scenes_of(cls: String, by: String) -> String:
	_paths_asked[by] = true
	_listed_scenes[cls] = true
	return "GodotScenes.Every%s()" % cls


# The scenes such a path may name, and those of the classes whose scenes code asks for: each of the project's whose root is of
# a class that code instantiates, or of one asked for. The runner loads one
# as it's first made (`found`), as a game may have hundreds and make a few
func _find_scenes() -> void:
	if _paths_asked.is_empty() or not scenes_finder.is_valid():
		return
	var roots := {}
	for cls: String in _classes:
		if _classes[cls].chain.any(func(c: String) -> bool: return _spawned.has(c) or _listed_scenes.has(c)):
			roots[_classes[cls].file] = true
	var found: Dictionary = scenes_finder.call(roots)
	var paths := found.keys()
	paths.sort()   # in one order on every machine, whatever its disk's
	_finding = true
	for path: String in paths:
		if not _scene_index.has(path):
			var said := errors.size()
			_scenes_read[path] = found[path]
			scenes[scene_of(path)]["found"] = true
			_let_off(_scene_index[path], said)
		for by: String in _paths_asked:
			scene_in_code(path, by)
	_finding = false


# A found scene that the match can't have, by what `errors` has since `said`, is a warning and left out: it may be half made,
# with nothing that makes it yet. Whether it was
func _let_off(i: int, said: int) -> bool:
	if not scenes[i].get("found", false) or errors.size() == said:
		return false
	for e: Dictionary in errors.slice(said):
		_warn(e.merged({"file": scenes[i].path, "line": 0, "col": 0,
			"message": "`load` can't give this scene to simulated code until this is mended: " + e.message}, true))
	errors.resize(said)
	scenes[i]["unfit"] = true
	return true


# The nodes of a scene code can instantiate, its root first
func _nodes_made(path: String) -> Array:
	if not _scenes_read.has(path):
		_scenes_read[path] = scene_reader.call(path) if scene_reader.is_valid() else {}
	return [_scenes_read[path]] + _scenes_read[path].get("nested", [])


## The index of a scene code can instantiate, read the first time it's named
func scene_of(path: String) -> int:
	if _scene_index.has(path):
		if not _finding:
			scenes[_scene_index[path]].erase("found")   # a node's field holds it, so it's loaded with that node
		return _scene_index[path]
	var i := scenes.size()
	_scene_index[path] = i
	var info: Dictionary = _nodes_made(path)[0]
	scenes.append({"path": path, "class": info.get("class", "")})
	_scene_info.append(info)
	if info.get("body", {}).size() > 0:
		physics = true
	if ([info] + info.get("nested", [])).any(func(n: Dictionary) -> bool: return n.get("tilemap", {}).get("collides", false)):
		tiles.colliding = true
		physics = physics or tiles.used
	# Its own scene fields name scenes too
	if _classes.has(info.get("class", "")):
		_field_values(info.class, info.get("fields", {}))
	return i


# The player spawners of the match's scenes (PurrLowerSpawner): each given its scene's number, and what is wrong with one
# said. {any: whether there is one, made: the scenes they spawn, for PurrLowerSpawner.text}
func _spawners(scene: Array) -> Dictionary:
	var made := {}
	var any := false
	var was := _file
	for k in maxi(levels.size(), 1):
		_file = levels[k].path if k > 0 else _scene_file()
		for n: Dictionary in levels[k].scene if k > 0 else scene:
			if not n.has("spawner"):
				continue
			any = true
			if n.spawner.path == "":
				warnings.append({"file": _file, "line": 0, "col": 0, "code": PurrLowerSpawner.CODE, "message": PurrLowerSpawner.empty(n)})
				continue
			var number := scene_of(n.spawner.path)
			var cls: String = _scene_info[number].get("class", "")
			if not _classes.has(cls):
				cls = ""
			var problem := PurrLowerSpawner.problem(n, cls, cls != "" and put_flat(_classes[cls].base))
			if problem != "":
				_error(0, 0, PurrLowerSpawner.CODE, problem)
				continue
			n.spawner["scene"] = number
			if not _spawned.has(cls):
				_spawned[cls] = {"file": _file, "line": 0, "col": 0}
			var flat_scene := put_flat(_classes[cls].base)
			var at := "flatPosition, flatRotation" if flat_scene else "position, rotation"
			made[number] = {"number": number, "flat": flat_scene,
				"spawn": "return GodotScenes.Spawn%s(%d, %s, GodotScenes.%s(%d, out _, out _), true, owner%s);" % [cls, number, at, cls, number, ", default" if made_angles(cls) else ""]}
	_file = was
	return {"any": any, "made": made.values()}


## Whether what makes a scene as a `cls` is given its root's angles beside how it's turned. (In 2D that's its angle)
func made_angles(cls: String) -> bool:
	return not put_flat(_classes[cls].base) and angles.keeps([cls])


# What a scene code instantiates holds, joined and looked over once, whatever classes code makes it as
func _link_scene(i: int, info: Dictionary) -> void:
	var path: String = scenes[i].path
	var nested: Array = info.get("nested", [])
	PurrLowerVehicle.link(self, [info] + nested, path)
	PurrLowerShape.link(self, [info] + nested, path)
	PurrLowerNode.link(self, nested, path, info)
	PurrLowerRay.link(self, nested, path, info)
	tiles.settle(nested, path, info)
	_unlike_godot(PurrLowerCarried.settle(nested, info.merged({"path": "."}, true), moves, _classes_on, _links_on), path)
	navigation.settle(path, nested, info)
	_on_a_body(info, path)
	_check_unresolved_links(info, path)
	for under in nested:
		_keeps_nested(under, path, true)
		_on_a_body(under, path)
		_check_unresolved_links(under, path)


# For each class code instantiates: its scenes' values, and the Spawn of each (GodotScenes)
func _scenes_code() -> void:
	if _spawned.is_empty() and _paths_asked.is_empty():
		return
	_emit("\n// The scenes code instantiates: each one's root as the scene has it, spawned where the code puts it\nnamespace GodotScenes\n{", "", 0)
	var held := {}   # each scene looked at: whether its shapes are right
	var whole := {}   # ...and whether it's a prefab: one with anything under its root
	for cls in _spawned:
		var values := PackedStringArray()
		var spawns := PackedStringArray()
		var flat := put_flat(_classes[cls].base)
		var turned := made_angles(cls)
		var place := "float2 position, float rotation" if flat else "float3 position, quaternion rotation"
		var pose_out := "out float2 position, out float rotation" if flat else "out float3 position, out quaternion rotation"
		for i in scenes.size():
			var info: Dictionary = _scene_info[i]
			# One whose root's class extends this one is one of these too: `as Enemy` of a scene with a Ghost
			var root: String = info.get("class", "")
			if scenes[i].get("unfit", false) or not _classes.has(root) or not _classes[root].chain.has(cls):
				continue
			_placing = scenes[i].path
			var before := [errors.size(), _out.size(), values.size(), spawns.size()]
			if not held.has(i):
				_link_scene(i, info)
				held[i] = _shapes_held(info, scenes[i].path)
			var at := _float2(info.get("position", Vector2.ZERO)) if flat else _float3(info.get("position", Vector3.ZERO))
			var turn := _float(info.get("angle", 0.0)) if flat else _quat(info.get("rotation", Quaternion.IDENTITY))
			values.append("        if (scene == %d)\n        {\n            position = %s;\n            rotation = %s;\n            return %s { %s };\n        }" % [
				i, at, turn, cls, ", ".join(_field_values(cls, info.get("fields", {})))])
			if not held[i]:
				if _let_off(i, before[0]):
					values.resize(before[2])
				continue
			if not whole.has(i):
				var text := _prefab(i, info)
				whole[i] = not text.is_empty()
				if whole[i]:
					_emit("\n".join(Array(text).map(func(line: String) -> String: return "    " + line)) + "\n", "", 0)
			var parts: Array
			var after := ""
			if whole[i]:   # its place and what code gave it, over what the prefab has
				var links := _root_links(info, cls)
				parts = [PurrLowerScene.prefab_of(scenes[i].path), _put_at(info)]
				if info.get("angles", false) and (flat or turned):
					parts.append(_angles_at(info, "rotation") if flat else "angles")
				if links.is_empty():
					parts.append("value")
				else:
					after = _given_line("made", cls, links, "value")
			else:
				parts = _of_root(i, info, "position", "rotation", {cls: "value"})
				if turned and "Godot.KeptAngles" in parts:
					parts[parts.find("Godot.KeptAngles")] = "angles"
			var owned := ", ".join(parts + ["Owner { player = owner }"])
			if after == "":
				spawns.append("        if (scene == %d)\n        {\n            if (owned) return Spawn(%s);\n            return Spawn(%s);\n        }" % [i, owned, ", ".join(parts)])
			else:
				spawns.append("        if (scene == %d)\n        {\n            mut Entity made = default;\n            if (owned) made = Spawn(%s);\n            else made = Spawn(%s);\n            %s\n            return made;\n        }" % [i, owned, ", ".join(parts), after])
			if _let_off(i, before[0]):
				_out.resize(before[1])
				_from.resize(before[1])
				values.resize(before[2])
				spawns.resize(before[3])
		_placing = ""
		if spawns.is_empty():
			if values.is_empty():   # (what is wrong with its scene is said, where it has one)
				var site: Dictionary = _spawned[cls]
				_file = site.file
				_error(site.line, site.col, "PGD0063", "No scene has a %s root. Assign its PackedScene in the Inspector or preload the scene." % cls)
				_file = ""
			continue
		_emit("    %s %s(int scene, %s)\n    {\n%s\n        position = default;\n        rotation = %s;\n        return %s { };\n    }" % [
			cls, cls, pose_out, "\n".join(values), "0.0" if flat else "quaternion.identity", cls], "", 0)
		_emit("    Entity Spawn%s(int scene, %s, %s value, bool owned, PlayerID owner%s)\n    {\n%s\n        Debug.Log($\"Purr: no scene with a %s at its root is number {scene}: set the PackedScene in the Inspector\");\n        return default;\n    }" % [
			cls, place, cls, (", Godot.KeptAngles angles" if turned else "") + (", int given = 0" if _given_nodes.has(cls) else ""), "\n".join(spawns), cls], "", 0)
	if not _paths_asked.is_empty():
		_emit(_named_scenes(), "", 0)
	for i in scenes.size():
		var root: String = _scene_info[i].get("class", "")
		if finds_scenes() and _classes.has(root) and not scenes[i].get("unfit", false):
			scenes[i]["of"] = _classes[root].chain   # (Simulated.scenes on this machine)
	for cls: String in _listed_scenes:
		var its := range(scenes.size()).filter(func(i: int) -> bool: return cls in scenes[i].get("of", []))
		its.sort_custom(func(a: int, b: int) -> bool: return scenes[a].path < scenes[b].path)
		_emit("    List<int> Every%s()\n    {\n        return [%s];\n    }" % [cls, ", ".join(its)], "", 0)
	_emit("}", "", 0)


# `load(path)` of a path worked out as the game runs: the number of the scene there, -1 (null) where there's none
func _named_scenes() -> String:
	var lines := PackedStringArray()
	for i in scenes.size():
		var root: String = _scene_info[i].get("class", "")
		if not scenes[i].get("unfit", false) and _classes.has(root) and _classes[root].chain.any(func(c: String) -> bool: return _spawned.has(c)):
			lines.append("        if (path == \"%s\") return %d;" % [_escape_str(scenes[i].path), i])
	return "    int Named(string path)\n    {\n%s\n        Debug.Log($\"Purr: load(\\\"{path}\\\") found no scene that simulated code can make: there's none there, or its root isn't a %s\");\n        return -1;\n    }" % [
		"\n".join(lines), " or a ".join(_spawned.keys())]


# The components of the root of the scene code makes as number `i`, put at `at` and turned by `turn`, those of its classes as
# the scene has them but where `given` says another
func _of_root(i: int, info: Dictionary, at: String, turn: String, given := {}) -> Array:
	var root: String = info["class"]
	var parts := _place(info, at, turn)
	for c in _classes[root].chain:
		parts.append(given[c] if given.has(c) else _class_values(c, info))
	var anim_desc: Dictionary = info.get("animator", {})
	if _animator_classes.has(root) or not anim_desc.is_empty():
		parts.append(_animated(root, anim_desc))
	var comps := []
	var animated := curves.component(self, info, {}, info.path) if PurrLowerCurves.by_itself(info) else ""
	if animated != "":
		parts.append(animated)
	parts.append_array(_component_values(info, comps, {"part_node": -1}))
	if not comps.is_empty():
		scenes[i]["components"] = comps + scenes[i].get("components", []).filter(func(comp: Dictionary) -> bool: return comp.part_node != -1)
	parts.append_array(navigation.of_made_root(scenes[i].path))
	if info.has("ray"):
		parts.append(PurrLowerRay.component(self, info.ray, {}))
	parts.append_array(tiles.components(self, info))
	parts.append("GodotScene { scene = %d }" % i)
	if not info.get("body", {}).is_empty() and BASES.get(_classes[root].base, "") == "":
		parts.append("Godot.BodyRoot")
	if turns:
		parts.append_array(PurrLowerOff.components(info, {"mode": info.get("off", {}).get("mode", 0), "between": 0}, true))
	return parts + PurrLowerScene.owner(self, info, {})


# What puts the root of a prefab where code says, over what the prefab has
func _put_at(info: Dictionary) -> String:
	if info.get("body", {}).is_empty():
		return "Transform { localPosition = float3(position.x, position.y, 0.0), localRotation = quaternion.AxisAngle(float3(0.0, 0.0, 1.0), rotation) }" if info.get("flat", false) \
			else "Transform { localPosition = position, localRotation = rotation }"
	return "%s.Body { position = position, %s = rotation }" % [box(), "angle" if info.get("flat", false) else "rotation"]


# The fields of a scene's root's class `cls` that the scene fills with its own nodes, as link_line takes them
func _root_links(info: Dictionary, cls: String) -> Array:
	var links: Dictionary = info.get("links", {})
	return links.keys().filter(func(name: String) -> bool: return _links_in(cls, name)).map(func(name: String) -> Array: return [name, "[]" if links[name] is Array else ""])


# The scene code instantiates as number `i`, as the prefab it is; [] for one that is its root and no more. The runner finds
# the nodes it shows by Godot.ScenePart, in the root's node
func _prefab(i: int, info: Dictionary) -> PackedStringArray:
	var nested: Array = info.get("nested", [])
	var path: String = scenes[i].path
	var walked: bool = navigation.of_made(path) != ""
	if nested.is_empty() and _linked(info).is_empty() and not PurrLowerShape.any(info) and _parts(info).is_empty() and (info.get("body", {}).is_empty() or not walked):
		return []
	var flat: bool = info.get("flat", false)
	var shown := []   # the runner's, by Godot.ScenePart.node: {path, class, parent (its index here, -1 for the root)}
	var at := {}      # a shown node's path: its place there
	var scene_comps := []
	_parted = true
	var part := func(node: int) -> String: return "Godot.ScenePart { root = this.root, node = %d }" % (node + i * PART_SCENE if node >= 0 else -1)
	var root := info.merged({"path": ".", "scale": info.get("scale", Vector2.ONE if flat else Vector3.ONE)}, true)
	var out := PurrLowerScene.tree(self, PurrLowerScene.prefab_of(path), path, nested, {
		"held": func(n: Dictionary) -> bool: return _held(n, path),
		"values": func(n: Dictionary) -> Array: return _own_values(n) + _component_values(n, scene_comps, {"part_node": shown.size()}),
		"node_of": func(n: Dictionary) -> String:
			if _still(n):
				return part.call(-1)   # not shown; it goes with the root (Godot_PartsGo)
			at[n.path] = shown.size()
			shown.append(_scaled({"path": n.path, "class": PurrLowerObstacle.shown_as(navigation, n), "parent": at.get(PurrLowerCarried.up(n), -1)}, n))
			return part.call(shown.size() - 1),
		"shape_of": func(shape: String) -> String:
			if shape == "":
				return part.call(-1)
			shown.append({"path": shape, "class": "Godot.CollisionShape", "parent": -1})
			return part.call(shown.size() - 1),
		"fields": _linked,
		"links": func(n: Dictionary, names: Dictionary) -> Array: return _links(n, names, path),
		"joint": func(j: Dictionary, bodies: Dictionary, world: String) -> Array: return _joint(j, bodies, world, path),
	}, {"node": root, "walked": walked,
		"parts": _of_root(i, info, "float2(0.0, 0.0)" if flat else "float3(0.0, 0.0, 0.0)", "0.0" if flat else "quaternion.identity")})
	scenes[i]["parts"] = shown
	scenes[i]["components"] = scenes[i].get("components", []) + scene_comps
	if scenes[i].components.is_empty():
		scenes[i].erase("components")
	return out


## Whether code that makes a node of this base puts it in 2D: at a float2, turned by an angle
static func put_flat(base: String) -> bool:
	return base in FLAT_BASES or base == "SimulatedIdentity2D"


# A node's Transform where it's put, a body's too where a simulated node is nested under it (Godot_FollowBody): a 2D
# one's place is a float2 and its turn an angle
static func _carried_at(n: Dictionary, at: String, turn: String) -> String:
	if n.get("flat", false):
		return "Transform { localPosition = float3((%s).x, (%s).y, 0.0), localRotation = quaternion.AxisAngle(float3(0.0, 0.0, 1.0), %s), localScale = float3(%s, %s, 1.0) }" % [
			at, at, turn, _float(n.scale.x), _float(n.scale.y)]
	return "Transform { localPosition = %s, localRotation = %s, localScale = %s }" % [at, turn, _float3(n.scale)]


## What a view call takes: values a `[Shown]` event carries and the runner hands a function as Godot's own
const VIEW_CALL_TYPES := ["int", "float", "bool", "String", "Vector2", "Vector3", "Vector4", "Vector2i", "Vector3i", "Quaternion", "Color",
	"Rect2", "Rect2i", "AABB", "Entity", "PlayerID"]


# `#@view_call` above `func _play_hit`, or `#@view_call @verified`: a local
# function that simulated code calls. Its call is a `[Shown]` event of Godot.Views (PurrLowerCtx._view_call_send), and
# the runner plays the function for it as it plays a `Simulated.view` lambda (godot.json `views`).
func _bind_view_call(c: Dictionary, info: Dictionary, vc: Dictionary, is_system: bool) -> void:
	var kind: String = vc.kind
	if vc.args.size() != 1 or vc.args[0].k != "name" or not vc.chain.is_empty():
		_error(vc.line, vc.col, "PGD0108", "`Simulated.%s` takes one function of this script. Write `%s` above that function instead." % [kind, AS_MARK[kind]])
		return
	var fn_name: String = vc.args[0].id
	var found := {}
	for f in c.funcs:
		if f.name == fn_name:
			found = f
	if found.is_empty():
		_error(vc.args[0].line, vc.args[0].col, "PGD0108", "%s has no function `%s`. Write `func %s(...) -> void:` in this script, with `%s` above it." % [c.name, fn_name, fn_name, AS_MARK[kind]])
		return
	if not fn_name.begins_with("_"):
		_error(found.line, 1, "PGD0108", "A view call is local code, so its name starts with `_`. Rename `%s` to `_%s`." % [fn_name, fn_name])
		return
	if info.view_calls.has(fn_name):
		_error(vc.line, vc.col, "PGD0108", "`%s` is a view call already. Keep one: `#@view_call`, or `#@view_call @verified`." % fn_name)
		return
	if not found.get("view_call", false):
		_error(vc.line, vc.col, "PGD0108", "`%s` is a view call, and `#@on`, `#@simulate` or `#@command` runs it too. Give the view call a function of its own." % fn_name)
		return
	if is_system and not found.get("static", false):
		_error(found.line, 1, "PGD0098", "Make `%s` a `static func`. %s extends SimulatedSystem." % [fn_name, c.name])
		return
	if found.ret != "" and found.ret != "void":
		_error(found.line, 1, "PGD0108", "`%s` is a view call: it runs after the tick and returns nothing. Write `-> void`." % fn_name)
		return
	var params := []
	var ev_fields := []
	var names := PackedStringArray()
	for pi in found.params.size():
		var p: Dictionary = found.params[pi]
		var ptype: String = p.type
		var given = p.get("default")
		if ptype == "" and given != null:
			ptype = PurrGDParser._literal_type(given)
		if ptype == "":
			_error(p.line, p.col, "PGD0108", "Give `%s` a type, so the match knows what to send: `%s: int`." % [p.name, p.name])
			return
		var vckey := "view_call:%s.%s.%d" % [c.name, fn_name, pi]
		if _player_types.has(vckey):
			ptype = _apply_player_type(ptype, _player_types[vckey])
		var ctype := _ctx_type(ptype, c.name)
		var carried: bool = ctype in VIEW_CALL_TYPES or ctype.begins_with("Enum:") or ctype.begins_with("Entity:")
		var purr: String = purr_of_ctx(ctype) if carried else ""
		if purr == "":
			_error(p.line, p.col, "PGD0108", "A view call can't take `%s: %s`. Pass a number, a bool, a String, a vector, a Quaternion, a Color, an enum or a simulated node." % [p.name, ptype])
			return
		if given != null and not _view_call_default(given):
			_error(p.line, p.col, "PGD0108", "The default of `%s` must be a literal such as `1`, `0.5`, `true` or `\"hit\"`: every call sends it." % p.name)
			return
		var field := "a%d" % params.size()
		params.append({"name": p.name, "type": ctype, "preset": given})
		ev_fields.append({"name": field, "purr": purr})
		names.append(field)
		nobody.shown("Godot.Views.%s_%s" % [c.name, fn_name], field, ctype, vckey)
	nobody.hands(c.name, fn_name, range(params.size()).map(func(pi: int) -> String: return "view_call:%s.%s.%d" % [c.name, fn_name, pi] if params[pi].type == "PlayerID" else ""))
	var ev_name := "%s_%s" % [c.name, fn_name]
	var is_static: bool = found.get("static", false)
	info.view_calls[fn_name] = {"cls": c.name, "fn": fn_name, "event": ev_name, "line": info.view_calls.size(), "params": params, "is_static": is_static,
		"verified": kind == "view_call_verified"}
	_view_events.append({"name": ev_name, "fields": ev_fields, "file": c.file, "line": found.line})
	var played: String = ("load(\"%s\").%s(%s)" % [c.file, fn_name, ", ".join(names)]) if is_static else ("_self.%s(%s)" % [fn_name, ", ".join(names)])
	views["Godot.Views." + ev_name] = {"fn": "c_" + ev_name, "params": Array(names), "body": played, "verified": kind == "view_call_verified"}


static func _view_call_default(e: Dictionary) -> bool:
	if e.k == "unary":
		return e.e.k == "num"
	return e.k in ["num", "bool", "str"]


## The view call `name` of `cls` (a simulated class, with the classes it extends, or a SimulatedSystem): {} for none
func view_call_of(cls: String, name: String) -> Dictionary:
	if _classes.has(cls):
		var holder := declaring(cls, "view_calls", name)
		return _classes[holder].view_calls[name] if holder != "" else {}
	if _systems.has(cls):
		return _systems[cls].view_calls.get(name, {})
	return {}


# `[Shown]` events emitted for `Simulated.view(func(): ...)` and `Simulated.view_verified(func(): ...)`
func _view_events_code() -> void:
	if _view_events.is_empty():
		return
	_emit("\n// View lambdas sent from simulated code to this machine (Simulated.view / Simulated.view_verified)\nnamespace Godot.Views\n{", "", 0)
	for ev in _view_events:
		var fields := PackedStringArray(["Entity self;", "int line;"])
		for f in ev.fields:
			fields.append("%s %s;" % [f.purr, f.name])
		_emit("    [Shown] event %s { %s }" % [ev.name, " ".join(fields)], ev.file, ev.line)
	_emit("}", "", 0)


# What the runner hears of Purr's own events, as predicted and as verified, for this machine's code: players joining
# and leaving (Simulated.player_joined / player_left) and a simulated node's entity made and destroyed (its spawned /
# destroyed). An entity's own as predicted is the match's where it has a `with` filter, the local world's without:
# one each for the main scene's nodes and the scenes code instantiates, where the game has them.
func _heard_taps() -> void:
	_emit("\n// What this machine's code hears of Purr's own events (the runner's signals)", "", 0)
	for e in ["PlayerJoined", "PlayerLeft", "Spawned", "Destroyed", "Shown", "Hidden"]:
		if e == "Spawned" and (uses_chunks or uses_visibility):
			continue
		if e in ["Spawned", "Destroyed", "Shown", "Hidden"]:
			if not nodes.is_empty():
				_emit("[Embed] local event(%s heard) PurrEmbed_%s_GodotSource(with GodotSource) { }" % [e, e], "", 0)
			if not _spawned.is_empty():
				_emit("[Embed] local event(%s heard) PurrEmbed_%s_GodotScene(with GodotScene) { }" % [e, e], "", 0)
			if _parted:
				_emit("[Embed] local event(%s heard) PurrEmbed_%s_GodotPart(with Godot.ScenePart) { }" % [e, e], "", 0)
		else:
			_emit("[Embed] local event(%s heard) PurrEmbed_%s() { }" % [e, e], "", 0)
		_emit("[Embed] local event(verified %s heard) PurrEmbed_%s_Verified() { }" % [e, e], "", 0)
	var tap_keys := _changed_taps.keys()
	tap_keys.sort()
	for tk in tap_keys:
		_emit(_changed_taps[tk], "", 0)


func _godot_helpers() -> void:
	for key in _class_helpers:
		_emit("\n" + _class_helpers[key], "", 0)
	if _helpers_used.is_empty() and _extra_helpers.is_empty() and _body_tags.is_empty():
		return
	var before := _out.size()
	_emit("\n// What the scripts call of Godot's nodes, on another entity\nnamespace Godot\n{", "", 0)
	var opened := _out.size()
	for tag in _body_tags:
		if tag != "Area":   # which is packages/godot's
			_emit("    component %s { }" % tag, "", 0)
	# `Expected(e);` is for a helper that would stay silent of a node that isn't there: purrc says so at the script's line,
	# where nothing tested it
	if _helpers_used.has("OwnerOf"):
		_emit("    PlayerID OwnerOf(World world, Entity e)\n    {\n        Expected(e);\n        if (world.TryGet<Owner>(e, out var o)) return o.player;\n        return default;\n    }", "", 0)
	if _helpers_used.has("IsPhysicsBody"):
		_emit("    bool IsPhysicsBody(World world, Entity e)\n    {\n        return world.Has<%s.Body>(e) && !world.Has<Godot.Area>(e);\n    }" % box(), "", 0)
	# A node's axes, `basis * v`: a body's are in the world, turned and not scaled; another's are under its parents'
	if _helpers_used.has("Above"):
		_emit("    float3 Above(World world, Entity e, float3 v) // Turned and scaled by its parents\n    {\n        var above = world.ParentToWorld(e);\n        return above.c0.xyz * v.x + above.c1.xyz * v.y + above.c2.xyz * v.z;\n    }", "", 0)
	if _helpers_used.has("Within"):
		_emit("    float3 Within(World world, Entity e, Transform t, float3 p) // Node3D.to_local: p by the node's own axes\n    {\n        var above = world.ParentToWorld(e);\n        float3 x = t.localRotation * float3(t.localScale.x, 0.0, 0.0);\n        float3 y = t.localRotation * float3(0.0, t.localScale.y, 0.0);\n        float3 z = t.localRotation * float3(0.0, 0.0, t.localScale.z);\n        float3 a = above.c0.xyz * x.x + above.c1.xyz * x.y + above.c2.xyz * x.z;\n        float3 b = above.c0.xyz * y.x + above.c1.xyz * y.y + above.c2.xyz * y.z;\n        float3 c = above.c0.xyz * z.x + above.c1.xyz * z.y + above.c2.xyz * z.z;\n        float3 o = t.localPosition;\n        float3 d = p - (above.c3.xyz + above.c0.xyz * o.x + above.c1.xyz * o.y + above.c2.xyz * o.z);\n        float3 bc = Math.Cross(b, c);\n        return float3(Math.Dot(d, bc), Math.Dot(d, Math.Cross(c, a)), Math.Dot(d, Math.Cross(a, b))) / Math.Dot(a, bc);\n    }", "", 0)
	var wheels := func(helper: String) -> String: return PurrLowerVehicle.placed(helper) if uses_vehicles and PurrLowerVehicle.PLACED.has(helper) else ""
	if _helpers_used.has("WithinOf"):
		_emit("    float3 WithinOf(World world, Entity e, float3 p)\n    {\n        Expected(e);\n%s        if (world.TryGet<Transform>(e, out var t)) return Godot.Within(world, e, t, p);\n        return default;\n    }" % (("        if (world.TryGet<Box3D.Body>(e, out var b)) return Math.Inverse(b.rotation) * (p - b.position);\n" if physics else "") + wheels.call("WithinOf")), "", 0)
	var of_body := "        if (world.TryGet<Box3D.Body>(e, out var b)) return b.rotation * v;\n" if physics else ""
	if _helpers_used.has("BasisOf"):
		_emit("    float3 BasisOf(World world, Entity e, float3 v)\n    {\n        Expected(e);\n%s        if (world.TryGet<Transform>(e, out var t)) return %s * (%s * v);\n        return default;\n    }" % [of_body + wheels.call("BasisOf"), PurrLowerPlain.read_of(self, "t.localRotation"), PurrLowerPlain.read_of(self, "t.localScale")], "", 0)
	if _helpers_used.has("GlobalBasisOf"):
		_emit("    float3 GlobalBasisOf(World world, Entity e, float3 v)\n    {\n        Expected(e);\n%s        if (!world.Has<Transform>(e)) return default;\n        var at = world.LocalToWorld(e);\n        return at.c0.xyz * v.x + at.c1.xyz * v.y + at.c2.xyz * v.z;\n    }" % (of_body + wheels.call("GlobalBasisOf")), "", 0)
	if _helpers_used.has("GlobalRotationOf"):
		_emit("    quaternion GlobalRotationOf(World world, Entity e)\n    {\n        Expected(e);\n%s        if (!world.Has<Transform>(e)) return quaternion.identity;\n        return Godot.TurnOf(world.LocalToWorld(e));\n    }" % (of_body.replace("b.rotation * v", "b.rotation") + wheels.call("GlobalRotationOf")), "", 0)
	# Another 2D node's place and angle: a body's is its body's (in the world, under nothing), any other's its
	# Transform's, the world's through LocalToWorld (zero once it's gone)
	var body_2d := "        if (world.TryGet<Box2D.Body>(e, out var b)) return b.%s;\n" if flat else ""
	var reads_2d := {"PositionOf2D": ["float2", "position", "if (world.Has<Transform>(e)) return world.LocalToWorld(e).c3.xy;", "default"],
		"LocalPositionOf2D": ["float2", "position", "if (world.TryGet<Transform>(e, out var t)) return %s;" % PurrLowerPlain.read_of(self, "t.localPosition.xy"), "default"],
		"AngleOf2D": ["float", "angle", "if (world.TryGet<Transform>(e, out var t)) return Math.Atan2(2.0 * (t.localRotation.value.w * t.localRotation.value.z + t.localRotation.value.x * t.localRotation.value.y), 1.0 - 2.0 * (t.localRotation.value.y * t.localRotation.value.y + t.localRotation.value.z * t.localRotation.value.z));" if plain.is_empty()
			else "if (world.TryGet<Transform>(e, out var t)) return Godot.Angle(%s);" % PurrLowerPlain.read_of(self, "t.localRotation"), "0.0"],
		"ScaleOf2D": ["float2", "", "if (world.TryGet<Transform>(e, out var t)) return %s;" % PurrLowerPlain.read_of(self, "t.localScale.xy"), "float2(1.0, 1.0)"],
		"GlobalAngleOf2D": ["float", "angle", "if (world.Has<Transform>(e)) { var at = world.LocalToWorld(e); return Math.Atan2(at.c0.y, at.c0.x); }", "0.0"]}
	for name in reads_2d:
		if _helpers_used.has(name):
			var r: Array = reads_2d[name]
			_emit("    %s %s(World world, Entity e)\n    {\n        Expected(e);\n%s        %s\n        return %s;\n    }" % [r[0], name, body_2d % r[1] if flat and r[1] != "" else "", r[2], r[3]], "", 0)
	var set_body_2d := "        if (world.Has<Box2D.Body>(e))\n        {\n            world.Edit<Box2D.Body>(e, b) { b.%s = v; }\n            return;\n        }\n" if flat else ""
	var sets_2d := {"SetPositionOf2D": ["float2", "position", "", "t.position = float3(v.x, v.y, t.position.z);"],
		"SetLocalPositionOf2D": ["float2", "position", "", PurrLowerPlain.put_of(self, "t.localPosition", "float3(v.x, v.y, t.localPosition.z)")],
		"SetAngleOf2D": ["float", "angle", "", PurrLowerPlain.put_of(self, "t.localRotation", "quaternion.AxisAngle(float3(0.0, 0.0, 1.0), v)")],
		"SetScaleOf2D": ["float2", "", "", PurrLowerPlain.put_of(self, "t.localScale", "v")],
		"SetGlobalAngleOf2D": ["float", "angle", "        quaternion turn = Godot.TurnUnder(world.ParentToWorld(e), v);\n", "t.localRotation = turn;"]}
	for name in sets_2d:
		if _helpers_used.has(name):
			var w: Array = sets_2d[name]
			_emit("    void %s(mut World world, Entity e, %s v)\n    {\n%s%s        world.Edit<Transform>(e, t) { %s }\n    }" % [
				name, w[0], set_body_2d % w[1] if flat and w[1] != "" else "", w[2], w[3]], "", 0)
	# Another node's place: a body's is its body's (in the world), any other's its Transform's, the world's through
	# LocalToWorld (its parents' too)
	var places := {"PositionOf": ["float3", "position", "if (world.Has<Transform>(e)) return world.LocalToWorld(e).c3.xyz;"],
		"LocalPositionOf": ["float3", "position", "if (world.TryGet<Transform>(e, out var t)) return %s;" % PurrLowerPlain.read_of(self, "t.localPosition")],
		"RotationOf": ["quaternion", "rotation", "if (world.TryGet<Transform>(e, out var t)) return %s;" % PurrLowerPlain.read_of(self, "t.localRotation")],
		"ScaleOf": ["float3", "", "if (world.TryGet<Transform>(e, out var t)) return %s;" % PurrLowerPlain.read_of(self, "t.localScale")]}
	for name in places:
		if _helpers_used.has(name):
			var p: Array = places[name]
			var body: String = (("        if (world.TryGet<Box3D.Body>(e, out var b)) return b.%s;\n" % p[1]) if physics and p[1] != "" else "") + wheels.call(name)
			_emit("    %s %s(World world, Entity e)\n    {\n        Expected(e);\n%s        %s\n        return %s;\n    }" % [
				p[0], name, body, p[2], "quaternion.identity" if p[0] == "quaternion" else "default"], "", 0)
	# Another node's place set: its body's (a body is in the world, under nothing), or its Transform's
	var sets := {"SetPositionOf": ["float3", "position", "position"], "SetLocalPositionOf": ["float3", "position", "localPosition"],
		"SetRotationOf": ["quaternion", "rotation", "localRotation"], "SetScaleOf": ["float3", "", "localScale"],
		"SetGlobalRotationOf": ["quaternion", "rotation", "localRotation", "        quaternion own = Godot.TurnUnder(world.ParentToWorld(e), v);\n", "own"]}
	for name in sets:
		if _helpers_used.has(name):
			var p: Array = sets[name]
			var body := ("        if (world.Has<Box3D.Body>(e))\n        {\n            world.Edit<Box3D.Body>(e, b) { b.%s = v; }\n            return;\n        }\n" % p[1]) if physics and p[1] != "" else ""
			_emit("    void %s(mut World world, Entity e, %s v)\n    {\n%s%s        world.Edit<Transform>(e, t) { %s }\n    }" % [name, p[0], body, p[3] if p.size() > 3 else "",
				"t.localRotation = own;" if p.size() > 3 else PurrLowerPlain.put_of(self, "t." + p[2], "v") if p[2] != "position" else "t.position = v;"], "", 0)
	if _helpers_used.has("Impulse"):
		_emit("    void Impulse(mut World world, Entity e, %s impulse, float dt)\n    {\n        Expected(e);\n        if (world.Has<%s.Body>(e)) world.Edit<%s.Body>(e, b) { b.impulse += impulse * Godot.Kept(b.linearDamping, dt); }\n    }" % ["float2" if flat else "float3", box(), box()], "", 0)
	for key in _extra_helpers:
		_emit(_extra_helpers[key], "", 0)
	if _out.size() == opened:   # All it uses is packages/godot's own
		_out.resize(before)
		_from.resize(before)
		return
	_emit("}", "", 0)


## A whole number as a Purr literal: the lowest int and the lowest long are their bits, as `-2147483648` is a long made
## negative, which no int takes
static func _whole(v: int) -> String:
	return "0x80000000" if v == -2147483648 else "0x8000000000000000" if v == -9223372036854775807 - 1 else str(v)


## A Godot value as a Purr literal
static func _value(v) -> String:
	match typeof(v):
		TYPE_BOOL: return "true" if v else "false"
		TYPE_INT: return _whole(v)
		TYPE_FLOAT: return _float(v)
		TYPE_STRING: return "\"%s\"" % _escape_str(v)
		TYPE_VECTOR2: return "float2(%s, %s)" % [_float(v.x), _float(v.y)]
		TYPE_VECTOR3: return _float3(v)
		TYPE_VECTOR2I: return "int2(%s, %s)" % [_whole(v.x), _whole(v.y)]
		TYPE_VECTOR3I: return "int3(%s, %s, %s)" % [_whole(v.x), _whole(v.y), _whole(v.z)]
		TYPE_VECTOR4: return "float4(%s, %s, %s, %s)" % [_float(v.x), _float(v.y), _float(v.z), _float(v.w)]
		TYPE_QUATERNION: return _quat(v)
		TYPE_COLOR: return "Color(%s, %s, %s, %s)" % [_float(v.r), _float(v.g), _float(v.b), _float(v.a)]
		TYPE_RECT2, TYPE_RECT2I, TYPE_AABB: return PurrLowerRects.literal(v)
		TYPE_ARRAY, TYPE_PACKED_INT32_ARRAY, TYPE_PACKED_INT64_ARRAY, TYPE_PACKED_FLOAT32_ARRAY, TYPE_PACKED_FLOAT64_ARRAY, TYPE_PACKED_STRING_ARRAY, \
				TYPE_PACKED_VECTOR2_ARRAY, TYPE_PACKED_VECTOR3_ARRAY, TYPE_PACKED_COLOR_ARRAY:
			var items := PackedStringArray()
			for x in v:
				var s := _value(x)
				if s == "":
					return ""
				items.append(s)
			return "[%s]" % ", ".join(items)
	return ""


static func _escape_str(s: String) -> String:
	return s.replace("\\", "\\\\").replace("\"", "\\\"").replace("\n", "\\n").replace("\r", "\\r").replace("\t", "\\t")


static func _float2(v: Vector2) -> String:
	return "float2(%s, %s)" % [_float(v.x), _float(v.y)]


static func _float3(v: Vector3) -> String:
	return "float3(%s, %s, %s)" % [_float(v.x), _float(v.y), _float(v.z)]


static func _quat(q: Quaternion) -> String:
	return "quaternion(%s, %s, %s, %s)" % [_float(q.x), _float(q.y), _float(q.z), _float(q.w)]



# Godot's world, which a replay of the match is shown by: its z goes the other way than Unity's, and in 2D its y goes down,
# in pixels
static func world_settings(is_flat: bool) -> String:
	return " yDown = true; meter = %d;" % int(PIXELS_PER_METER) if is_flat else " rightHanded = true;"


# How many pixels a meter is in the match, 0 for one in 3D: what the runner says the player's view of a 2D one by
static func pixels(is_flat: bool) -> int:
	return int(PIXELS_PER_METER) if is_flat else 0


# What the game's settings say of its prediction: nothing where it's rollback of everything, which it is by default. The
# range is Rollback's alone
static func prediction_setting(which: int, within: float) -> String:
	if which > 0 and which < PREDICTIONS.size():
		return " prediction = Prediction.%s;" % PREDICTIONS[which]
	return " predictionRange = %s;" % _float(within) if within > 0.0 and is_finite(within) else ""


# ...and of how players join late: nothing where it's Checked for as long as it is by default
static func late_join_setting(which: int, limit: int) -> String:
	if which > 0 and which < LATE_JOINERS.size():
		return " lateJoiners = LateJoiners.%s;" % LATE_JOINERS[which]
	limit = clampi(limit, 1, 3600)
	return " lateJoinLimit = %d;" % limit if limit != DEFAULT_LATE_JOIN_LIMIT else ""


## The ticks a second of a game that says no rate of its own: Godot's (Project Settings > Physics > Common > Physics
## Ticks per Second), in both languages
static func tick_rate() -> int:
	return maxi(Engine.physics_ticks_per_second, 1)


## A float as Purr reads it back to the same 32-bit value
## (GDScript's float is 64-bit: it's rounded to the 32-bit value the match holds, and written as the shortest text
## that reads back to it). Infinity is the largest float, as `Mathf.Inf` is in a C# game's code
static func _float(f: float) -> String:
	f = PackedFloat32Array([f])[0]
	if not is_finite(f):
		return "0.0" if is_nan(f) else "3.4028235E+38" if f > 0 else "-3.4028235E+38"
	var s := var_to_str(f)
	return s if "." in s or "e" in s else s + ".0"


# ---------------------------------------------------------------------------
# The Input Map's actions: which keys an action has is this machine's own (a settings menu rebinds it, an on-screen button
# presses it with Input.action_press), so the runner asks Godot's Input on the player's machine each frame, keeps the
# answers in the local singleton GodotActions and sends them as fields of the player's input, as Unity's and Unreal's are.
# Keys and mouse buttons read by their constants (Input.is_key_pressed) are the devices'.

const ACTION_SINGLETON := "GodotActions"


## The field of the input that `read`, what the runner asks Godot's Input, is: one for each it is asked
func action_field(read: Array, type: String, written: String, file: String, line: int) -> String:
	for f in action_fields:
		if f.read == read:
			return f.name
	var name := "action%d" % action_fields.size()
	action_fields.append({"name": name, "type": type, "read": read, "written": written, "file": file, "line": line})
	return name


# ---------------------------------------------------------------------------
# The player's camera and screen: what simulated code asks of them is worked out on the
# player's machine each frame by the runner's sampler, kept in the local singleton GodotScreen and sent as a field of
# the player's input, GodotInput, which the code reads (`playerInput.screen0`): the owner's for an owned node, the
# host's for one nobody owns, as the devices are. Unity's `Camera.main`, in Godot's words.

const SCREEN_INPUT := "GodotInput"
const SCREEN_SINGLETON := "GodotScreen"
# What Godot's Input can answer: a value past it is a cheat's
const _ACTION_WITHIN := {"strength": "[Clamp(0.0, 1.0)] ", "raw": "[Clamp(0.0, 1.0)] ", "axis": "[Clamp(-1.0, 1.0)] ", "vector": "[Clamp(-1.0, 1.0)] "}
const _SCREEN_PURR := {"Vector3": "float3", "Vector2": "float2", "float": "float", "int": "int", "bool": "bool"}


## The field of the input that `gd` (the sampler's GDScript, `viewport`, `mouse`, `camera_3d` and `camera_2d` named) is:
## one a text, the first place it's written giving its comment
func screen_field(gd: String, type: String, written: String, file: String, line: int) -> String:
	for f in screen_fields:
		if f.gd == gd:
			return f.name
	var name := "screen%d" % screen_fields.size()
	screen_fields.append({"name": name, "type": type, "gd": gd, "written": written, "file": file, "line": line})
	return name


func _screen_types() -> void:
	# (The camera's and the screen's fields go in the one input the match takes, beside its own; of several, in one of their own)
	var taken := _taken_inputs()
	var only: Dictionary = taken[0] if taken.size() == 1 else {}
	var own := not only.is_empty()
	for given in taken:
		if own and not (screen_fields.is_empty() and action_fields.is_empty()):
			break
		_emit("\ninput %s\n{" % given.name, given.file, given.line)
		for f in _input_fields(given):
			_emit(f.text, given.file, f.line)
		_emit("}", given.file, given.line)
	if screen_fields.is_empty() and action_fields.is_empty():
		if own:
			return
		if camera_read:   # the input the code reads the camera of, which every input carries (purrCamera)
			_emit("\n// The player's input, made for the camera every input carries.\ninput %s\n{\n}" % SCREEN_INPUT, "", 0)
		return
	var fields := PackedStringArray()
	if own:
		for f in _input_fields(only):
			fields.append(f.text)
	var copies := PackedStringArray()
	var kept := PackedStringArray()
	var pressed := PackedStringArray()
	for f in action_fields:
		var purr: String = _SCREEN_PURR[f.type]
		# (named as the script wrote it, for what plays the game from its replay file)
		fields.append("    [Reads(%s)] %s%s %s;" % [JSON.stringify(f.written.left(160)), _ACTION_WITHIN.get(f.read[0], ""), purr, f.name])
		copies.append("        %s = actions.%s;" % [f.name, f.name])
		pressed.append("    // %s (%s line %d)\n    %s%s %s;" % [f.written, f.file.get_file(), f.line, "[Gather] " if f.type == "bool" else "", purr, f.name])
	for f in screen_fields:
		var purr: String = _SCREEN_PURR[f.type]
		fields.append("    [Absolute] %s %s;" % [purr, f.name])
		copies.append("        %s = screen.%s;" % [f.name, f.name])
		kept.append("    // %s (%s line %d)\n    %s %s;" % [f.written, f.file.get_file(), f.line, purr, f.name])
	var asked := PackedStringArray()
	var sources := PackedStringArray()
	if not action_fields.is_empty():
		asked.append("reads of the Input Map's actions")
		sources.append(ACTION_SINGLETON + " actions")
	if not screen_fields.is_empty():
		asked.append("asks of the camera and the screen: each where it is, so a guess keeps it")
		sources.append(SCREEN_SINGLETON + " screen")
	_emit("\n// The player's input, %s what the code %s.\ninput %s\n{\n%s\n\n    Sample(%s)\n    {\n%s\n    }\n}" % [
		"the game's own with" if own else "made for", " and ".join(asked), _input_type(), "\n".join(fields), ", ".join(sources), "\n".join(copies)], only.file if own else "", only.line if own else 0)
	if not action_fields.is_empty():
		_emit("\n// The Input Map's actions the simulation's code reads, as Godot's Input has them on the player's machine each frame (the\n// runner asks it, godot.json's `actions`) and sent as the player's input. A [Gather] field keeps a press between two ticks\n// for the next one.\nlocal singleton %s\n{\n%s\n}" % [ACTION_SINGLETON, "\n".join(pressed)], "", 0)
	if screen_fields.is_empty():
		return
	_emit("\n// What the simulation's code asks of the player's camera and screen, worked out on the player's machine each frame\n// (the runner's sampler, godot.json's `screen`) and sent as the player's input: the owner's for a node a player owns,\n// the host's for one nobody owns.\nlocal singleton %s\n{\n%s\n}" % [SCREEN_SINGLETON, "\n".join(kept)], "", 0)


# ---------------------------------------------------------------------------
# The player's inputs a plain script sets (`extends SimulatedInput`, `Purr.set_input`)

func is_input(t: String) -> bool:
	return _inputs.has(t)


func input_named(name: String) -> Dictionary:
	return _inputs.get(name, {})


func _taken_inputs() -> Array:
	return _inputs.values().filter(func(own): return own.taken)


# The Purr type of the input the camera's fields are in: the one the match takes, or, where it takes none or several, the
# one made for them
func _input_type() -> String:
	var taken := _taken_inputs()
	return taken[0].name if taken.size() == 1 else SCREEN_INPUT


# What a function the match calls has the input `name` as: one of several is by its name
func input_param(name: String) -> String:
	return "playerInput" if _taken_inputs().size() < 2 else "playerInput_" + name


# The inputs a function of the match is handed: those its code names, and the one with the camera's fields where it asks that
func _input_params(n: RefCounted) -> Array:
	var out := []
	var several := _taken_inputs().size() > 1
	if n.screen or n.actions or not n.inputs.is_empty() and not several:
		out.append("%s playerInput" % _input_type())
	if several:
		for name in n.inputs:
			out.append("%s %s" % [name, input_param(name)])
	return out


func _declare_input(c: Dictionary) -> void:
	if _reserved_class(c.name):
		_error(c.line, 1, "PGD0102", "`%s` is reserved for a simulation type. Rename the class, for example to `Game%s`." % [c.name, c.name])
	for b in c.bindings + c.commands + c.view_calls + c.misplaced_bindings:
		if b.kind in ["position", "rotation", "match_result"]:
			_error(b.line, b.col, "PGD0117", "`#@%s` is for a node's field, and %s is the player's input. Its fields take `#@absolute`, `#@dont_extrapolate`, `#@accumulate` and `#@precision(0.01)`." % [b.kind, c.name])
			continue
		_error(b.line, b.col, "PGD0117", "%s is the player's input, which the match only reads. Write `#@%s` in the node's script, whose function takes the input as a parameter." % [c.name, "simulate" if b.kind == "on" else AS_MARK[b.kind].trim_prefix("#@")])
	for m in c.filters:
		_error(m.line, m.col, "PGD0117", "%s is the player's input, and only nodes are predicted. Put `%s` in a node's script." % [c.name, PurrLowerFilters.MARK])
	for s in c.signals:
		_error(s.line, s.col, "PGD0117", "%s is the player's input, which sends no signals. Declare `%s` on a simulated node and emit it in the tick that reads the input." % [c.name, s.name])
	var consts := {}
	for k in c.consts:
		consts[k.name] = k
	var given := {"name": c.name, "file": c.file, "line": c.line, "fields": {}, "funcs": c.funcs, "consts": consts, "const_list": c.consts,
		"enums_list": c.enums, "taken": false, "called": {}}
	_inputs[c.name] = given
	given.enums = _register_enums(c)
	for f in c.fields:
		if f.name.begins_with("_"):
			continue
		if f.type == "" and f.value != null:
			var quiet := errors.size()
			var ctx := _ctx_of({}, "const")
			ctx.const_class = c.name
			var t: String = ctx.expr(f.value)[1]
			errors.resize(quiet)
			if TYPES.has(t) or t == "TrackedTransform":
				f.type = t
			elif t.begins_with("Enum:"):
				f.type = t.substr(5)
		given.fields[f.name] = f
	# What a late player's guessed input does with a field
	_say_obsolete(c)
	for m in c.field_marks:
		_guess_mark(c, {"name": "_init"}, m)
	for fn in c.funcs:
		for m in guess_marks(fn.get("view_tokens", fn.get("guess_tokens", []))):
			_guess_mark(c, fn, m)


# `Simulated.absolute(at)`, `Simulated.dont_extrapolate(jump)` and `Simulated.accumulate(look)` in a function's tokens:
# {mark, name (the field it names, "" for anything but a plain name), line, col}
const GUESS_MARKS := {"absolute": "Absolute", "dont_extrapolate": "DontExtrapolate", "accumulate": "Accumulate"}
# What each says of a guess, for a field given two of them
const GUESS_MEANS := {"Absolute": "keeps an absolute field", "DontExtrapolate": "sets a dont_extrapolate one back to its default", "Accumulate": "has an accumulate one at 0"}
# What adds up, and where it starts from
const ACCUMULATES := {"bool": "false", "int": "0", "float": "0.0", "Vector2": "Vector2.ZERO", "Vector2i": "Vector2i.ZERO", "Vector3": "Vector3.ZERO",
	"Vector3i": "Vector3i.ZERO", "Vector4": "Vector4.ZERO", "Vector4i": "Vector4i.ZERO"}
const PRECISION := "precision" # `Simulated.precision(left_foot, 0.01)`, read as they are, with `value`: "" for no plain number
const OLD_GUESS_MARK := "dont_predict" # dont_extrapolate's old name, refused with the new one


static func guess_marks(tokens: Array) -> Array:
	var out := []
	for i in range(tokens.size() - 2):
		var t: Dictionary = tokens[i]
		if t.k != "ident" or t.text != "Simulated" or tokens[i + 1].text != "." or tokens[i + 2].k != "ident" or not (GUESS_MARKS.has(tokens[i + 2].text) or tokens[i + 2].text in [OLD_GUESS_MARK, PRECISION]):
			continue
		if tokens[i + 2].text == PRECISION:
			var given: bool = i + 7 < tokens.size() and tokens[i + 3].text == "(" and tokens[i + 4].k == "ident" and tokens[i + 5].text == "," \
				and tokens[i + 7].text == ")"
			out.append({"mark": PRECISION, "name": tokens[i + 4].text if given else "", "value": tokens[i + 6].text if given else "", "line": t.line, "col": t.col})
			continue
		var name := ""
		if i + 5 < tokens.size() and tokens[i + 3].text == "(" and tokens[i + 4].k == "ident" and tokens[i + 5].text == ")":
			name = tokens[i + 4].text
		out.append({"mark": tokens[i + 2].text, "name": name, "line": t.line, "col": t.col})
	return out


func _guess_mark(c: Dictionary, fn: Dictionary, m: Dictionary) -> void:
	if m.mark == OLD_GUESS_MARK:
		_renamed_guess_mark(m)
		return
	var call := "#@%s" % m.mark
	var fields: Dictionary = _inputs[c.name].fields
	if fn.name != "_init":
		_error(m.line, m.col, "PGD0117", "`Simulated.%s(...)` here is read by nothing. Write `%s` on the line above the field instead." % [m.mark, _guess_written(m.mark)])
		return
	if m.name == "":
		if m.mark == PRECISION:
			_error(m.line, m.col, "PGD0117", "`Simulated.precision` takes one of %s's TrackedTransforms and a number of metres. Write `#@precision(0.01)` above the field instead." % c.name)
			return
		_error(m.line, m.col, "PGD0117", "`Simulated.%s` takes one of %s's fields by its name. Write `%s` above the field instead." % [m.mark, c.name, call])
		return
	if m.name.begins_with("_"):
		_error(m.line, m.col, "PGD0117", "`%s` stays on this machine, so no other machine %s it. Remove the `%s`, or the underscore." % [m.name, "is sent" if m.mark == PRECISION else "guesses", call])
		return
	if not fields.has(m.name):
		_error(m.line, m.col, "PGD0117", "%s has no field `%s`. Name one of its fields: %s." % [c.name, m.name, ", ".join(fields.keys().map(func(k): return "`%s`" % k))])
		return
	var f: Dictionary = fields[m.name]
	if m.mark == PRECISION:
		var metres: float = m.value.to_float() if m.value.is_valid_float() else 0.0
		if f.type != "TrackedTransform":
			_error(m.line, m.col, "PGD0117", "`%s` says how fine a TrackedTransform is sent, and `%s` is `%s`. Remove it." % [call, m.name, f.type])
		elif f.has("precision"):
			_error(m.line, m.col, "PGD0117", "`%s` already has `%s` on line %d. Remove this one." % [m.name, call, f.precision_line])
		elif metres < 0.0001 or metres > 0.1:
			_error(m.line, m.col, "PGD0117", "`%s` takes a number from 0.0001 to 0.1 metres: `%s(0.001)` is a millimetre." % [call, call])
		else:
			f.precision = _float(metres)
			f.precision_line = m.line
		return
	if f.has("guess"):
		if f.guess == GUESS_MARKS[m.mark]:
			_error(m.line, m.col, "PGD0117", "`%s` already has `%s` on line %d. Remove this one." % [m.name, call, f.guess_line])
		else:
			var both := GUESS_MARKS.keys().filter(func(mark): return GUESS_MARKS[mark] in [f.guess, GUESS_MARKS[m.mark]])
			_error(m.line, m.col, "PGD0117", "`%s` can't be both `#@%s` and `#@%s`: a guess %s and %s. Keep one." % [m.name, both[0], both[1], GUESS_MEANS[GUESS_MARKS[both[0]]], GUESS_MEANS[GUESS_MARKS[both[1]]]])
		return
	f.guess = GUESS_MARKS[m.mark]
	f.guess_line = m.line
	f.guess_col = m.col


func _renamed_guess_mark(m: Dictionary) -> void:
	_error(m.line, m.col, "PGD0117", "`Simulated.dont_predict` is now `#@dont_extrapolate`, on the line above the field.")


# `#@accumulate` adds up what's set between two ticks, so the field is numbers, and starts from none
func _check_accumulates(f: Dictionary) -> void:
	if not ACCUMULATES.has(f.type):
		_error(f.guess_line, f.get("guess_col", 1), "PGD0117", "`#@accumulate` adds up what was set of a field between two ticks, and `%s` is `%s`. It goes above a `bool`, an `int`, a `float` or a vector. Remove it." % [f.name, f.type])
	elif f.value != null and not _is_zero(f.value):
		_error(f.value.get("line", f.line), f.value.get("col", f.col), "PGD0117", "`%s` starts at %s in every tick that nothing was set for, as `#@accumulate` adds up what's set between two ticks. Make its default `%s`." % [f.name, "false" if f.type == "bool" else "0", ACCUMULATES[f.type]])


# Whether a field's default is zero, however it's written: `false`, `0`, `0.0`, `-0.0`, `Vector2.ZERO`, `Vector2()`, `Vector2(0, 0)`
func _is_zero(e: Dictionary) -> bool:
	match e.k:
		"bool": return not e.value
		"num": return e.text.replace("_", "").to_float() == 0.0
		"unary": return _is_zero(e.e)
		"attr": return e.name == "ZERO"
		"call": return e.args.all(func(arg): return _is_zero(arg))
	return false


static func _guess_written(mark: String) -> String:
	return "#@precision(0.01)" if mark == PRECISION else "#@" + mark


func _goes_on_input(mark: String) -> String:
	return "`#@%s` says %s, and goes above that field in the script that extends SimulatedInput%s." % [mark,
		{"accumulate": "that a field of an input adds up what's set between two ticks", PRECISION: "how fine a TrackedTransform of an input is sent"}.get(mark, "what a late player's guessed input does with a field"),
		"" if _inputs.is_empty() else " (%s)" % ", ".join(_inputs.values().map(func(own: Dictionary) -> String: return own.file.get_file()))]


# `Simulated.absolute`, `dont_extrapolate` or `accumulate` anywhere but the input's `_init`, which would do nothing there
func _misplaced_guess_marks(tokens: Array) -> void:
	for m in guess_marks(tokens):
		if m.mark == OLD_GUESS_MARK:
			_renamed_guess_mark(m)
			continue
		_error(m.line, m.col, "PGD0117", _goes_on_input(m.mark))


# Whether a function of the match takes each input: one nothing reads isn't sent
func _input_taken(scripts: Array) -> void:
	if _inputs.is_empty():
		return
	for c in scripts:
		for f in c.funcs:
			if f.read:
				for p in f.params:
					if is_input(p.type):
						_inputs[p.type].taken = true
	for given in _inputs.values():
		for f in given.fields.values():
			_file = given.file
			check_name(f)
			var kind := _purr_type(f.type, given.name)
			if f.type == "":
				_error(f.line, f.col, "PGD0003", "Give `%s` a type or infer it with `var %s := value`." % [f.name, f.name])
			elif kind == "" or kind == "string" or kind == "Audience" or kind.contains("<") or kind.contains("."):
				_error(f.line, f.col, "PGD0117", "`%s` can't be `%s`: every tick's input is sent, so it holds only numbers, bools, vectors, a Quaternion, a Color, enums and nodes of the match. Send anything longer with `Simulated.send_command`." % [f.name, f.type])
			elif f.get("guess", "") == "Accumulate":
				_check_accumulates(f)
	_file = ""


func _input_fields(given: Dictionary) -> Array:
	var out := []
	_file = given.file
	for f in given.fields.values():
		var marks := PackedStringArray()
		if f.has("guess"):
			marks.append(f.guess)
		if f.has("precision"):
			marks.append("Precision(%s)" % f.precision)
		var line := "    %s%s %s" % ["[%s] " % ", ".join(marks) if not marks.is_empty() else "", _purr_type(f.type, given.name), word(f.name)]
		if f.value != null and f.value.k != "null" and not (f.type == "TrackedTransform" and f.value.k == "call" and f.value.args.is_empty()):
			var v := _expr_const(f.value, f.type, given.name)
			if v != "":
				line += " = " + v
		out.append({"text": line + ";", "line": f.line})
	_file = ""
	return out


# `f` without its inputs, which the match hands it by their types wherever they are written; what's left is what its signal has
func _without_input(f: Dictionary) -> Dictionary:
	if _inputs.is_empty() or f.is_empty() or not f.params.any(func(p): return is_input(p.type)):
		return f
	var out := f.duplicate()
	out.params = f.params.filter(func(p): return not is_input(p.type))
	out.inputs = f.params.filter(func(p): return is_input(p.type))
	return out


func _name_input(ctx: RefCounted, f: Dictionary) -> void:
	for p in f.get("inputs", []):
		check_name(p)
		ctx.locals[p.name] = "Input:" + p.type
		ctx.renamed[p.name] = input_param(p.type)


# A helper's parameter's Purr type: the input is one only here, handed on by the function the match calls
func _param_type(t: String, cls: String) -> String:
	if is_input(t):
		return t
	return _purr_type(t, cls) if t != "" else ""


# Whether a function that waits takes the input: said
func _asks_input(f: Dictionary) -> bool:
	for p in f.params:
		if is_input(p.type):
			_error(p.line, p.col, "PGD0117", "`%s` waits (`await`), and the input is a tick's, so it can't be kept until later. Take the values it needs instead, e.g. `yaw: float`." % f.name)
			return true
	return false


# An input's own functions simulated code calls (`input.wish()`), each a function of its fields, and its constants
func _input_functions() -> void:
	for given in _inputs.values():
		if not given.const_list.is_empty():
			_file = given.file
			_cur_class = given.name
			_emit("", given.file, given.line)
			_consts({"name": given.name, "file": given.file, "consts": given.const_list})
	var written := {}
	var more := true
	while more:   # One of them may call another's
		more = false
		for given in _inputs.values():
			for name in given.called.keys():
				var of := "%s.%s" % [given.name, name]
				if not written.has(of):
					written[of] = true
					more = true
					_file = given.file
					_cur_class = given.name
					var said := errors
					errors = []
					_input_function(given, _find_func_any(given.name, name))
					var its := errors
					errors = said
					var uses := its.filter(func(e: Dictionary) -> bool: return e.has("local"))
					if not uses.is_empty():   # this machine's: told where the match calls it
						_file = given.called[name].file
						_error(given.called[name].line, given.called[name].col, "PGD0117", "Simulated code calls `%s.%s`, which the match can't run (%s line %d: %s)" % [
							given.name, name, uses[0].file.get_file(), uses[0].line, uses[0].message])
						continue
					for e in its:
						say(e)
	_cur_class = ""
	_file = ""


func _input_function(own: Dictionary, f: Dictionary) -> void:
	var ctx := _ctx_of({}, "helper")
	ctx.fname = f.name
	ctx.fclass = own.name
	ctx.scope_class = own.name
	ctx.const_class = own.name
	ctx.input_self = "playerInput"
	ctx.assigned = _assigned_too(f.body)
	ctx.ret_type = ret_ctx_type(own.name, f.name, f.ret)
	var params := ["%s playerInput" % own.name]
	var pre := []
	for pi in f.params.size():
		var p: Dictionary = f.params[pi]
		check_name(p)
		var t := _param_type(param_gd_type(own.name, f.name, pi, p.type), own.name)
		if t == "":
			_type_error(p.line, p.col, "PGD0056", "`%s` parameter `%s`" % [f.name, p.name], p.type, "%s: float" % p.name)
			return
		ctx.locals[p.name] = param_ctx_type(own.name, f.name, pi, p.type)
		params.append(_param_text(own.name, f, pi, t, pre))
	ctx.run(f.body)
	if ctx.awaits or ctx.needs.key() != _needs_new().key():
		_error(f.line, 1, "PGD0117", "Simulated code calls `%s.%s`, so it may read only the input's own fields and what it is passed. Pass what else it needs as a parameter." % [own.name, f.name])
		return
	var ret := "void"
	if f.ret != "" and f.ret != "void":
		ret = _purr_type(f.ret, own.name)
		if ret == "":
			_error(f.line, 1, "PGD0057", "`%s` can't return %s. Return a type the match supports, such as `float` or `Vector3`." % [f.name, f.ret])
			return
	_emit_body(ctx, f, own.file, "\n%s %s_%s(%s)" % [ret, own.name, f.name, ", ".join(params)], pre)


## The runner's sampler of what the code asks of the camera and the screen, a GDScript compiled where the game runs:
## `sample(viewport, mouse, into)` fills `into` (as many numbers as `numbers`) and says 1 where a field asks the 3D
## camera and the viewport has none current, 2 the same of the 2D camera, 0 otherwise. {} where the code asks nothing
func screen_sampler() -> Dictionary:
	if screen_fields.is_empty():
		return {}
	var at := 0
	var asks_3d := false
	var asks_2d := false
	for f in screen_fields:
		asks_3d = asks_3d or f.gd.contains("camera_3d")
		asks_2d = asks_2d or f.gd.contains("camera_2d")
	var src := PackedStringArray(["extends Object", "", "", "static func sample(viewport: Viewport, mouse: Vector2, into: PackedFloat32Array) -> int:"])
	if asks_3d:
		src.append("\tvar camera_3d := viewport.get_camera_3d()")
		src.append("\tif camera_3d == null:\n\t\tinto.fill(0.0)\n\t\treturn 1")
	if asks_2d:
		src.append("\tvar camera_2d := viewport.get_camera_2d()")
		src.append("\tif camera_2d == null:\n\t\tinto.fill(0.0)\n\t\treturn 2")
	for f in screen_fields:
		src.append("\t# %s (%s line %d)" % [f.written, f.file.get_file(), f.line])
		src.append("\tvar %s = %s" % [f.name, f.gd])
		match f.type:
			"Vector3":
				src.append("\tinto[%d] = %s.x\n\tinto[%d] = %s.y\n\tinto[%d] = %s.z" % [at, f.name, at + 1, f.name, at + 2, f.name])
				at += 3
			"Vector2":
				src.append("\tinto[%d] = %s.x\n\tinto[%d] = %s.y" % [at, f.name, at + 1, f.name])
				at += 2
			"bool":
				src.append("\tinto[%d] = 1.0 if %s else 0.0" % [at, f.name])
				at += 1
			_:
				src.append("\tinto[%d] = float(%s)" % [at, f.name])
				at += 1
	src.append("\treturn 0")
	return {"singleton": SCREEN_SINGLETON, "numbers": at, "source": "\n".join(src) + "\n"}


## Whether the project's Input Map has an action of this name, or may have it once the game runs
func has_action(name: String) -> bool:
	return actions_added or _action_map.has(name)


## What the runner asks Godot's Input each frame, a number or two for each field of the local singleton and in their order
## (PurrRunner._sample_actions). {} where the code reads no action
func actions_read() -> Dictionary:
	return {} if action_fields.is_empty() else {"singleton": ACTION_SINGLETON, "reads": action_fields.map(func(f: Dictionary) -> Array: return f.read)}


# ---------------------------------------------------------------------------
# External static ECS systems (`extends SimulatedSystem`)

func _declare_system(c: Dictionary) -> void:
	for f in c.fields:
		if not f.name.begins_with("_"):
			_error(f.line, f.col, "PGD0098", "Move `%s` from %s to a simulated node or component. Prefix local fields with `_`." % [f.name, c.name])
	for sf in c.get("statics", []):
		if not sf.name.begins_with("_"):
			_error(sf.line, sf.col, "PGD0098", "Move `%s` from %s to a simulated node or component. Prefix local statics with `_`." % [sf.name, c.name])
	var signals := {}
	for s in c.signals:
		signals[s.name] = s
	var consts := {}
	for k in c.consts:
		consts[k.name] = k
	var enums := _register_enums(c)
	_systems[c.name] = {"name": c.name, "named": c.named, "file": c.file, "line": c.line, "consts": consts, "enums": enums, "signals": signals,
		"funcs": c.funcs, "bindings": [], "bound_sim": {}, "called_helpers": {}, "view_calls": {}, "filters": {}}
	for k in c.consts:
		if k.type == "" and k.value != null:
			var quiet := errors.size()
			var ctx := _ctx_of({}, "const")
			ctx.const_class = c.name
			var t: String = ctx.expr(k.value)[1]
			errors.resize(quiet)
			if TYPES.has(t):
				k.type = t
			elif t.begins_with("Array["):
				k.type = t.replace("Enum:", "")


func _system_class(c: Dictionary) -> void:
	var sys: Dictionary = _systems[c.name]
	if not c.consts.is_empty():
		_emit("", c.file, c.line)
		_consts(c)
	for b in sys.bindings:
		var f := _find_func_any(c.name, b.fn)
		if f.is_empty() or not f.read or not f.get("static", false) or f.get("rpc", false):
			continue
		f = _without_input(f)
		match b.kind:
			"changed":
				var values: Array = ["old", "value"].slice(2 - b.count)
				_system_handler(sys, f, b.purr_event, "change" if b.count else "", values, [b.field_type, b.field_type], b)
			"tick":
				_system_func(sys, f, b)
			"entity_event":
				_system_handler(sys, f, b.purr_event, "", [], [], b)
			"body_event":
				_system_handler(sys, f, b.purr_event, "t", ["other"], ["Entity"], b)
			"joint_broke":
				_system_handler(sys, f, b.purr_event, "jb", ["other", "force", "torque"], ["Entity", "Vector3", "Vector3"], b)
			"agent_safe":
				_system_safe(sys, f, b)
			"agent_event":
				var told := PurrLowerAgent.carries(b.sig_name)
				_system_handler(sys, f, b.purr_event, "told" if told.size() > 0 else "", told.keys(), told.values(), b)
			"signal":
				var fields := []
				var types := []
				for p in _signals[b.sig_name].params:
					fields.append(p.name)
					types.append(_ctx_type(p.type))
				_system_handler(sys, f, b.purr_event, "e", fields, types, b)
			"global_event":
				var takes := _player_event(f, b.purr_event)
				_system_handler(sys, f, b.purr_event, "e", takes.map(func(t: Dictionary) -> String: return t.name),
					takes.map(func(t: Dictionary) -> String: return t.type), b)
			"world_signal":
				var fields := []
				var types := []
				for p in _signals[b.sig_name].params:
					fields.append(p.name)
					types.append(_ctx_type(p.type))
				_system_handler(sys, f, b.purr_event, "e", fields, types, b)
			"chunk_event":
				_chunk_system_handler(sys, f, b.purr_event, b)
	for name: String in sys.filters:
		filters.emit_static(self, sys, _find_func_any(c.name, name))
	# Emit any unconnected static helpers on this SimulatedSystem that were called by those
	var emitted_helpers := {}
	var more := true
	while more:
		more = false
		for hname in sys.called_helpers.keys():
			if emitted_helpers.has(hname):
				continue
			emitted_helpers[hname] = true
			var hf := _find_func_any(c.name, hname)
			if not hf.is_empty() and hf.read and hf.get("static", false) and not hf.get("rpc", false):
				_system_static_helper(sys, hf)
				more = true
	# Its workers, which this machine's code starts: a system's function that isn't called isn't written otherwise
	for wf in c.funcs:
		if wf.read and wf.get("static", false) and not wf.get("rpc", false) and not sys.bound_sim.has(wf.name) and is_worker(wf, c.name):
			_worker(c.name, _system_ctx(sys, wf), wf, sys.file)


func _bind_system_params(ctx: RefCounted, sys: Dictionary, f: Dictionary, start_idx: int) -> bool:
	var seen_cls := {}
	for i in range(start_idx, f.params.size()):
		var p: Dictionary = f.params[i]
		var key: String = "physics body" if SYSTEM_BODY_BASES.has(p.type) else p.type
		if seen_cls.has(key):
			_error(p.line, p.col, "PGD0098", "Remove the second `%s` parameter from `%s`." % [key, f.name])
			return false
		seen_cls[key] = true
		if p.type == "float":
			ctx.delta_name = p.name
			ctx.locals[p.name] = "float"
			ctx.sys_delta_direct = true
		elif _classes.has(p.type):
			var base: String = _classes[p.type].base
			ctx.sys_params[p.name] = {"kind": "comp", "cls": p.type, "base": base, "mode": 0}
			ctx.sys_param_order.append(p.name)
			ctx.locals[p.name] = "Entity:" + p.type
			if BASES[base] != "" and ctx.sys_body_base == "":
				ctx.sys_body_base = base
		elif SYSTEM_BODY_BASES.has(p.type):
			var base: String = SYSTEM_BODY_BASES[p.type]
			var kind := "character3d" if base == "SimulatedCharacterBody3D" else ("character" if base == "SimulatedCharacterBody2D" else "body")
			ctx.sys_params[p.name] = {"kind": kind, "cls": "", "base": base, "mode": 0}
			ctx.sys_param_order.append(p.name)
			ctx.sys_body_param = p.name
			ctx.sys_body_base = base
			ctx.locals[p.name] = "Entity"
		elif p.type == "PurrAnimator":
			uses_animator = true
			ctx.sys_params[p.name] = {"kind": "animator", "cls": "", "base": "", "mode": 0}
			ctx.sys_param_order.append(p.name)
			ctx.locals[p.name] = "PurrAnimator"
		elif p.type == PurrLowerAgent.TYPE:
			ctx.sys_params[p.name] = {"kind": "agent", "cls": "", "base": "", "mode": 0}
			ctx.sys_param_order.append(p.name)
			ctx.locals[p.name] = PurrLowerAgent.TYPE
		elif PurrLowerAgent.godots(p.type) != "":
			_error(p.line, p.col, PurrLowerAgent.CODE, PurrLowerAgent.godots(p.type))
			return false
		else:
			_error(p.line, p.col, "PGD0098", "`%s` cannot take `%s`. Use a simulated component, body, `PurrAnimator`, `PurrNavigationAgent3D` or `delta: float`." % [f.name, p.name + (": " + p.type if p.type != "" else "")])
			return false
	ctx.is_global_sys = ctx.sys_param_order.is_empty()
	return true


func _system_params(ctx: RefCounted, filter_cls := "") -> Array:
	var out := []
	var included_cls := {}
	for pid in ctx.sys_param_order:
		var sp: Dictionary = ctx.sys_params[pid]
		if sp.kind == "comp":
			included_cls[sp.cls] = true
			if sp.mode == 2:
				out.append("mut %s %s" % [sp.cls, pid])
			elif sp.mode == 1:
				out.append("%s %s" % [sp.cls, pid])
			else:
				out.append("with " + sp.cls)
		elif sp.kind == "body":
			if sp.mode == 2:
				out.append("mut %s.Body %s" % [box(), pid])
			elif sp.mode == 1:
				out.append("%s.Body %s" % [box(), pid])
			else:
				out.append("with %s.Body" % box())
		elif sp.kind == "character":
			if sp.mode == 2:
				out.append("mut Box2D.Body %s" % pid)
			elif sp.mode == 1:
				out.append("Box2D.Body %s" % pid)
			elif ctx.needs.character == 0:
				out.append("with Godot.Character2D")
		elif sp.kind == "character3d":
			if sp.mode == 2:
				out.append("mut Box3D.Body %s" % pid)
			elif sp.mode == 1:
				out.append("Box3D.Body %s" % pid)
			elif ctx.needs.character3d == 0:
				out.append("with Godot.Character3D")
		elif sp.kind == "animator":
			if sp.mode == 2:
				out.append("mut Animator.Animated %s" % pid)
			elif sp.mode == 1:
				out.append("Animator.Animated %s" % pid)
			else:
				out.append("with Animator.Animated")
		elif sp.kind == "agent":
			out.append("with Navigation.Follower" if sp.mode == 0 else "%sNavigation.Follower %s" % ["mut " if sp.mode == 2 else "", pid])
	if filter_cls != "" and not included_cls.has(filter_cls):
		out.push_front("with " + filter_cls)
		included_cls[filter_cls] = true
	var n: RefCounted = ctx.needs
	for p in n.parents:
		if not included_cls.has(p):
			out.append("%s%s %s" % ["mut " if n.parents[p] == 2 else "", p, _comp_name(p)])
	for st in n.statics:
		out.append("%s%s %s" % ["mut " if n.statics[st] == 2 else "", _statics_type(st), _statics_name(st)])
	if n.xf > 0 and ctx.sys_body_param == "":
		var is_body: bool = ctx.sys_body_base != "" and BASES.get(ctx.sys_body_base, "") != ""
		var xf := "%s.Body body" % box() if is_body else "Transform transform"
		out.append(("mut " if n.xf == 2 else "") + xf)
		for sp: Dictionary in ctx.sys_params.values():
			if sp.cls != "":
				note_place(sp.cls, ctx.firsts.get("xf", {}), ctx.info.get("file", _classes[sp.cls].file))
				_place_asked[sp.cls] = true
	if n.character > 0:
		out.append(("mut " if n.character == 2 else "") + "Godot.Character2D character")
	if n.character3d > 0:
		out.append(("mut " if n.character3d == 2 else "") + "Godot.Character3D character")
	if n.vehicle > 0:
		out.append(("mut " if n.vehicle == 2 else "") + "Vehicles.Vehicle vehicle")
	elif ctx.sys_param_order.any(func(pid: String) -> bool: return ctx.sys_params[pid].kind == "body" and ctx.sys_params[pid].base == PurrLowerVehicle.BASE):
		out.append("with Vehicles.Vehicle")   # `car: SimulatedVehicleBody3D` takes the cars alone
		uses_vehicles = true
	if n.time:
		out.append("Time time")
	if n.time_scale > 0:
		out.append("%sTime.Scale timeScale" % ("mut " if n.time_scale == 2 else ""))
	if n.devices:
		out.append("Devices devices")
	out.append_array(_input_params(n))
	if n.world > 0:
		out.append(("mut " if n.world == 2 else "") + "World world")
	if n.physics:
		out.append("%s.Physics physics" % box())
	if n.view_time:
		out.append("ViewTime viewTime")
	if n.layers == 2:
		out.append("mut Godot.Layers layers")
		out.append("mut %s.CollisionFilter filter" % box())
	elif n.layers == 1:
		out.append("Godot.Layers layers")
	if n.chunks_streaming > 0:
		out.append("%sChunks.Streaming chunksStreaming" % ("mut " if n.chunks_streaming == 2 else ""))
	for q in n.queries:
		out.append("query (%s) %s" % [("%s %s" % [q, _comp_name(q)]) if n.queries[q] else "with " + q, _every(q)])
	return out


func _system_func(sys: Dictionary, f: Dictionary, binding: Dictionary) -> void:
	var ctx := _ctx_of({}, "system")
	ctx.fname = f.name
	ctx.fclass = sys.name
	ctx.const_class = sys.name
	ctx.view_owner = sys.name
	ctx.assigned = _assigned_too(f.body)
	_name_input(ctx, f)
	if not _bind_system_params(ctx, sys, f, 0):
		return
	ctx.run(f.body)
	var attrs := _order_attrs(sys, binding)
	_emit_body(ctx, f, sys.file, "\n%ssystem %s(%s)" % [attrs, binding.sys_name, ", ".join(_system_params(ctx))], [])


# `#@on(PurrNavigationAgent3D.velocity_computed)` (_safe)
func _system_safe(sys: Dictionary, f: Dictionary, binding: Dictionary) -> void:
	var ctx := _ctx_of({}, "system")
	ctx.fname = f.name
	ctx.fclass = sys.name
	ctx.const_class = sys.name
	ctx.view_owner = sys.name
	ctx.assigned = _assigned_too(f.body)
	ctx.locals[f.params[0].name] = "Vector3"
	_name_input(ctx, f)
	if not _bind_system_params(ctx, sys, f, 1):
		return
	ctx.is_global_sys = false
	ctx.run(f.body)
	var agent := PurrLowerAgent.OWN
	for pid: String in ctx.sys_param_order:
		if ctx.sys_params[pid].kind == "agent":
			agent = pid
			ctx.sys_params[pid].mode = maxi(ctx.sys_params[pid].mode, 1)
	PurrLowerAgent.says(ctx, PurrBuildNavigation.HEARS, f.line, 1, f.name)
	var params := _system_params(ctx)
	if agent == PurrLowerAgent.OWN:
		params.append("Navigation.Follower " + agent)
	_emit_body(ctx, f, sys.file, "\n%ssystem %s(%s)" % [_order_attrs(sys, binding), binding.sys_name, ", ".join(params)], _safe_given(ctx, f, agent))


func _system_handler(sys: Dictionary, f: Dictionary, event: String, var_name: String, fields: Array, event_types: Array, binding: Dictionary) -> void:
	if f.params.size() < fields.size():
		_error(f.line, 1, "PGD0053", "`%s` must start with %d parameter%s for its event (%s), then any component parameters." % [f.name, fields.size(), "" if fields.size() == 1 else "s", ", ".join(fields)])
		return
	var ctx := _ctx_of({}, "event")
	ctx.fname = f.name
	ctx.fclass = sys.name
	ctx.const_class = sys.name
	ctx.view_owner = sys.name
	var declared := {}
	ctx.assigned = _assigned_too(f.body, declared)
	for p in f.params.slice(fields.size()):
		declared[p.name] = true
	var_name = _event_name(var_name, declared.merged(ctx.assigned))
	var own := []
	var filter_cls: String = binding.get("filter_cls", "")
	if filter_cls != "" and _classes.has(filter_cls) and BASES[_classes[filter_cls].base] != "":
		ctx.sys_body_base = _classes[filter_cls].base
	for i in fields.size():
		var p: Dictionary = f.params[i]
		var t: String = event_types[i]
		if t == PurrLowerAgent.DETAILS and binding.kind == "agent_event":
			ctx.locals[p.name] = PurrLowerAgent.told_as(binding.sig_name)
			ctx.renamed[p.name] = var_name
			continue
		elif not (event.begins_with("Box3D.") or event.begins_with("Box2D.")) and p.type != "":
			var pt := _ctx_type(p.type)
			if pt != "" and not has_player_type(t):
				t = pt
		_event_value(ctx, p.name, t, var_name, fields[i], own)
	_name_input(ctx, f)
	if not _bind_system_params(ctx, sys, f, fields.size()):
		return
	if filter_cls != "":
		ctx.is_global_sys = false
	var per_row: bool = (binding.kind in ["global_event", "world_signal"] or binding.get("world", false)) and not ctx.is_global_sys
	ctx.run(f.body)
	if (per_row or binding.kind in ["global_event", "world_signal"]) and not ctx.needs.inputs.is_empty() and _refuse_per_node(ctx, f, _heard_by(event)):
		return
	# A match's event has no target: every entity with the components it takes hears it
	var attrs := _order_attrs(sys, binding) + ("[Each]\n" if per_row else "")
	var head := "event(%s%s)" % [event, (" " + var_name) if var_name != "" else ""]
	_emit_body(ctx, f, sys.file, "\n%s%s %s(%s)" % [attrs, head, binding.sys_name, ", ".join(_system_params(ctx, filter_cls))], own)


# A context for a SimulatedSystem's static function that isn't bound: its parameters are its locals
func _system_ctx(sys: Dictionary, f: Dictionary) -> RefCounted:
	var ctx := _ctx_of({}, "helper")
	ctx.fname = f.name
	ctx.fclass = sys.name
	ctx.const_class = sys.name
	ctx.view_owner = sys.name
	ctx.assigned = _assigned_too(f.body)
	for p in f.params:
		var t := _ctx_type(p.type)
		ctx.locals[p.name] = t if t != "" else p.type
		if p.type != "":
			ctx.local_raw_types[p.name] = p.type
	return ctx


func _system_static_helper(sys: Dictionary, f: Dictionary) -> void:
	var said := errors
	errors = []
	var from := _out.size()
	for e in f.get("unread", []):
		_error(e.line, e.col, e.code, e.message)
	var ctx := _ctx_of({}, "helper")
	_system_helper_lines(sys, f, ctx)
	_side_of(ctx, sys.name, f, from)
	errors = said


func _system_helper_lines(sys: Dictionary, f: Dictionary, ctx: RefCounted) -> void:
	ctx.fname = f.name
	ctx.fclass = sys.name
	ctx.scope_class = sys.name
	ctx.const_class = sys.name
	ctx.view_owner = sys.name
	ctx.assigned = _assigned_too(f.body)
	ctx.ret_type = ret_ctx_type(sys.name, f.name, f.ret)
	var params := []
	var pre := []
	for pi in f.params.size():
		var p: Dictionary = f.params[pi]
		var ptype := param_gd_type(sys.name, f.name, pi, p.type)
		var t := _param_type(ptype, sys.name)
		if t == "":
			_type_error(p.get("line", f.line), p.get("col", 1), "PGD0056", "`%s` parameter `%s`" % [f.name, p.name], ptype, "%s: float" % p.name)
			return
		ctx.locals[p.name] = param_ctx_type(sys.name, f.name, pi, p.type)
		ctx.local_keys[p.name] = "param:%s.%s.%d" % [sys.name, f.name, pi]
		if p.type != "":
			ctx.local_raw_types[p.name] = p.type
		params.append(_param_text(sys.name, f, pi, t, pre))
	ctx.run(f.body)
	var ret := "void"
	var rtype := ret_gd_type(sys.name, f.name, f.ret)
	if rtype != "" and rtype != "void":
		ret = _purr_type(rtype, sys.name)
		if ret == "":
			_error(f.line, 1, "PGD0057", "`%s` can't return %s. Return a type the match supports, such as `float` or `Vector3`." % [f.name, rtype])
			return
	_emit_body(ctx, f, sys.file, "\n%s %s_%s(%s)%s" % [ret, sys.name, f.name, ", ".join(params), _given(sys, ctx.needs)], pre)


# ---------------------------------------------------------------------------
# Workers: a function `await Simulated.worker(fn, ...)` or `Simulated.start_worker(fn, ...)` starts on a worker thread
# of this machine

## Whether `f`, a function `cls` has (its own, or an ancestor's copied for it), is a worker
func is_worker(f: Dictionary, cls: String) -> bool:
	return not _workers.is_empty() and _workers.has("%s.%s" % [f.get("cls", cls), f.name])


## The call that starts the worker `f` of `cls`, as the project writes it (`worker`, `start_worker`): what is said of
## the worker names that call
func worker_call(f: Dictionary, cls: String) -> String:
	return _workers.get("%s.%s" % [f.get("cls", cls), f.name], "worker")


## Whether a worker takes or returns a GDScript type: a value (a number, a bool, a String, a vector, a Quaternion, a
## Color, an enum), a packed array, a data class whose fields are such values, or an Array or a Dictionary of values. A
## node, a scene or a mesh is the match's, and a worker has only what it is passed.
func is_worker_type(t: String, ctx_cls := "") -> bool:
	if TYPES.has(t) or PACKED_ARRAYS.has(t):
		return true
	if data.types.has(t.trim_suffix("?")):
		var of: Dictionary = data.types[t.trim_suffix("?")]
		return of.fields.values().all(func(f: Dictionary) -> bool: return is_worker_type(f.type.replace("PlayerID", "int") if f.type != "" else "int", of.owner))
	if t == "" or shared_types.has(t):
		return false
	var g := parse_generic(t)
	if g.size() == 2 and g[0] == "Array":
		return TYPES.has(g[1]) or data.types.has(g[1]) and is_worker_type(g[1], ctx_cls)
	if g.size() == 3 and g[0] == "Dictionary":
		return g[1] in ["int", "String", "Vector2i", "Vector3i"] and (TYPES.has(g[2]) or data.types.has(g[2]) and is_worker_type(g[2], ctx_cls))
	return g.is_empty() and resolve_enum(t, ctx_cls) != ""


# The workers: each function a `Simulated.worker(fn, ...)` or a `Simulated.start_worker(fn, ...)` names first, anywhere
# in the project. It is this machine's code that starts one (`_process`, a local handler, a plain script), which the
# lowering doesn't read: every script's text is searched for the calls. `Simulated.worker_priority(fn, ...)` names its
# function the same way, and starts nothing.
func _find_workers(scripts: Array, ordered: Array, system_scripts: Array) -> void:
	var of_file := {}   # a simulated script's path: its class
	for c in ordered + system_scripts:
		of_file[c.file] = c.name
	var unrun := {}     # a SimulatedSystem's path: the lines of its `static func _ready()`, which nothing runs
	for c in system_scripts:
		unrun[c.file] = c.get("ready_lines", [])
	var levelled := []  # each function a `Simulated.worker_priority` names: {file, line, col, owner, fn}
	for s in scripts + plain_scripts:
		for ref in PurrGDParser.worker_refs(s.text):
			_file = s.path
			var kind: String = ref.kind
			var levels := kind == "worker_priority"
			var ready: Array = unrun.get(s.path, [])
			if levels and ready.size() == 2 and ref.line >= ready[0] and ref.line <= ready[1]:
				_error(ref.line, ref.col, "PGD0110", "`Simulated.worker_priority(%s, ...)` is never run here: the build reads a SimulatedSystem's `static func _ready()` for its bindings, and nothing calls it. Set the priority in this machine's code that starts the worker (a `static func _process`, a local handler), or in a node's `_ready` as `Simulated.worker_priority(%s.%s, ...)`." % [ref.text, of_file.get(s.path, ""), ref.text])
				continue
			var cant := "`Simulated.%s` can't %s `%s`" % [kind, "set the priority of" if levels else "start", ref.text]
			var how := "Name a function of a simulated script: `Simulated.%s(build, ...)` in the script that has `build`, or `Simulated.%s(Terrain.build, ...)` for a `static func` of another script." % [kind, kind]
			var names: PackedStringArray = ref.names
			var cls := ""
			var fn := ""
			var own := names.size() == 1 or (names.size() == 2 and names[0] == "self")
			if own:
				cls = of_file.get(s.path, "")
				fn = names[names.size() - 1]
			elif names.size() == 2 and (_classes.has(names[0]) or _systems.has(names[0])):
				cls = names[0]
				fn = names[1]
			if fn == "" and names.size() >= 2:
				_error(ref.line, ref.col, "PGD0110", "%s: the build has to know which script's `%s` it is, and `%s` isn't a simulated script's class. %s" % [cant, names[names.size() - 1], ".".join(names.slice(0, names.size() - 1)), how])
				continue
			if fn == "":
				_error(ref.line, ref.col, "PGD0110", "%s: the build has to know which function it is, and this isn't a function's name. %s" % [cant, how])
				continue
			if cls == "":
				_error(ref.line, ref.col, "PGD0110", "%s: this script isn't a simulated one, so `%s` isn't a function the game has. %s" % [cant, fn, how])
				continue
			var f := _find_func_any(cls, fn)
			if f.is_empty():
				_error(ref.line, ref.col, "PGD0110", "%s: %s has no function `%s`. %s" % [cant, cls, fn, how])
				continue
			if not own and not f.get("static", false):
				_error(ref.line, ref.col, "PGD0110", "%s by its class's name, because `%s` isn't `static`. Write `static func %s(...)`, or %s it in %s's own script as `Simulated.%s(%s, ...)`." % [cant, fn, fn, "set" if levels else "start", cls, kind, fn])
				continue
			if levels:
				levelled.append({"file": s.path, "line": ref.line, "col": ref.col, "owner": f.get("cls", cls), "fn": fn})
			else:
				_want_worker(f.get("cls", cls), f, kind)
	# A priority is a worker's. Every start is in a script's text, so one of a function nothing starts is a mistake
	for l in levelled:
		var owner: String = l.owner
		var started := _workers.has("%s.%s" % [owner, l.fn])
		if not started and _classes.has(owner):
			# ...unless a class below writes the function again and starts its own: a node of that class runs the line too
			started = under(owner).any(func(other: String) -> bool: return _workers.has("%s.%s" % [other, l.fn]))
		if not started:
			_file = l.file
			_error(l.line, l.col, "PGD0110", "`Simulated.worker_priority(%s, ...)` sets the priority of a worker, and nothing starts `%s`: no `Simulated.worker(%s, ...)` or `Simulated.start_worker(%s, ...)` in the project names it. Start it in this machine's code (`_process`, a local handler, a plain script), or remove this line." % [l.fn, l.fn, l.fn, l.fn])
	_file = ""


# `f`, which `owner` writes, is a worker that `Simulated.<starter>` starts, and so is each class's below that writes it
# again: a node of that class starts its own. What can't be one for how it is named or bound is said at the function.
func _want_worker(owner: String, f: Dictionary, starter: String) -> void:
	var key := "%s.%s" % [owner, f.name]
	if _workers.has(key):
		if (_workers[key] == "native") != (starter == "native"):
			_error(f.line, 1, "PGD0109", "Use %s as either a native function or a worker. Give each a separate entry." % key)
		return
	_workers[key] = starter
	var info: Dictionary = _classes[owner] if _classes.has(owner) else _systems[owner]
	var named := _file
	_file = info.file
	if f.name.begins_with("_"):
		_error(f.line, 1, "PGD0109", "`Simulated.%s(%s, ...)` starts `%s` as a worker, and the build reads only the functions of a script whose names don't start with `_`. Rename it `%s`." % [starter, f.name, f.name, f.name.lstrip("_")])
	elif f.get("rpc", false) or info.bound_sim.has(f.name) or info.get("bound_local", {}).has(f.name) or info.get("cmd_names", {}).has(f.name):
		_error(f.line, 1, "PGD0109", "`Simulated.%s(%s, ...)` starts `%s` as a worker, and an attribute runs it too (`#@simulate`, `#@on`, `#@command`): a function is one or the other. Move what both need to a helper, and call that from both." % [starter, f.name, f.name])
	_file = named
	if not _classes.has(owner):
		return
	for other: String in under(owner):
		for g in _classes[other].funcs:
			if g.name == f.name:
				_want_worker(other, g, starter)


# A synchronous call borrows packed arrays for the duration of this function.
func _native_entry(owner: String, ctx: RefCounted, f: Dictionary, file: String) -> void:
	if not f.get("static", false) or f.params.size() > WORKER_VALUES or f.ret not in ["void", "float", "int", "bool"]:
		_error(f.line, 1, "PGD0109", "Simulated.native needs a static func with up to eight arguments returning void, float, int or bool. Add an explicit return type.")
		return
	var params := PackedStringArray()
	for p in f.params:
		var buffer: bool = p.type in ["PackedFloat32Array", "PackedInt32Array"]
		if p.get("default", false) or (not buffer and p.type not in ["float", "int", "bool"]):
			_error(f.line, 1, "PGD0109", "Pass a required float, int, bool, PackedFloat32Array or PackedInt32Array to Simulated.native.")
			return
		params.append("%s%s %s" % ["mut " if buffer else "", _purr_type(p.type, owner), p.name])
	ctx.worker = true
	ctx.worker_call = "native"
	ctx.run(f.body)
	_emit_body(ctx, f, file, "\n[Native]\n%s %s_%s(%s)" % [f.ret, owner, f.name, ", ".join(params)], [])


# A worker written: `[Embed] local worker <ret> <Class>_<fn>(<its parameters>)`, the name a helper of the class has,
# which the runner works out again from the function it is handed. `ctx` is the function's, not yet run.
func _worker(owner: String, ctx: RefCounted, f: Dictionary, file: String) -> void:
	var starter := worker_call(f, owner)
	if starter == "native":
		_native_entry(owner, ctx, f, file)
		return
	var start := "`Simulated.%s(%s, ...)` starts `%s` as a worker" % [starter, f.name, f.name]
	var takes := "a number, a bool, a String, a vector, a Quaternion, a Color, an enum, a packed array, a `class` of the script with such fields, an `Array[T]` or a `Dictionary[K, V]` of such values"
	if f.ret == "" or f.ret == "void":
		_error(f.line, 1, "PGD0109", "%s, so it has to return what it made. Give it a return type, for example `func %s(...) -> PackedFloat32Array:`." % [start, f.name])
		return
	if not is_worker_type(f.ret, owner):
		_error(f.line, 1, "PGD0109", "%s, and a worker can't return `%s`. Return %s." % [start, f.ret.trim_suffix("?"), takes])
		return
	if f.params.size() > WORKER_VALUES:
		_error(f.line, 1, "PGD0109", "%s, and a worker takes %d values at most (`%s` has %d parameters). Pass some of them together, in an Array or a Dictionary." % [start, WORKER_VALUES, f.name, f.params.size()])
		return
	var params := PackedStringArray()
	var pre := []
	for p in f.params:
		if p.get("default", false):
			_error(p.get("line", f.line), p.get("col", 1), "PGD0109", "%s, and a worker is passed every value: `%s` can't have a default. Remove `= ...`, and pass it in `Simulated.%s(%s, ...)`." % [start, p.name, starter, f.name])
			return
		if not is_worker_type(p.type, owner):
			var written: String = p.name if p.type == "" else "%s: %s" % [p.name, p.type.trim_suffix("?")]
			_error(p.get("line", f.line), p.get("col", 1), "PGD0109", "%s, and a worker can't take `%s`. Give it %s: what a node or the match holds is passed as its values." % [start, written, takes])
			return
		# What it changes of what it's passed is its own: a worker has copies
		if _assigned(f.body).has(p.name) or handed_written(f.body).has(p.name):
			pre.append("mut %s %s = %s__given%s;" % [_purr_type(p.type, owner), p.name, p.name, ".Copy()" if by_reference(p.type) or data.holds(p.type) else ""])
			params.append("%s %s__given" % [_purr_type(p.type, owner), p.name])
		else:
			params.append("%s %s" % [_purr_type(p.type, owner), p.name])
	if data.holds(f.ret):
		data.returns["%s_%s" % [owner, f.name]] = f.ret
	ctx.worker = true
	ctx.worker_call = starter
	ctx.run(f.body)
	_emit_body(ctx, f, file, "\n[Embed]\nlocal worker %s %s_%s(%s)" % [_purr_type(f.ret, owner), owner, f.name, ", ".join(params)], pre)


# ---------------------------------------------------------------------------
# Chunks.Loading / Chunks.Unloading handlers & BehaviorTree declarations

func _chunk_handler(info: Dictionary, f: Dictionary, event: String, binding: Dictionary) -> void:
	if f.params.size() != 1:
		_error(f.line, 1, "PGD0053", "`%s` must take the chunk: `func %s(chunk: Chunks.Chunk) -> void:`." % [f.name, f.name])
		return
	var ctx := _new_ctx(info, f, "event")
	var pname: String = f.params[0].name
	ctx.locals[pname] = "Chunks.Chunk"
	ctx.run(f.body)
	if _refuse_per_node(ctx, f, _heard_by(event)):
		return
	# What the package says to the match of a chunk, which every node of the class hears
	_emit_body(ctx, f, info.file, "\n%s[Each]\n%sevent(%s purrHeard) %s(%s)" % [_order_attrs(info, binding), "async " if ctx.awaits else "", event.replace("Chunks.", "Chunks.Chunk"),
		binding.sys_name, ", ".join(_params(info, ctx.needs, "event") + _withouts(info, f.name))], ["Chunks.Chunk %s = Chunks.ChunkOf(purrHeard.chunk);" % pname])


func _chunk_system_handler(sys: Dictionary, f: Dictionary, event: String, binding: Dictionary) -> void:
	if f.params.size() != 1:
		_error(f.line, 1, "PGD0053", "`%s` must take the chunk: `static func %s(chunk: Chunks.Chunk) -> void:`." % [f.name, f.name])
		return
	var ctx := _ctx_of({}, "event")
	ctx.fname = f.name
	ctx.fclass = sys.name
	ctx.const_class = sys.name
	ctx.view_owner = sys.name
	ctx.assigned = _assigned_too(f.body)
	var pname: String = f.params[0].name
	ctx.locals[pname] = "Chunks.Chunk"
	ctx.is_global_sys = false
	_name_input(ctx, f)
	ctx.run(f.body)
	if not ctx.needs.inputs.is_empty() and _refuse_per_node(ctx, f, _heard_by(event)):
		return
	var params := ["Chunks.Chunk " + pname]
	params.append_array(_system_params(ctx))
	var attrs := _order_attrs(sys, binding)
	_emit_body(ctx, f, sys.file, "\n%sevent(%s) %s(%s)" % [attrs, event, binding.sys_name, ", ".join(params)], [])


static func _is_bt_expr(e) -> bool:
	return e is Dictionary and e.get("k", "") == "call" and e.callee.get("k", "") == "attr" \
		and e.callee.obj.get("k", "") == "name" and e.callee.obj.get("id", "") == "BehaviorTree"


func _discover_behavior_trees(ordered: Array) -> void:
	for c in ordered:
		if not _classes.has(c.name):
			continue
		_file = c.file
		var info: Dictionary = _classes[c.name]
		for sf in c.get("statics", []):
			if sf.name.begins_with("_"):
				continue
			if sf.type != "BehaviorTree" and not _is_bt_expr(sf.value):
				continue
			info.statics.erase(sf.name)
			var key := "%s.%s" % [c.name, sf.name]
			var bti := {
				"cls": c.name, "field": sf.name, "key": key, "place": "purrTree_" + sf.name, "run": "%s_%s_Run" % [c.name, sf.name],
				"root": {}, "leaves": [], "runs": {}, "bad": true, "file": c.file, "line": sf.line, "col": sf.get("col", 1),
			}
			# One refused stays known, so what calls it says nothing more of it
			_behavior_trees[key] = bti
			if sf.value == null:
				_error(sf.line, sf.col, "PGD0101", "Initialize `%s` with `BehaviorTree.selector(...)` or `BehaviorTree.sequence(...)`." % sf.name)
				continue
			bti.root = _parse_bt_node(sf.value, bti)
			bti.bad = bti.root.is_empty() or not _check_form_name(bti)


# A tree's node, {head: "Selector", "Repeat (3)" or "" for a leaf, leaf, children, line}; {} after saying what's wrong.
# What's wrong with the tree's shape (a composite with no child) is purrc's to say.
func _parse_bt_node(e: Dictionary, bti: Dictionary) -> Dictionary:
	if e.k == "paren":
		return _parse_bt_node(e.e, bti)
	if e.k == "lambda":
		return _parse_bt_leaf_lambda(e, bti)
	if e.k == "call" and e.callee.k == "attr" and e.callee.obj.k == "name" and e.callee.obj.id == "BehaviorTree":
		var op: String = e.callee.name
		if op == "leaf" and e.args.size() == 1:
			return _parse_bt_node(e.args[0], bti)
		if op in ["selector", "sequence", "inverter", "succeeder", "repeat", "cooldown", "wait"]:
			var node := {"head": op.capitalize(), "leaf": "", "children": [], "line": e.line}
			var items: Array = e.args
			if op in ["repeat", "cooldown", "wait"]:
				var count := _bt_count(e.args[0], bti.cls) if not e.args.is_empty() else ""
				if count == "":
					_error(e.line, e.col, "PGD0101", "`BehaviorTree.%s` takes a constant number of %s first: an integer, or a `const` of %s that is one." % [
						op, "times" if op == "repeat" else "ticks", bti.cls])
					return {}
				node.head += " (%s)" % count
				items = e.args.slice(1)
				if op == "wait" and not items.is_empty():
					_error(e.line, e.col, "PGD0101", "`BehaviorTree.wait` takes only a number of ticks. Put what follows it after it in a `BehaviorTree.sequence`.")
					return {}
			elif op in ["selector", "sequence"] and e.args.size() == 1 and e.args[0].k == "array":
				items = e.args[0].items
			for ch in items:
				var child := _parse_bt_node(ch, bti)
				if child.is_empty():
					return {}
				node.children.append(child)
			return node
	_error(e.line, e.col, "PGD0101", "Use a BehaviorTree builder or a leaf like `func(g): return g.method()`.")
	return {}


# How many times or ticks, as Purr has it: an integer, or a `const` of the class's or an ancestor's that is one. ""
# for anything else.
func _bt_count(e: Dictionary, cls: String) -> String:
	if e.k == "paren":
		return _bt_count(e.e, cls)
	if e.k == "num" and not e.is_float:
		return str(e.text)
	if e.k == "name" or (e.k == "attr" and e.obj.k == "name" and _classes.has(e.obj.id)):
		var of: String = cls if e.k == "name" else e.obj.id
		var name: String = e.id if e.k == "name" else e.name
		var owner := declaring(of, "consts", name)
		if owner != "" and _bt_count(_classes[owner].consts[name].value, owner) != "":
			return "%s_%s" % [owner, name]
	return ""


func _parse_bt_leaf_lambda(e: Dictionary, bti: Dictionary) -> Dictionary:
	if e.params.size() != 1:
		_error(e.line, e.col, "PGD0101", "A BehaviorTree leaf takes one parameter: `func(g): return g.method()`.")
		return {}
	var pname: String = e.params[0].name
	var toks: Array = e.toks
	# Accept `return <p>.<method>()` or `<p>.<method>()`
	var idx := 0
	if idx < toks.size() and toks[idx].k == "kw" and toks[idx].text == "return":
		idx += 1
	if idx + 4 < toks.size() and toks[idx].k == "ident" and toks[idx].text == pname \
			and toks[idx + 1].k == "op" and toks[idx + 1].text == "." \
			and toks[idx + 2].k == "ident" \
			and toks[idx + 3].k == "op" and toks[idx + 3].text == "(" \
			and toks[idx + 4].k == "op" and toks[idx + 4].text == ")":
		var mname: String = toks[idx + 2].text
		var fn := _find_func_any(bti.cls, mname)
		if fn.is_empty() or not fn.read or not fn.params.is_empty():
			_error(e.line, e.col, "PGD0101", "`%s.%s()` can't be a BehaviorTree leaf. It must be a simulated function on %s with no parameters that returns `BehaviorTree.Status`." % [bti.cls, mname, bti.cls])
			return {}
		if not bti.leaves.has(mname):
			bti.leaves.append(mname)
		return {"head": "", "leaf": mname, "children": [], "line": e.line}
	_error(e.line, e.col, "PGD0101", "A BehaviorTree leaf must call a method on `%s` with no arguments, e.g. `func(g): return g.attack()`." % bti.cls)
	return {}


# A function with the name of a tree's Run, which is one of the class's in the match, would be written twice.
func _check_form_name(form: Dictionary) -> bool:
	for f in _classes[form.cls].funcs:
		if f.name == form.field + "_Run":
			_error(f.line, f.get("col", 1), "PGD0101", "`%s.%s` has the name of `%s`'s own function in the match. Rename one of them." % [form.cls, f.name, form.field])
			return false
	return true


## The Run of a tree for the nodes of `cls`, which is written: that of the highest script whose steps are all the same
## functions
func behavior_tree_run(form: Dictionary, cls: String) -> String:
	var steps := func(of: String) -> Array: return form.leaves.map(func(m: String) -> String: return _form_call(of, m))
	var chain: Array = _classes[cls].chain
	for above: String in chain.slice(chain.find(form.cls)):
		if steps.call(above) == steps.call(cls):
			cls = above
			break
	form.runs[cls] = form.run if cls == form.cls else "%s_%s" % [form.run, cls]
	return form.runs[cls]


func _emit_behavior_trees() -> void:
	for key in _behavior_trees:
		var bti: Dictionary = _behavior_trees[key]
		for cls: String in bti.runs:
			var place := "%s.%s" % [_comp_name(bti.cls), bti.place]
			_emit("\nBehaviorTrees.Status %s() given (mut %s %s, Time time)\n{\n    tree (%s, time.tick)\n    {" % [bti.runs[cls],
				bti.cls, _comp_name(bti.cls), place], bti.file, bti.line)
			_emit_bt_node(bti, cls, bti.root, "        ")
			_emit("    }\n    return %s.last;\n}" % place, bti.file, bti.line)


# A node and what's under it for the nodes of `cls`, each at the line that builds it
func _emit_bt_node(bti: Dictionary, cls: String, node: Dictionary, pad: String) -> void:
	if node.head == "":
		_emit("%s%s;" % [pad, _form_call(cls, node.leaf)], bti.file, node.line)
		return
	if node.head.begins_with("Wait"):
		_emit("%s%s;" % [pad, node.head], bti.file, node.line)
		return
	_emit("%s%s\n%s{" % [pad, node.head, pad], bti.file, node.line)
	for child in node.children:
		_emit_bt_node(bti, cls, child, pad + "    ")
	_emit(pad + "}", bti.file, node.line)


# A call of a tree's leaf for a node of `cls`, from the tree's Run
func _form_call(cls: String, m: String) -> String:
	return "%s_%s()" % [nearest_run(cls, m)[0], m]
