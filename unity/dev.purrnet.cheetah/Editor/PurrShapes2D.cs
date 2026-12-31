using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Editor
{
    // The shapes Unity's 2D physics makes of the TilemapCollider2Ds and CompositeCollider2Ds of scenes and prefabs,
    // exported for the simulation. A tilemap's shapes aren't in its file: Unity makes them as
    // the file loads, from each tile's Collider Type, its sprite's physics shape and the Grid; a composite merges what it
    // names by Clipper, and what its file keeps of that is as it was last generated. So the editor asks Unity's own
    // (Collider2D.GetShapes) and writes them as Library/Purr/meshes/<file's guid>_<collider's fileID>.shapes2d, which
    // the bake reads in place of the component, beside a .txt of what it was exported from. A build lists each one of its
    // scenes and prefabs it met (PurrMeshes' wanted.txt, a line `<guid> <fileID> shapes2d`), and PurrMeshes.Export hands
    // them here before and after each build, as it does its meshes: a file with one missing, or exported before the file
    // or what the shapes were made with (MadeWith: its tiles, their sprites and scripts) last changed, or a scene loaded
    // with changes not saved, is exported again. The .txt names what they were made with, so nothing else the file has (a
    // script, a material) opens it. A prefab placed in a scene, or in another prefab, has an export of its own there, as
    // its tiles may be painted over: its ID in that file is the one Unity gives an instance's object (IdInScene,
    // IdInPrefab). A scene that isn't loaded is opened beside the others and closed after, and a prefab put in a scene of
    // its own that nothing shows; in Play, only a loaded scene is.
    //
    // The file is a text: "PURRSHAPES2D 1", then a line a shape: "p" a convex polygon, "e" a chain of edges (a
    // composite's Outlines), its radius, its points' count, and each point's x and y in the collider's object's own
    // space, as floats that read back to the same bits. Nothing is said of what's exported: the Console is for what
    // needs fixing.
    //
    // A game whose simulated code uses a Tilemap asks for others of a scene or a prefab, by the same rules: its Tilemaps and
    // Grids themselves (a line `<guid> <fileID> tiles`, what PurrTiles writes of them), and of a composite only what it
    // merges besides those (`rest2d`, a file as .shapes2d is).
    static class PurrShapes2D
    {
        internal const string Word = "shapes2d", RestWord = "rest2d", TilesWord = "tiles", TileWord = "tile";

        // Whether a line's word asks for something of a scene or a prefab that this exports
        internal static bool Has(string word) => word == Word || word == RestWord || word == TilesWord;
#if !PURR_UNITY_PHYSICS2D
        // A project with no Physics 2D module has no collider to ask, and Unity drops a scene's as it loads
        internal static int Export(string folder, Dictionary<string, List<(string word, long id)>> wanted) => 0;

        internal static bool Current(string folder, string guid, long id, string word, string file) => true;
#else
        const string Head = "PURRSHAPES2D 1", RestHead = "PURRREST2D 1";

        // What the first line of an export's .txt starts with: another version of what's in the export is another word, so
        // that what an older package wrote is made again
        static string HeadOf(string word)
        {
#if PURR_UNITY_TILEMAP
            if (word == TilesWord) return PurrTiles.MapHead + " " + Application.unityVersion; // (where a whole cell is solid is the editor's own: PurrTiles.Asided)
            if (word == TileWord) return PurrTiles.TileHead;
#endif
            return word == RestWord ? RestHead : Head;
        }

        /// <summary>
        /// Exports what `wanted` names of scenes and prefabs, by their guids, whose export is missing or stale, into
        /// `folder`. Returns how many it exported; one it can't is said in the Console, and has no shape in the
        /// simulation.
        /// </summary>
        internal static int Export(string folder, Dictionary<string, List<(string word, long id)>> wanted)
        {
            var exported = 0;
            foreach (var pair in wanted)
            {
                var path = AssetDatabase.GUIDToAssetPath(pair.Key);
                if (string.IsNullOrEmpty(path) || !File.Exists(path)) continue; // Deleted since the build: the next one names it no more
                if (PurrKeptMeshes.IsPrefab(path))
                {
                    exported += ExportPrefab(path, folder, pair.Key, pair.Value.FindAll(its => !Current(folder, pair.Key, its.id, its.word, path)));
                    continue;
                }
                if (!PurrKeptMeshes.IsScene(path)) continue;
                var scene = SceneManager.GetSceneByPath(path);
                var loaded = scene.IsValid() && scene.isLoaded;
                var stale = new List<(string word, long id)>();
                foreach (var its in pair.Value)
                {
                    // (in Play a loaded scene's maps show the match's tiles, not the scene's own: the next build at rest)
                    if (its.word != Word && EditorApplication.isPlaying) continue;
                    if ((loaded && scene.isDirty) || !Current(folder, pair.Key, its.id, its.word, path)) stale.Add(its);
                }
                if (stale.Count == 0) continue;
                var opened = false;
                if (!loaded)
                {
                    if (EditorApplication.isPlaying) continue; // The next build at rest exports it (the one Play makes as it's pressed still does)
                    try
                    {
                        scene = EditorSceneManager.OpenScene(path, OpenSceneMode.Additive);
                        opened = true;
                    }
                    catch (Exception e)
                    {
                        Cant(path, "its colliders", e.Message, "Fix the reported problem and save.");
                        continue;
                    }
                }
                try
                {
                    exported += ExportFrom(scene.GetRootGameObjects(), IdInScene, path, folder, pair.Key, stale, loaded && scene.isDirty);
                }
                finally
                {
                    if (opened) EditorSceneManager.CloseScene(scene, true);
                }
            }
            return exported;
        }

        // A prefab's, asked of an instance of it: Unity makes no shape of an asset. In Play its scripts would run
        static int ExportPrefab(string path, string folder, string guid, List<(string word, long id)> stale)
        {
            if (stale.Count == 0 || EditorApplication.isPlaying) return 0;
            var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(path);
            if (prefab == null) return 0; // Unity said why as it imported it
            var scene = EditorSceneManager.NewPreviewScene();
            try
            {
                var made = (GameObject)PrefabUtility.InstantiatePrefab(prefab, scene);
                return ExportFrom(new[] { made }, IdInPrefab, path, folder, guid, stale, false);
            }
            catch (Exception e)
            {
                Cant(path, "its colliders", e.Message, "Fix the reported problem and save.");
                return 0;
            }
            finally
            {
                EditorSceneManager.ClosePreviewScene(scene);
            }
        }

        // A component's ID in its scene, as the bake numbers it (add_instance_ids in compiler/cli/unity_assets.c): its
        // document's, or for one of a prefab's instance, Unity's own for the objects of an instance
        internal static long IdInScene(Component c)
        {
            var global = GlobalObjectId.GetGlobalObjectIdSlow(c);
            return unchecked((long)(global.targetPrefabId == 0 ? global.targetObjectId
                : (global.targetPrefabId ^ global.targetObjectId) & 0x7FFFFFFFFFFFFFFF));
        }

        // ...and in the prefab an instance is of, which says it of its own objects and those of its nested prefabs
        internal static long IdInPrefab(Component c)
        {
            var its = PrefabUtility.GetCorrespondingObjectFromSource(c);
            return its != null && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(its, out string _, out long id) ? id : 0;
        }

        static string NameOf(string guid, long id) => $"{guid}_{id.ToString(CultureInfo.InvariantCulture)}";

        // What an export is of, the first line of its .txt: the scene or prefab and what the shapes were made with, the lines
        // after it, each as the asset database hashes it
        static string From(string word, string file, IEnumerable<string> madeWith)
        {
            var hash = AssetDatabase.GetAssetDependencyHash(file);
            foreach (var path in madeWith)
            {
                hash.Append(path);
                var its = AssetDatabase.GetAssetDependencyHash(path);
                hash.Append(ref its);
            }
            return $"{HeadOf(word)} {hash}";
        }

        // What the shapes of `c`, or the tiles in it, are made with besides its own file, `file`: each tile of its tilemap, or
        // of those a composite merges, with what that is made with (its sprite; its script, which says its collider as the scene
        // opens), and each prefab with an instance above it, where its Grid may be, or under a composite, which merges
        // colliders there; with one, those it is a variant of or nested in
        static SortedSet<string> MadeWith(Component c, string file)
        {
            var paths = new SortedSet<string>(StringComparer.Ordinal);
            void Prefab(Transform t)
            {
                if (!PrefabUtility.IsAnyPrefabInstanceRoot(t.gameObject)) return;
                for (var its = PrefabUtility.GetCorrespondingObjectFromSource(t.gameObject); its != null; its = PrefabUtility.GetCorrespondingObjectFromSource(its))
                {
                    var path = AssetDatabase.GetAssetPath(its);
                    if (!string.IsNullOrEmpty(path) && path != file) paths.Add(path);
                }
            }
            for (var t = c.transform; t != null; t = t.parent) Prefab(t);
            var merges = c is CompositeCollider2D;
            if (merges)
            {
                foreach (var t in c.GetComponentsInChildren<Transform>(true)) Prefab(t);
            }
#if PURR_UNITY_TILEMAP
            foreach (var map in merges ? c.GetComponentsInChildren<UnityEngine.Tilemaps.Tilemap>(true) : c.GetComponents<UnityEngine.Tilemaps.Tilemap>())
            {
                var tiles = new UnityEngine.Tilemaps.TileBase[map.GetUsedTilesCount()];
                map.GetUsedTilesNonAlloc(tiles);
                foreach (var tile in tiles)
                {
                    if (tile != null) Uses(AssetDatabase.GetAssetPath(tile), paths);
                }
            }
#endif
            return paths;
        }

        // Adds the asset `path` to what something is made with, and what that asset names itself
        internal static void Uses(string path, SortedSet<string> paths)
        {
            // (the object a tile puts at its cell is no part of its shape)
            if (string.IsNullOrEmpty(path) || path.EndsWith(".prefab", StringComparison.OrdinalIgnoreCase) || !paths.Add(path)) return;
            foreach (var used in AssetDatabase.GetDependencies(path, false)) Uses(used, paths);
        }

        // Whether the export a build's line asks for, of the scene, prefab or tile `file`, is there and of what it's made with
        // now, and no older than that file and the prefabs it came from, which the bake holds it to (one saved unchanged is
        // exported again)
        internal static bool Current(string folder, string guid, long id, string word, string file)
        {
            var name = Path.Combine(folder, NameOf(guid, id));
            try
            {
                if (!File.Exists(name + "." + word)) return false;
                var said = Said(name);
                if (said.Length == 0) return false;
                var from = From(word, file, said.Skip(1));
                if (said[0] != from && !(said[0] == from + PurrMeshes.Unsaved && PurrMeshes.OpenUnsaved(file))) return false;
                var written = File.GetLastWriteTimeUtc(name + "." + word);
                return written >= File.GetLastWriteTimeUtc(file)
                    && said.Skip(1).Where(PurrKeptMeshes.IsPrefab).All(prefab => written >= File.GetLastWriteTimeUtc(prefab));
            }
            catch (IOException)
            {
                return false;
            }
        }

        static string[] Said(string name) => File.Exists(name + ".txt") ? File.ReadAllLines(name + ".txt") : Array.Empty<string>();

        // Exports what `ids` names of what's under `roots`, the objects of the scene or prefab `path`, whose IDs there are
        // `idOf`'s, and leaves the objects as they were
        static int ExportFrom(GameObject[] roots, Func<Component, long> idOf, string path, string folder, string guid, List<(string word, long id)> ids, bool unsaved)
        {
            var asked = new HashSet<long>(ids.Select(its => its.id));
            var found = new Dictionary<long, Behaviour>();
            foreach (var root in roots)
            {
                foreach (var c in root.GetComponentsInChildren<Behaviour>(true))
                {
#if PURR_UNITY_TILEMAP
                    if (!(c is CompositeCollider2D || c is UnityEngine.Tilemaps.TilemapCollider2D || c is GridLayout)) continue;
#else
                    if (!(c is CompositeCollider2D)) continue;
#endif
                    var id = idOf(c);
                    // (one on an inactive object is left for the next build at rest in Play, where to activate it runs the
                    // game's code)
                    if (asked.Contains(id) && (c.gameObject.activeInHierarchy || !EditorApplication.isPlaying)) found[id] = c;
                }
            }
            // One that is off has no shapes in Unity, nor has one on an inactive object: on while they're read, as the game's
            // code may turn it on (the bake names one that is off only then). A script's change of it leaves the scene unmarked
            var off = new List<Behaviour>();
            var inactive = new List<GameObject>();
            try
            {
                foreach (var c in found.Values)
                {
                    if (!c.enabled)
                    {
                        off.Add(c);
                        c.enabled = true;
                    }
                    for (var t = c.transform; t != null; t = t.parent)
                    {
                        if (t.gameObject.activeSelf) continue;
                        inactive.Add(t.gameObject);
                        t.gameObject.SetActive(true);
                    }
                }
                return ExportFound(found, path, folder, guid, ids, unsaved);
            }
            finally
            {
                foreach (var o in inactive) o.SetActive(false);
                foreach (var c in off) c.enabled = false;
            }
        }

        static int ExportFound(Dictionary<long, Behaviour> found, string path, string folder, string guid, List<(string word, long id)> ids, bool unsaved)
        {
            var exported = 0;
#if PURR_UNITY_TILEMAP
            // A tilemap's shapes are made at its next update, which a scene just opened hasn't had: made now, and a
            // composite merges them again as they are. It keeps any other collider's as its scene's file has them, however a
            // prefab changed since: as Unity does in Play, so that's what it has in the match. Each tile is asked again first
            // what it is, as Unity does as Play begins and as a prefab is instantiated in it: a scene that's open, and the
            // editor's own instance of a prefab, have a tile whose Collider Type changed as it was
            var asked = new HashSet<UnityEngine.Tilemaps.Tilemap>();
            void Ask(UnityEngine.Tilemaps.Tilemap map)
            {
                if (!EditorApplication.isPlaying && asked.Add(map)) map.RefreshAllTiles();
            }
            foreach (var o in found.Values)
            {
                if (o is UnityEngine.Tilemaps.Tilemap its) Ask(its);
                if (!(o is Collider2D)) continue;
                foreach (var map in o is CompositeCollider2D ? o.GetComponentsInChildren<UnityEngine.Tilemaps.TilemapCollider2D>(true) : o.GetComponents<UnityEngine.Tilemaps.TilemapCollider2D>())
                {
                    Ask(map.GetComponent<UnityEngine.Tilemaps.Tilemap>());
                    map.ProcessTilemapChanges();
                }
            }
#endif
            foreach (var (word, id) in ids)
            {
                if (!found.TryGetValue(id, out var its)) continue; // Gone since the build, and the next one names it no more; or inactive in Play
#if PURR_UNITY_TILEMAP
                if (its is GridLayout map)
                {
                    if (word != TilesWord) continue;
                    try
                    {
                        Put(folder, guid, id, word, PurrTiles.Text(map, folder, path, ref exported), path, MadeWith(map, path), unsaved);
                        exported++;
                    }
                    catch (Exception e)
                    {
                        Say($"purr: can't export the tiles of {map.name} in {path} ({e.Message}). The match has none in it. Fix the reported problem and save.");
                    }
                    continue;
                }
                if (word == RestWord && its is CompositeCollider2D merging)
                {
                    try
                    {
                        Put(folder, guid, id, word, Text(merging, Rest(merging)), path, MadeWith(merging, path), unsaved);
                        exported++;
                    }
                    catch (Exception e)
                    {
                        Cant(path, $"{merging.name}'s {merging.GetType().Name}", e.Message, "Fix the reported problem and save.");
                    }
                    continue;
                }
#endif
                if (word != Word || !(its is Collider2D c)) continue;
                var group = new PhysicsShapeGroup2D();
                var shapeCount = c.shapeCount > 0 ? c.GetShapes(group) : 0;
                if (shapeCount == 0 && c is CompositeCollider2D composite && composite.isActiveAndEnabled)
                {
                    // ...and a composite merges what it names when they change: once more, where it has nothing yet
                    composite.GenerateGeometry();
                    if (composite.shapeCount > 0) composite.GetShapes(group);
                }
                try
                {
                    Put(folder, guid, id, word, Text(c, group), path, MadeWith(c, path), unsaved);
                    exported++;
                }
                catch (Exception e)
                {
                    Cant(path, $"{c.name}'s {c.GetType().Name}", e.Message, "Fix the reported problem and save.");
                }
            }
            return exported;
        }

        static string F(float v) => v.ToString("R", CultureInfo.InvariantCulture);

#if PURR_UNITY_TILEMAP
        // The shapes of what a composite merges besides tilemaps: as it's generated once more with those off
        static PhysicsShapeGroup2D Rest(CompositeCollider2D composite)
        {
            var group = new PhysicsShapeGroup2D();
            var maps = composite.GetComponentsInChildren<UnityEngine.Tilemaps.TilemapCollider2D>(true).Where(m => m.enabled && m.composite == composite).ToList();
            try
            {
                foreach (var map in maps) map.enabled = false;
                composite.GenerateGeometry();
                if (composite.shapeCount > 0) composite.GetShapes(group);
            }
            finally
            {
                foreach (var map in maps) map.enabled = true;
                composite.GenerateGeometry();
            }
            return group;
        }
#endif

        // Writes an export, beside and moved over it, then what it was exported from, the first line of it `path` and what
        // else it's made with as they are now
        internal static void Put(string folder, string guid, long id, string word, string text, string path, SortedSet<string> madeWith, bool unsaved)
        {
            var name = Path.Combine(folder, NameOf(guid, id));
            // One that was here and is gone counts still, so that the shapes have it again where it's put back
            foreach (var was in Said(name).Skip(1))
            {
                if (AssetDatabase.GetMainAssetTypeAtPath(was) == null) madeWith.Add(was);
            }
            var file = name + "." + word;
            Directory.CreateDirectory(folder);
            var written = file + ".tmp";
            File.WriteAllText(written, text);
            if (File.Exists(file)) File.Delete(file);
            File.Move(written, file);
            File.WriteAllText(name + ".txt", From(word, path, madeWith) + (unsaved ? PurrMeshes.Unsaved : "") + "\n" + string.Join("\n", madeWith));
        }

        // The shapes of `group`, which GetShapes gave in its own space (the Rigidbody2D's, or the world's), in the
        // collider's object's space
        static string Text(Collider2D c, PhysicsShapeGroup2D group)
        {
            var text = new StringBuilder(Head).Append('\n');
            var toObject = c.transform.worldToLocalMatrix * group.localToWorldMatrix;
            for (var i = 0; i < group.shapeCount; i++)
            {
                var shape = group.GetShape(i);
                var form = shape.shapeType == PhysicsShapeType2D.Polygon ? 'p' : shape.shapeType == PhysicsShapeType2D.Edges ? 'e' : ' ';
                if (form == ' ') continue; // A circle or a capsule, which neither makes
                text.Append(form).Append(' ').Append(F(shape.radius)).Append(' ').Append(shape.vertexCount.ToString(CultureInfo.InvariantCulture));
                for (var j = 0; j < shape.vertexCount; j++)
                {
                    var p = toObject.MultiplyPoint3x4(group.GetShapeVertex(i, j));
                    text.Append(' ').Append(F(p.x)).Append(' ').Append(F(p.y));
                }
                text.Append('\n');
            }
            return text.ToString();
        }

        static void Cant(string path, string what, string why, string fix) =>
            Say($"purr: can't export the shapes of {what} in {path} ({why}). It won't collide in the match. {fix}");

        internal static void Say(string warning) => Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}", warning);
#endif
    }
}
