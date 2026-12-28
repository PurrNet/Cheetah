using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Reflection;
using System.Text.RegularExpressions;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Editor
{
    // The meshes of MeshColliders kept in a scene's or a prefab's own file, not a model's (ProBuilder's, or one a script
    // made and the scene saved), exported for the simulation as PurrMeshes exports a model's:
    // Library/Purr/meshes/<the file's guid>_<the mesh's fileID>.mesh, which the bake names as it does a model's mesh
    // (physics_kept_in in compiler/cli/unity_physics.inc). What an export is of is the file and everything it depends on,
    // as the asset database hashes them; one is exported again where that changed, where the file is newer than the
    // export, or where the file is open with changes not saved, which purr builds from (PurrUnsaved). A prefab's mesh is
    // one of its assets, found as a model's is; a scene's is found through its MeshColliders (by its fileID there: FileIdOf), the scene opened beside the
    // others and closed after where it isn't loaded, and left for the next build at rest in Play.
    static class PurrKeptMeshes
    {
        // A pass's hashes of the files it met, each hashed once (Begin clears them)
        static readonly Dictionary<string, string> hashes = new Dictionary<string, string>();

        internal static void Begin() => hashes.Clear();

        internal static bool IsScene(string path) => path.EndsWith(".unity", StringComparison.OrdinalIgnoreCase);
        internal static bool IsPrefab(string path) => path.EndsWith(".prefab", StringComparison.OrdinalIgnoreCase);

        // What an export of a mesh kept in `path` is of: the file and everything it depends on (PurrMeshes.FileHash)
        internal static string From(string path)
        {
            if (!hashes.TryGetValue(path, out var hash)) hashes[path] = hash = PurrMeshes.FileHash(path);
            return $"PURRMESH {PurrMeshes.Version} kept {hash}";
        }

        // Whether the prefab is open in Prefab Mode with changes not saved
        internal static bool Unsaved(string path)
        {
            var stage = PrefabStageUtility.GetCurrentPrefabStage();
            return stage != null && stage.assetPath == path && stage.scene.isDirty;
        }

        /// <summary>
        /// Exports the meshes `wanted` names, by their scenes' guids, whose export is missing or stale, into `folder`.
        /// Returns how many it exported; one it can't is said in the Console, and its MeshColliders have no shape in the
        /// simulation.
        /// </summary>
        internal static int Export(string folder, Dictionary<string, List<long>> wanted)
        {
            var exported = 0;
            foreach (var pair in wanted)
            {
                var path = AssetDatabase.GUIDToAssetPath(pair.Key);
                if (string.IsNullOrEmpty(path) || !IsScene(path)) continue;
                var scene = SceneManager.GetSceneByPath(path);
                var loaded = scene.IsValid() && scene.isLoaded;
                var from = From(path);
                var file = Path.Combine(PurrSettings.ProjectFolder, path);
                var stale = new List<long>();
                foreach (var id in pair.Value)
                {
                    var name = Path.Combine(folder, $"{pair.Key}_{id.ToString(CultureInfo.InvariantCulture)}");
                    if ((loaded && scene.isDirty) || !PurrMeshes.Current(name + ".mesh", name + ".txt", from, file)) stale.Add(id);
                }
                if (stale.Count == 0) continue;
                if (EditorApplication.isPlayingOrWillChangePlaymode) continue; // Play's objects aren't the file's: the next build at rest
                var opened = false;
                if (!loaded)
                {
                    try
                    {
                        scene = EditorSceneManager.OpenScene(path, OpenSceneMode.Additive);
                        opened = true;
                    }
                    catch (Exception e)
                    {
                        PurrMeshes.Cant($"the meshes kept in {path}", e.Message, "Fix the reported problem and save.");
                        continue;
                    }
                }
                try
                {
                    var found = MeshesOf(scene, file);
                    foreach (var id in stale)
                    {
                        if (!found.TryGetValue(id, out var mesh)) continue; // Gone since the build: the next one names it no more
                        if (PurrMeshes.TryWrite(mesh, path, Path.Combine(folder, $"{pair.Key}_{id.ToString(CultureInfo.InvariantCulture)}.mesh"), from)) exported++;
                    }
                }
                finally
                {
                    if (opened) EditorSceneManager.CloseScene(scene, true);
                }
            }
            return exported;
        }

        // A MeshCollider of the file's own and the mesh of the file's its m_Mesh names: `{fileID: N}`, no guid. A line's
        // text takes no '\r' (`.` would): with Windows line endings each line would match two ways, and a collider of an
        // asset's mesh, which matches none, would be tried in all their combinations, seconds for each
        static readonly Regex kept = new Regex(@"--- !u!64 &(-?\d+)\r?\nMeshCollider:(?:\r?\n  [^\r\n]*)*?\r?\n  m_Mesh: \{fileID: (-?\d+)\}", RegexOptions.CultureInvariant);

        // The meshes of the scene's MeshColliders that are kept in the scene's file, by their fileIDs there: each
        // collider of the scene's own found by its fileID (its GlobalObjectId) and the mesh its document names, as the
        // bake read them; a mesh the file has no collider of (a prefab instance's change), by its own fileID (FileIdOf)
        static Dictionary<long, Mesh> MeshesOf(Scene scene, string path)
        {
            var named = new Dictionary<long, long>();
            try
            {
                foreach (Match m in kept.Matches(File.ReadAllText(path)))
                    named[long.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture)] = long.Parse(m.Groups[2].Value, CultureInfo.InvariantCulture);
            }
            catch (IOException)
            {
            }
            var found = new Dictionary<long, Mesh>();
#if PURR_UNITY_PHYSICS // (a project without the module has no MeshCollider)
            foreach (var root in scene.GetRootGameObjects())
            {
                foreach (var c in root.GetComponentsInChildren<MeshCollider>(true))
                {
                    var mesh = c.sharedMesh;
                    if (mesh == null) continue;
                    var global = GlobalObjectId.GetGlobalObjectIdSlow(c);
                    if (global.targetPrefabId == 0 && named.TryGetValue(unchecked((long)global.targetObjectId), out var id)) found[id] = mesh;
                    else if (!AssetDatabase.Contains(mesh) && (id = FileIdOf(mesh)) != 0 && !found.ContainsKey(id)) found[id] = mesh; // (not an asset's)
                }
            }
#endif
            return found;
        }

        static readonly PropertyInfo inspectorMode =
            typeof(SerializedObject).GetProperty("inspectorMode", BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic);

        // An object's fileID in its scene: its GlobalObjectId's, where it has one (a GameObject's, a component's), or what
        // the Inspector's Debug mode shows as its Local Identifier In File, which a scene's mesh has where GlobalObjectId
        // gives none; 0 for one not saved yet
        static long FileIdOf(UnityEngine.Object o)
        {
            var global = GlobalObjectId.GetGlobalObjectIdSlow(o);
            if (global.identifierType == 2 && global.targetPrefabId == 0 && global.targetObjectId != 0) return unchecked((long)global.targetObjectId);
            if (inspectorMode == null) return 0;
            using var serialized = new SerializedObject(o);
            inspectorMode.SetValue(serialized, InspectorMode.Debug);
            return serialized.FindProperty("m_LocalIdentfierInFile")?.longValue ?? 0;
        }
    }
}
