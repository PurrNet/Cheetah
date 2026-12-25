using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Text;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Editor
{
    // The shapes Unity's 2D physics makes of a scene's TilemapCollider2Ds and CompositeCollider2Ds, exported for the
    // simulation. A tilemap's shapes aren't in the scene's file: Unity makes them as
    // the scene loads, from each tile's Collider Type, its sprite's physics shape and the Grid; a composite merges what it
    // names by Clipper, and what its file keeps of that is as it was last generated. So the editor asks Unity's own
    // (Collider2D.GetShapes) and writes them as Library/Purr/meshes/<scene's guid>_<collider's fileID>.shapes2d, which
    // the bake reads in place of the component, beside a .txt of what it was exported from. A build lists each one of its
    // scenes it met (PurrMeshes' wanted.txt, a line `<guid> <fileID> shapes2d`), and PurrMeshes.Export hands them here
    // before and after each build, as it does its meshes: a scene with one missing, or exported before the scene or what
    // it depends on (its tiles, their sprites) last changed, or loaded with changes not saved, is exported again. A scene
    // that isn't loaded is opened beside the others and closed after; in Play, only a loaded one is.
    //
    // The file is a text: "PURRSHAPES2D 1", then a line a shape: "p" a convex polygon, "e" a chain of edges (a
    // composite's Outlines), its radius, its points' count, and each point's x and y in the collider's object's own
    // space, as floats that read back to the same bits. Nothing is said of what's exported: the Console is for what
    // needs fixing.
    static class PurrShapes2D
    {
        internal const string Word = "shapes2d";
#if !PURR_UNITY_PHYSICS2D
        // A project with no Physics 2D module has no collider to ask, and Unity drops a scene's as it loads
        internal static int Export(string folder, Dictionary<string, List<long>> wanted) => 0;
#else
        const string Head = "PURRSHAPES2D 1";

        static MethodInfo processTilemap;

        /// <summary>
        /// Exports the shapes of the colliders `wanted` names, by their scenes' guids, whose export is missing or stale,
        /// into `folder`. Returns how many it exported; one it can't is said in the Console, and has no shape in the
        /// simulation.
        /// </summary>
        internal static int Export(string folder, Dictionary<string, List<long>> wanted)
        {
            var exported = 0;
            foreach (var pair in wanted)
            {
                var path = AssetDatabase.GUIDToAssetPath(pair.Key);
                if (string.IsNullOrEmpty(path) || !path.EndsWith(".unity", StringComparison.OrdinalIgnoreCase)) continue;
                var scene = SceneManager.GetSceneByPath(path);
                var loaded = scene.IsValid() && scene.isLoaded;
                var from = $"{Head} {PurrMeshes.FileHash(path)}";
                var stale = new List<long>();
                foreach (var id in pair.Value)
                {
                    if ((loaded && scene.isDirty) || !Current(folder, pair.Key, id, from, path)) stale.Add(id);
                }
                if (stale.Count == 0) continue;
                var opened = false;
                if (!loaded)
                {
                    if (EditorApplication.isPlayingOrWillChangePlaymode) continue; // The next build at rest exports it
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
                    exported += ExportScene(scene, path, folder, pair.Key, stale, from);
                }
                finally
                {
                    if (opened) EditorSceneManager.CloseScene(scene, true);
                }
            }
            return exported;
        }

        static string NameOf(string guid, long id) => $"{guid}_{id.ToString(CultureInfo.InvariantCulture)}";

        // ...and no older than the scene's file, which the bake holds it to (a scene saved unchanged is exported again)
        static bool Current(string folder, string guid, long id, string from, string scene)
        {
            var name = Path.Combine(folder, NameOf(guid, id));
            try
            {
                return File.Exists(name + ".shapes2d") && File.Exists(name + ".txt") && File.ReadAllText(name + ".txt").Split('\n')[0] == from
                    && File.GetLastWriteTimeUtc(name + ".shapes2d") >= File.GetLastWriteTimeUtc(scene);
            }
            catch (IOException)
            {
                return false;
            }
        }

        static int ExportScene(Scene scene, string path, string folder, string guid, List<long> ids, string from)
        {
            var found = new Dictionary<long, Collider2D>();
            foreach (var root in scene.GetRootGameObjects())
            {
                foreach (var c in root.GetComponentsInChildren<Collider2D>(true))
                {
                    var global = GlobalObjectId.GetGlobalObjectIdSlow(c);
                    var id = unchecked((long)global.targetObjectId);
                    if (global.targetPrefabId == 0 && ids.Contains(id)) found[id] = c;
                }
            }
            // One that is off has no shapes in Unity: on while they're read, as the game's code may turn it on (the bake names
            // one that is off only then). A script's change of it leaves the scene unmarked
            var off = new List<Collider2D>();
            foreach (var c in found.Values)
            {
                if (c.enabled) continue;
                c.enabled = true;
                off.Add(c);
            }
            // A tilemap's shapes are made at its next update, which a scene just opened hasn't had: made now (by its name,
            // as a project may have no Tilemap module)
            foreach (var c in found.Values)
            {
                if (c.GetType().Name != "TilemapCollider2D") continue;
                processTilemap ??= c.GetType().GetMethod("ProcessTilemapChanges", Type.EmptyTypes);
                processTilemap?.Invoke(c, null);
            }
            var exported = 0;
            foreach (var id in ids)
            {
                if (!found.TryGetValue(id, out var c)) continue; // Gone since the build: the next one names it no more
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
                    Write(c, group, Path.Combine(folder, NameOf(guid, id)), from);
                    exported++;
                }
                catch (Exception e)
                {
                    Cant(path, $"{c.name}'s {c.GetType().Name}", e.Message, "Fix the reported problem and save.");
                }
            }
            foreach (var c in off) c.enabled = false;
            return exported;
        }

        static string F(float v) => v.ToString("R", CultureInfo.InvariantCulture);

        // The shapes of `group`, which GetShapes gave in its own space (the Rigidbody2D's, or the world's), in the
        // collider's object's space, as `name`.shapes2d: written beside and moved over it, then what it was exported from
        static void Write(Collider2D c, PhysicsShapeGroup2D group, string name, string from)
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
            var file = name + ".shapes2d";
            Directory.CreateDirectory(Path.GetDirectoryName(file) ?? ".");
            var written = file + ".tmp";
            File.WriteAllText(written, text.ToString());
            if (File.Exists(file)) File.Delete(file);
            File.Move(written, file);
            File.WriteAllText(name + ".txt", from);
        }

        static void Cant(string path, string what, string why, string fix)
        {
            Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                $"purr: can't export the shapes of {what} in {path} ({why}). It won't collide in the match. {fix}");
        }
#endif
    }
}
