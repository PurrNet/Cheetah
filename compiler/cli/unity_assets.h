#pragma once

// A Unity project's prefabs and scenes as Purr prefabs, for `purr unity`: the
// GameObjects with Unity's PurrEntity component (unity/dev.purrnet.cheetah) become
// entities, their Purr components what PurrEntity holds, their Transform and
// parent Unity's. Prefab instances and variants are expanded as Unity expands
// them, an instance's component values layered over its source's field by
// field. Each prefab becomes the Purr prefab UnityEngine.Prefabs.<Name>, after
// its file; each scene the Purr scene UnityEngine.Scenes.<Name>, whose
// entities are the prefab UnityEngine.SceneContents.<Name>, its roots under an
// entity of its own. The text is Purr's .tprefab syntax, which
// purrc checks as any authored prefab.
//
// Each entity also gets UnityEngine.Source { asset, node }, a component declared in
// a source of its own (UNITY_SOURCE_PATH): match state like any other, by
// which Unity's package finds the GameObject showing the entity through the
// map (unity_sources.map): for each asset its GUID, its path, whether it's a
// scene, and each node's GameObject as a path of names from the asset's root
// ("Body/Arm", "Arm#1" for a second Arm among siblings; "" for the root, and
// for a scene's own entity, which no GameObject is).
//
// A prefab's text means a prefab by its name, its own and that of each prefab in its folder or one above it (a scene's
// text, a scene), and purr's own types in UnityEngine by theirs, so a type of the game's with such a name is written there
// as PurrGame.<Name>.Type, an alias that source declares for each such name.
//
// With scenes among them, that source also has the match's Unity scenes:
// SceneLoads.Scenes has which it loaded (each by its asset number plus one), Build
// Settings' first scene (ProjectSettings/EditorBuildSettings.asset) loaded as
// Main starts, as a player build starts with it, and UnityEngine.OpenScene,
// the editor's command to have the scenes it has open instead, taken from the
// match's first player alone, and UnityEngine.CloseScene, that player's for a
// scene the network its match is on unloaded.

#include <stdbool.h>
#include <stdint.h>

#include "unity_mapping.h"
#include "unity_names.h"

// What the package's PurrEntity.cs.meta says: how its components are found in a Unity file.
#define PURR_UNITY_ENTITY_GUID "4f7d2c1e9a8b4b6c8d3e2f1a0b9c8d7e"

typedef struct unity_source {
    char *path;    // The asset's, from the project's folder: Assets/Enemies/Enemy.prefab
    char *text;    // Its prefab declaration
    char *package; // A package's Purr for a Unity project (its unity.json's "source"), by the package's name; else NULL
} unity_source;

typedef struct unity_sources {
    unity_source *items; // UnityEngine.Source's declaration first, when there are any
    int count;
    int indexed_metas; // Number of asset .meta files opened for the GUID index, including invalid headers.
    char *map; // JSON: {"assets": [{"guid": "...", "path": "Assets/...", "scene": false, "nodes": ["", "Body"]}]}, and
               // where the game has data types, "data": [{"type": "Game.Item", "class": "Game.Item", "rows": [{"guid":
               // "...", "file": 11400000, "name": "Sword"}]}], each type's rows in order (UNITY_DATA_PATH)
    char *objects; // JSON: what the simulation takes of each object of each prefab and scene read, for the editor's hint
                   // (UNITY_OBJECTS_FILE; unity_hints.inc says what it holds)
    char *meshes;  // The meshes its MeshColliders name, a line `<guid> <fileID>` each, for the editor to export
                   // (UNITY_MESHES_WANTED)
} unity_sources;

// Where the editor's build writes `objects`, in its output folder: the editor's alone, in no player
#define UNITY_OBJECTS_FILE "objects.json"

#define UNITY_SOURCE_PATH "Library/Purr/Unity.purr" // Where messages say UnityEngine.Source is declared

// The prefabs and scenes under `assets` (a Unity project's Assets folder) that hold PurrEntity objects, as Purr
// source. False after saying what's wrong: an asset in binary serialization, one that doesn't read, two prefabs of
// one name, a reference to something that isn't an entity.
// `packages` are the game's: each one's unity.json (unity_mapping.h) says which of its components' fields are hidden
// (not baked) and which are by the GameObject's scale (baked times it), and its "source" is a source of that
// package's, after the assets'.
bool unity_assets_read(const char *assets, const unity_package *packages, int package_count, unity_sources *out);
// Whether the build declares a type of this name in UnityEngine itself: tests hold what it declares to this
bool unity_own_name(const char *name);
void unity_sources_free(unity_sources *sources);

// A scene the editor has changes to that it hasn't saved is read from the copy the editor writes of it as it is,
// before each build it makes (UNITY_UNSAVED_FOLDER, then its path from the project's folder; Editor/PurrUnsaved.cs),
// in its place; messages still name the scene. The editor deletes the copy once the scene is saved, or closed. So is a
// file of ProjectSettings.
#define UNITY_UNSAVED_FOLDER "Library/Purr/unsaved/"
// ...and the editor's first scene that was never saved, which has no file but this copy: the Purr scene
// UnityEngine.Scenes.Untitled, whose path in the map is Unity's for it, "".
#define UNITY_UNTITLED_SCENE "Untitled.unity"

// Changes whenever one of the prefabs, scenes, .asset files or metas under `assets` or in a package of the project's does,
// or one comes or goes, or one of the editor's unsaved copies does, or which packages the project has.
unsigned long long unity_assets_stamp(const char *assets);
// Says which files those are (say_read), but the ones the editor writes for purr in Library/Purr
void unity_assets_say_reads(const char *assets);

// What reading a project does with the files of the Inspector's listeners (PurrListeners.g.cs beside the scripts whose
// UnityEvents they wire, unity_listeners.inc): `write`, the editor's build, writes one that's out of date again and says
// each change; `held`, a batch run, makes one that's out of date an error; `strict`, a player's build or a batch run,
// makes a listener the compiled C# doesn't have yet an error. None of them (the default: purr schedule, the tests)
// reads the listeners and leaves the files alone.
void unity_assets_set_listeners(bool write, bool held, bool strict);

// Whether the build is a development one (--dev), which has what the C# marks [Dev], as it is
// until said otherwise. A release's has no [Dev] class: its script is one of no entity, whatever object has it, and the
// schema names neither it nor a [Dev] command.
void unity_assets_set_dev(bool dev);

// How Unity saves the game's .purr components, which their values in the prefabs and scenes are read by: the project's
// own UNITY_COMPONENTS_FILE, from the project's folder, which the last build wrote (unity_code.h). A build for which that
// isn't of the game as it is names another here, "" for none; a script neither has is one of Unity's own, and no part
// of the match. One only the project's has is still read as a component: the game has it no more, and compiling the
// prefab that does says so. NULL, the default, is the project's.
void unity_assets_set_components(const char *path);
// Whether a prefab or a scene under `assets`, an unsaved copy of one, or a package's prefab that the project uses names one
// of these scripts
bool unity_assets_hold(const char *assets, const char (*scripts)[33], int count);

// Where a build keeps what it reads of the project, for the next to take as it is where nothing it was read from has
// changed (unity_kept.inc): `folder` is the build's own, and `made_by` says which purr this is.
// NULL, the default, keeps nothing. PURR_KEPT_CHECK=1 reads the project all the same, and fails where what was kept
// isn't what it says.
void unity_assets_set_kept(const char *folder, const char *made_by);
// Where another build of the same project, `made_by` the same purr, keeps its own: the next read takes that bake where it
// still stands, whichever kind of editor's build made it. NULL for none, as at the start.
void unity_assets_set_lender(const char *folder);

// From here to unity_assets_walk_end, `assets` is walked once for all that asks which files it has, or whether one
// changed (unity_reads.h): for a build that is one run of purr, which reads the project as it was when it started.
void unity_assets_walk_begin(const char *assets);
void unity_assets_walk_end(void);

// The game's C#, lowered to Purr: dev.purrnet.cheetah's analyzer writes each C# assembly's Purr here, from the project's
// folder, as Unity compiles it (`<assembly>.purr`). unity_assets_read adds each
// file as a source of the game's, after everything else, named by this path; they're the game's code, as its .purr
// files are, and a C# type declared in one is the project's own C#, so purr writes no C# of it (unity_code.h).
#define UNITY_CSHARP_FOLDER "Library/Purr/csharp/"

// ...and beside each, the assembly's simulated classes (`<assembly>.identities.json`, version 1: the classes deriving
// SimulatedIdentity, each a component of the game's whose C# class is what Unity's objects hold). unity_assets_read
// reads an object with one as an entity, with no PurrEntity beside it, and the class's fields Unity serializes that
// are the simulation's state as the component's values, by the names and shapes the file gives them. The file names
// each class's C# file, whose .meta has the GUID objects name the script by.
#define UNITY_IDENTITIES_SUFFIX ".identities.json"

// ...and its ScriptableObject classes, each a Purr data type (the file's "data": the type, its C# class and file, and
// its fields by their keys and shapes). Every asset of one in the project's Assets folder (an
// object of a .asset file whose script is the class's file, the file's asset or one beside it) is a row of the type,
// in a source of its own, UNITY_DATA_PATH, in the order of the files' GUIDs and then the objects' IDs in the file,
// with the values Unity saved, read as a simulated class's are. A row's name is its asset's (m_Name) made a Purr name,
// with _2, _3 and on after it where an earlier row of the type has it. A field that names an asset of a data type, a
// simulated class's, a struct's or a row's own, is the asset's row, `Game.Item.Sword`, or `default` for none.
// Classes that extend one another are one data type, the root's: a class's facts say it ("row") and its number and the last of
// those under it, a row its class's number (`purrClass`), and a field of a class under the root its name there ("said"). The map's
// "data" lists each type's rows in that order, a value being its row's place from 1 (0 is none), for Unity's side to
// find the asset a value names. The class has to be the one its file is named after, as Unity makes an asset of no other.
#define UNITY_DATA_PATH "Library/Purr/Data.purr"

// Changes whenever one of those files does, or one comes or goes.
unsigned long long unity_csharp_stamp(const char *assets);
// ...and of the maps beside it that say which C# line each of its lines is, which move nothing the build makes.
unsigned long long unity_csharp_maps_stamp(const char *assets);
// ...and whenever a mesh the editor exported does (UNITY_MESHES_PATH), or a controller or a clip it exported for a
// PurrAnimator (UNITY_ANIMATORS_PATH) or a NavMesh (UNITY_NAVMESHES_PATH), which no asset import tells of either.
unsigned long long unity_meshes_stamp(const char *assets);

// The game's schema (the JSON a build's library gives, `size` bytes) with the project's simulated classes as its
// "identities": each one's component (`name`), its C# class and assembly, and its commands, each the schema's command
// (`name`) and the class's method, so Unity's side finds the class and the methods by name. The same text where the
// project has none. malloc'd, its length into `out_size`.
char *unity_identities_schema(const char *assets, const char *schema, uint32_t size, uint32_t *out_size);

// Whether there's one: a project whose game is its C# alone has no .purr file of its own.
bool unity_csharp_any(const char *assets);
// A script under `assets` saved since Unity last compiled the project's C#, from the project's folder: what the lowered
// C# is may be older than it. NULL for none, and for a project with no assemblies of Unity's to go by. Free it.
char *unity_csharp_saved_since(const char *assets);

// Unity's own Rigidbody and colliders are the simulation's physics:
// in every prefab and scene unity_assets_read bakes (and one that has any is baked), each is baked into
// the Box3D package's components, but on an object with the package's UnityOnlyPhysics or under one. An object with
// a Rigidbody is an entity with or without a script; a collider with no Rigidbody on it or above it is a static body
// of its own, which in a scene keeps no Transform when nothing else makes its object an entity.
#define PURR_UNITY_ONLY_PHYSICS_GUID "7b3e9d2a4c1f4e8a9b6d5c3e2f1a0b94" // UnityOnlyPhysics.cs.meta's
#define PURR_RIGIDBODY_GUID "f8e2000234d74842ac12187a75f5c70d"          // PurrRigidbody.cs.meta's (Runtime/Api)
#define PURR_CHARACTER_CONTROLLER_GUID "9c4e1b7a2f6d4a8e9b3c1d5e7f8a2b4c" // PurrCharacterController.cs.meta's (Runtime/Api)
// ...and the package's own joints, wheel and 2D body (Runtime/Api, each its .cs.meta's): Unity's require Unity's Rigidbody
// on their object (a wheel's, on it or above it), which an object whose body is the package's hasn't. Each is read as
// Unity's of its name is.
#define PURR_WHEEL_COLLIDER_GUID "832fbb7a661e42fdb3875d8fee094c6c"
#define PURR_HINGE_JOINT_GUID "214a2b3c103b4310ab5b76d26b253542"
#define PURR_FIXED_JOINT_GUID "ab7635551f7b4a1d8e606ed01fe478c0"
#define PURR_SPRING_JOINT_GUID "55f9d120ee5b49ce9b1716199b9b75b6"
#define PURR_CHARACTER_JOINT_GUID "0f1603e46f224e4aa4b4939b43d07d97"
#define PURR_CONFIGURABLE_JOINT_GUID "cbce05ae344f4bc3b49b4c5713fd248a"
#define PURR_RIGIDBODY_2D_GUID "82bcb3f7a75f468da94d804f0c34d8e4"
#define PURR_HINGE_JOINT_2D_GUID "26fd1f976e2c4dc4bca4baf50b011292"
#define PURR_FIXED_JOINT_2D_GUID "2a2762514379402fb33a695ef594152a"
#define PURR_DISTANCE_JOINT_2D_GUID "8e2b9130cc9749d4b4ea5a1836af93dc"
#define PURR_SPRING_JOINT_2D_GUID "1fdd6118ec03405a834e58e3e6a6feb6"
#define PURR_SLIDER_JOINT_2D_GUID "fae10a5c0b1842429ac5e915691e50e5"
#define PURR_WHEEL_JOINT_2D_GUID "b8d7f9f8c85742008818e44fb056e942"
#define PURR_FRICTION_JOINT_2D_GUID "78333d70aec441b9aaaa6b5596d87bc1"

// ...and in a Unity project (Assets beside ProjectSettings/ProjectVersion.txt), what its settings say of the match is a
// source of the game's here: with Box3D in the build, Physics' gravity and Bounce Threshold as the match starts, and
// with Box2D, Physics 2D's.
#define UNITY_PROJECT_PATH "Library/Purr/UnityProject.purr"
// ...and Project Settings > PurrNet Cheetah > Match, which the package's editor saves there, a source by the file's own
// name: a game with no [assembly: Settings] in its C# has the match's settings from it (unity_match.inc)
#define UNITY_MATCH_FILE "PurrCheetahMatch.asset"
#define UNITY_MATCH_PATH "ProjectSettings/" UNITY_MATCH_FILE

// A MeshCollider is the Box3D package's MeshCollider of the mesh the editor exported as
// Library/Purr/meshes/<guid>_<fileID>.mesh, each such mesh an asset of the game's in a
// source of its own, UNITY_MESHES_PATH. The meshes a bake read are what the editor's build writes as
// UNITY_MESHES_WANTED in its output folder, which the editor exports before its next build. A mesh not exported is
// left out and said; with `required` (a player's build) it's an error.
#define UNITY_MESHES_PATH "Library/Purr/UnityMeshes.purr"
#define UNITY_MESHES_WANTED "meshes/wanted.txt"
void unity_assets_set_meshes(bool required);

// The package's PurrAnimator (Runtime/Api/PurrAnimator.cs.meta's GUID) is the Animator package's Animated, playing the
// controller the editor exported on its avatar: each controller and avatar a bake
// read is a line of the meshes' wanted list (`<controller guid> <fileID> animator <avatar guid> <fileID>`), and each
// export a build plays, its clips once each, is in a source of its own, with the systems that send its clips' events
// and apply its root motion. One not exported is left out and said, as a mesh is; with `required` it's an error.
#define PURR_ANIMATOR_GUID "50fc6548c246430487d600973f1ffc99"
#define UNITY_ANIMATORS_PATH "Library/Purr/UnityAnimators.purr"

// A NavMesh baked in the editor, a NavMeshSurface's or a scene's own, is the Navigation package's Surface where the game's
// code asks a baked NavMesh, of the triangles the editor exported beside the meshes as <guid>_<fileID>.navmesh: each a
// bake read is a line of the meshes' wanted list (`<guid> <fileID> navmesh`), and each a surface names is in a source of its
// own. One not exported is left out and said, as a mesh is; with `required` it's an error.
#define UNITY_NAVMESHES_PATH "Library/Purr/UnityNavMeshes.purr"

// Where the game's code uses Tilemaps, each of a scene's or a prefab's is the Tiles package's, of the cells the editor exported
// beside the meshes as <the file's guid>_<its fileID there>.tiles, and each tile asset they or its code have a row of a data type,
// of a <guid>_<fileID>.tile: each a bake read is a line of the meshes' wanted list (`<guid> <fileID> tiles`, `... tile`), and the
// rows are in a source of its own. One not exported is left out and said, as a mesh is; with `required` it's an error.
#define UNITY_TILES_PATH "Library/Purr/UnityTiles.purr"
#define NAVMESH_SURFACE_GUID "7a5ac11cc976e418e8d13136b07e1f52" // com.unity.ai.navigation's NavMeshSurface.cs, the same in every version
#define NAVMESH_LINK_GUID "6eeb5dc026fdf4b488bc7ae0138ab719" // ...and its NavMeshLink.cs
#define PURR_MESH_COLLIDER_GUID "7b3c8d42e6a94520b11f3d7e9c5a2b43" // PurrMeshCollider.cs.meta's (Runtime/Api)
#define PURR_CHUNK_VIEWER_GUID "5f8a2b75d9e14842b33f5a9b2e7c4d65"  // PurrChunkViewer.cs.meta's (Runtime/Api)
#define PURR_CAR_GUID "495488126f3542dea596692d50ce9fc0"           // PurrCar.cs.meta's (Runtime/Api)
#define PURR_CHARACTER_CONTROLLER_2D_GUID "6eafe05dfc6a4bef958fdc6d931fd461" // PurrCharacterController2D.cs.meta's (Runtime/Api)
#define PURR_NAVMESH_AGENT_GUID "6a499d28b63948818e3ca02520449402" // PurrNavMeshAgent.cs.meta's (Runtime/Api)

// The packages that come with purr the scenes and prefabs in `assets` ask for, by their lines' names in a purr.packages
// (packages_set_unity_builtins), into `names`, which has room for four: box3d, box2d, animator and chunks, by their
// components; and a package's prefabs, of those that `assets` uses. What the game's C# names, packages_resolve finds
// itself. How many.
int unity_physics_packages(const char *assets, const char **names);

// What the bake does with a component of each of Unity's kinds `names` names, a name a line as Unity's files key its
// documents ("Rigidbody", "MeshRenderer"): `purr unity --kinds`, for the editor's hint of an object it hasn't built.
// JSON, an answer a name in their order:
// {"version": 1, "kinds": [{"type": "Rigidbody", "word": "simulated", "becomes": "...", "why": "", "setting": "",
// "entity": false, "keeps": false, "read": true, "physics": true}]}: `word` simulated (the match has it, as `becomes`), unity (the
// simulation doesn't see it and doesn't need to; `keeps`: nor any physics under it) or left (one would expect it to
// matter in the match, and it's left out: `why`, as the bake says it, with what to do; `setting`: only where that
// property of it is on; `entity`: only on an object that is an entity of the match); `read`: the bake reads it at all;
// `physics`: it is Unity's physics, which a UnityOnlyPhysics on the object or above it keeps Unity's. malloc'd.
char *unity_kinds(const char *names);

// The kinds the bake reads, by those names, into `names` while there's room: how many there are. And those --kinds
// says are left that the bake has no code for, which the hint names as a decision (editorial).
int unity_kinds_known(const char **names, int capacity);
int unity_kinds_editorial(const char **names, int capacity);
