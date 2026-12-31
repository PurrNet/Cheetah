using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using Unity.Collections;
using UnityEditor;
using UnityEngine;
using UnityEngine.SceneManagement;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // The meshes of the game's MeshColliders and the terrains of its TerrainColliders, exported for the simulation.
    // A build of the game lists each mesh a MeshCollider of
    // its scenes and prefabs names, and each TerrainData a TerrainCollider does (Library/Purr/meshes/wanted.txt, a line
    // `<guid> <fileID>` a mesh, `<guid> <fileID> terrain` a terrain), and reads each as this exports it:
    // Library/Purr/meshes/<guid>_<fileID>.mesh, its points and triangles as the model's import made them, or .terrain,
    // its heights and holes, beside a .txt of what it was exported from. Before a build, one of the list whose export is
    // missing, or older than its model, its import settings or its TerrainData, is exported; after one, so is one the
    // build listed that wasn't, and the game is built once more with it (PurrBuild). Nothing is said of it: the
    // Console is for what needs fixing. The list's `animator` lines, a PurrAnimator's controller on its avatar, are
    // PurrAnimators' to export, its `model` lines, a model's objects an instance of it adds to, PurrModels', and its
    // `navmesh` lines, a NavMesh simulated code asks, PurrNavMeshes', and its `tile` lines, a tile simulated code may put in
    // a Tilemap, PurrTiles'. A mesh kept in a scene's or a prefab's own file
    // (ProBuilder's) is listed by that file's guid, and is PurrKeptMeshes' to say the staleness of, and to find in a scene.
    //
    // An export is the asset's own numbers, with no arithmetic on them: a mesh's points each once, two being one where
    // every bit of them is the same, and the triangles of its submeshes in their order, a quad two of them, a triangle
    // whose corners aren't three points left out; a terrain's heights and holes as TerrainData gives them. So what the
    // simulation has is what the editor has, on every machine that imports it the same.
    static class PurrMeshes
    {
        const string Wanted = "wanted.txt";
        internal const uint Version = 1;
        const string BuiltinGuid = "0000000000000000e000000000000000";
        const string BuiltinPath = "Library/unity default resources";

        // Unity's built-in meshes by their fileIDs, where the editor's own resources don't say theirs
        static readonly Dictionary<long, string> builtin = new Dictionary<long, string>
        {
            { 10202, "Cube.fbx" }, { 10206, "Cylinder.fbx" }, { 10207, "Sphere.fbx" }, { 10208, "Capsule.fbx" },
            { 10209, "Plane.fbx" }, { 10210, "Quad.fbx" },
        };

        /// <summary>Whether the last build listed meshes that weren't exported and are now: the game is built once more.</summary>
        internal static bool Owed;

        static string Folder => Path.Combine(PurrLibrary.BuildFolder, "meshes");

        /// <summary>
        /// Exports each mesh and terrain of the last build's list whose export is missing or older than its asset.
        /// Returns how many it exported; one it can't is said in the Console, and its colliders have no shape in the
        /// simulation.
        /// </summary>
        internal static int Export()
        {
            var list = Path.Combine(Folder, Wanted);
            string[] lines;
            try
            {
                if (!File.Exists(list)) return 0;
                lines = File.ReadAllLines(list);
            }
            catch (IOException)
            {
                return 0;
            }
            var exported = 0;
            var clips = new HashSet<string>(); // A clip two controllers play is sampled once a pass (PurrAnimators)
            Dictionary<string, List<long>> kept = null;
            Dictionary<string, List<(string word, long id)>> shapes = null;
            var tiles = new List<(string guid, long id)>();
            foreach (var line in lines)
            {
                var parts = line.Split(' ');
                if (parts.Length == 5 && parts[2] == "animator")
                {
#if PURR_UNITY_ANIMATION
                    if (parts[0].Length == 32 && parts[3].Length == 32
                        && long.TryParse(parts[1], NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var controller)
                        && long.TryParse(parts[4], NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var avatar)
                        && PurrAnimators.Export(parts[0], controller, parts[3], avatar, clips)) exported++;
#endif
                    continue;
                }
                if (parts.Length == 3 && parts[2] == "model")
                {
                    if (parts[0].Length == 32 && PurrModels.Export(parts[0])) exported++;
                    continue;
                }
                if (parts.Length == 3 && parts[2] == "navmesh")
                {
#if PURR_UNITY_AI
                    if (parts[0].Length == 32 && long.TryParse(parts[1], NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var navMesh)
                        && PurrNavMeshes.Export(Folder, parts[0], navMesh)) exported++;
#endif
                    continue;
                }
                var terrain = parts.Length == 3 && parts[2] == "terrain";
                var shaped = parts.Length == 3 && PurrShapes2D.Has(parts[2]);
                var tile = parts.Length == 3 && parts[2] == PurrShapes2D.TileWord;
                if ((parts.Length != 2 && !terrain && !shaped && !tile) || parts[0].Length != 32
                    || !long.TryParse(parts[1], NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var id)) continue;
                if (shaped)
                {
                    // A scene's or a prefab's tilemaps and composites, each file opened once (PurrShapes2D)
                    shapes ??= new Dictionary<string, List<(string word, long id)>>();
                    if (!shapes.TryGetValue(parts[0], out var ids)) shapes[parts[0]] = ids = new List<(string word, long id)>();
                    ids.Add((parts[2], id));
                }
                else if (tile) tiles.Add((parts[0], id));
                else if (terrain)
                {
                    if (ExportTerrain(parts[0], id)) exported++;
                }
                else
                {
                    var path = parts[0] == BuiltinGuid ? BuiltinPath : AssetDatabase.GUIDToAssetPath(parts[0]);
                    if (path.Length > 0 && PurrKeptMeshes.IsScene(path))
                    {
                        // A mesh kept in a scene's file, each scene opened once (PurrKeptMeshes)
                        kept ??= new Dictionary<string, List<long>>();
                        if (!kept.TryGetValue(parts[0], out var ids)) kept[parts[0]] = ids = new List<long>();
                        ids.Add(id);
                    }
                    else if (ExportOne(parts[0], id, path)) exported++;
                }
            }
#if PURR_UNITY_TILEMAP
            try
            {
                if (shapes != null) exported += PurrShapes2D.Export(Folder, shapes);
                foreach (var (guid, id) in tiles) // (those of a map were exported with it)
                {
                    if (PurrTiles.Export(Folder, guid, id)) exported++;
                }
            }
            finally
            {
                PurrTiles.Done();
            }
#else
            if (shapes != null) exported += PurrShapes2D.Export(Folder, shapes);
#endif
            if (kept != null) exported += PurrKeptMeshes.Export(Folder, kept);
            return exported;
        }

        // What an export of a scene open with changes not saved says after what it's of: once they're let go of, it's no
        // export of the scene's file, which didn't change
        internal const string Unsaved = " unsaved";

        internal static bool OpenUnsaved(string path)
        {
            var scene = SceneManager.GetSceneByPath(path);
            return scene.IsValid() && scene.isLoaded && scene.isDirty;
        }

        /// <summary>
        /// Whether what the last build listed has an export only its scene can give (a mesh kept in it), or its scene or
        /// prefab (its tilemaps' shapes), or a tile, that's missing or of what that was: Export would open it.
        /// </summary>
        internal static bool SceneChanged()
        {
            try
            {
                var list = Path.Combine(Folder, Wanted);
                if (!File.Exists(list)) return false;
                foreach (var line in File.ReadAllLines(list))
                {
                    var parts = line.Split(' ');
                    var shaped = parts.Length == 3 && PurrShapes2D.Has(parts[2]);
                    var tile = parts.Length == 3 && parts[2] == PurrShapes2D.TileWord;
                    if ((parts.Length != 2 && !shaped && !tile) || !long.TryParse(parts[1], NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out var id)) continue;
                    var path = AssetDatabase.GUIDToAssetPath(parts[0]);
                    if (string.IsNullOrEmpty(path) || !(tile || PurrKeptMeshes.IsScene(path) || (shaped && PurrKeptMeshes.IsPrefab(path)))) continue;
                    if (!(shaped || tile ? PurrShapes2D.Current(Folder, parts[0], id, parts[2], path) : PurrKeptMeshes.Current(Folder, parts[0], id, path))) return true;
                }
            }
            catch (IOException)
            {
            }
            return false;
        }

        // After a build: what it listed and wasn't exported is now, and the game is owed a build with it
        internal static void AfterBuild()
        {
            if (Export() > 0) Owed = true;
        }

        // A model's mesh, a built-in one, or one kept in a prefab's file (one of its assets, as a model's is; what its
        // export is of is PurrKeptMeshes')
        static bool ExportOne(string guid, long id, string path)
        {
            var name = $"{guid}_{id.ToString(CultureInfo.InvariantCulture)}";
            var file = Path.Combine(Folder, name + ".mesh");
            var isBuiltin = guid == BuiltinGuid;
            if (string.IsNullOrEmpty(path)) return false; // Not in the project: the build says so at its collider
            var kept = !isBuiltin && PurrKeptMeshes.IsPrefab(path);
            var from = isBuiltin ? $"PURRMESH {Version} unity " + Application.unityVersion
                : kept ? PurrKeptMeshes.From(path) : $"PURRMESH {Version} " + AssetDatabase.GetAssetDependencyHash(path);
            if (!(kept && PurrKeptMeshes.Unsaved(path))
                && Current(file, Path.Combine(Folder, name + ".txt"), from, isBuiltin ? null : Path.Combine(PurrSettings.ProjectFolder, path))) return false;
            var mesh = Find(path, id, isBuiltin);
            if (mesh == null)
            {
                Cant($"the mesh {id} of {path}", "the mesh isn't there anymore",
                    kept ? "Set the MeshCollider's mesh again and save the prefab." : "Set the MeshCollider's mesh again.");
                return false;
            }
            return TryWrite(mesh, path, file, from);
        }

        // Writes `mesh` (of `path`) as `file`, or says why it can't
        internal static bool TryWrite(Mesh mesh, string path, string file, string from)
        {
            try
            {
                Write(mesh, file, from);
            }
            catch (Exception e)
            {
                Cant($"the mesh {mesh.name} of {path}", e.Message,
                    mesh.isReadable ? "Fix the reported problem and save." : "Turn on Read/Write in the model's import settings.");
                return false;
            }
            return true;
        }

        // Whether the export of `file` is of what it's `from` now (the first line beside it), and no older than its model
        // (or the scene or prefab it's kept in) or the model's .meta
        internal static bool Current(string file, string beside, string from, string model)
        {
            try
            {
                if (!File.Exists(file) || !File.Exists(beside) || File.ReadAllText(beside).Split('\n')[0] != from) return false;
                if (model == null) return true;
                var written = File.GetLastWriteTimeUtc(file);
                return File.GetLastWriteTimeUtc(model) <= written && File.GetLastWriteTimeUtc(model + ".meta") <= written;
            }
            catch (IOException)
            {
                return false;
            }
        }

        static Mesh Find(string path, long id, bool isBuiltin)
        {
            foreach (var o in AssetDatabase.LoadAllAssetsAtPath(path))
            {
                if (o is Mesh m && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(m, out string _, out long local) && local == id) return m;
            }
            return isBuiltin && builtin.TryGetValue(id, out var named) ? Resources.GetBuiltinResource<Mesh>(named) : null;
        }

        [StructLayout(LayoutKind.Explicit)]
        struct Bits
        {
            [FieldOffset(0)] public float value;
            [FieldOffset(0)] public int bits;
        }

        static int BitsOf(float value) => new Bits { value = value }.bits;

        // The mesh's points, each once by its bits, and its triangles, as `file`: written
        // beside and moved over it, then what it was exported from beside it
        static void Write(Mesh mesh, string file, string from)
        {
            var points = new List<Vector3>();
            var triangles = new List<int>();
            using (var all = Mesh.AcquireReadOnlyMeshData(mesh))
            {
                var data = all[0];
                var vertices = new NativeArray<Vector3>(data.vertexCount, Allocator.TempJob, NativeArrayOptions.UninitializedMemory);
                try
                {
                    data.GetVertices(vertices);
                    var seen = new Dictionary<(int, int, int), int>(vertices.Length);
                    var one = new int[vertices.Length];
                    for (var i = 0; i < vertices.Length; i++)
                    {
                        var v = vertices[i];
                        var key = (BitsOf(v.x), BitsOf(v.y), BitsOf(v.z));
                        if (!seen.TryGetValue(key, out var at))
                        {
                            at = points.Count;
                            seen.Add(key, at);
                            points.Add(v);
                        }
                        one[i] = at;
                    }
                    for (var s = 0; s < data.subMeshCount; s++)
                    {
                        var sub = data.GetSubMesh(s);
                        var corners = sub.topology == MeshTopology.Triangles ? 3 : sub.topology == MeshTopology.Quads ? 4 : 0;
                        if (corners == 0) continue; // Lines and points, which collide with nothing in Unity either
                        var indices = new NativeArray<int>(sub.indexCount, Allocator.TempJob, NativeArrayOptions.UninitializedMemory);
                        try
                        {
                            data.GetIndices(indices, s);
                            for (var i = 0; i + corners <= indices.Length; i += corners)
                            {
                                Add(triangles, one[indices[i]], one[indices[i + 1]], one[indices[i + 2]]);
                                if (corners == 4) Add(triangles, one[indices[i]], one[indices[i + 2]], one[indices[i + 3]]);
                            }
                        }
                        finally
                        {
                            indices.Dispose();
                        }
                    }
                }
                finally
                {
                    vertices.Dispose();
                }
            }
            Directory.CreateDirectory(Path.GetDirectoryName(file) ?? ".");
            var written = file + ".tmp";
            using (var stream = new FileStream(written, FileMode.Create, FileAccess.Write))
            using (var writer = new BinaryWriter(stream))
            {
                writer.Write(Encoding.ASCII.GetBytes("PURRMESH"));
                writer.Write(Version);
                writer.Write((uint)points.Count);
                writer.Write((uint)triangles.Count);
                writer.Write(0u);
                foreach (var p in points)
                {
                    writer.Write(p.x);
                    writer.Write(p.y);
                    writer.Write(p.z);
                }
                foreach (var i in triangles) writer.Write(i);
            }
            if (File.Exists(file)) File.Delete(file);
            File.Move(written, file);
            File.WriteAllText(Path.ChangeExtension(file, ".txt"), from);
        }

        static void Add(List<int> triangles, int a, int b, int c)
        {
            if (a == b || b == c || a == c) return;
            triangles.Add(a);
            triangles.Add(b);
            triangles.Add(c);
        }

        internal static void Cant(string what, string why, string fix, string colliders = "MeshColliders")
        {
            Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                $"purr: can't export {what} ({why}). Its {colliders} won't collide in the match. {fix}");
        }

        // A TerrainData of the list, as ExportOne a mesh. A project with no Terrain module has no TerrainCollider either
        static bool ExportTerrain(string guid, long id)
        {
#if !PURR_UNITY_TERRAIN
            return false;
#else
            var name = $"{guid}_{id.ToString(CultureInfo.InvariantCulture)}";
            var file = Path.Combine(Folder, name + ".terrain");
            var path = AssetDatabase.GUIDToAssetPath(guid);
            if (string.IsNullOrEmpty(path)) return false; // Not in the project: the build says so at its collider
            var from = $"PURRTERR {Version} " + AssetDatabase.GetAssetDependencyHash(path);
            if (Current(file, Path.Combine(Folder, name + ".txt"), from, Path.Combine(PurrSettings.ProjectFolder, path))) return false;
            TerrainData data = null;
            foreach (var o in AssetDatabase.LoadAllAssetsAtPath(path))
            {
                if (o is TerrainData t && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(t, out string _, out long local) && local == id) data = t;
            }
            if (data == null)
            {
                Cant($"the TerrainData {id} of {path}", "the TerrainData isn't there anymore",
                    "Set the TerrainCollider's Terrain Data again.", "TerrainColliders");
                return false;
            }
            try
            {
                WriteTerrain(data, file, from);
            }
            catch (Exception e)
            {
                Cant($"the terrain {data.name} of {path}", e.Message, "Fix the reported problem and save.", "TerrainColliders");
                return false;
            }
            return true;
#endif
        }

#if PURR_UNITY_TERRAIN

        // The terrain's heights and holes as `file`: "PURRTERR", the version, its columns
        // and rows of heights, its cells' holes (0 where it has none), its grid's spacing and height (heightmapScale), its
        // heights by column then row (x + z * columns, each 0 to 1 of the height), and a byte a cell, 1 where it's a hole.
        // Beside it, what it was exported from, then how many of its trees have a collider, which the simulation doesn't
        // carry and the build says.
        static void WriteTerrain(TerrainData data, string file, string from)
        {
            var side = data.heightmapResolution;
            var heights = data.GetHeights(0, 0, side, side); // [z, x]
            var solid = data.GetHoles(0, 0, side - 1, side - 1); // [z, x], true where it isn't a hole
            var holes = false;
            foreach (var cell in solid) holes |= !cell;
            var scale = data.heightmapScale;
            Directory.CreateDirectory(Path.GetDirectoryName(file) ?? ".");
            var written = file + ".tmp";
            using (var stream = new FileStream(written, FileMode.Create, FileAccess.Write))
            using (var writer = new BinaryWriter(stream))
            {
                writer.Write(Encoding.ASCII.GetBytes("PURRTERR"));
                writer.Write(Version);
                writer.Write((uint)side);
                writer.Write((uint)side);
                writer.Write(holes ? (uint)((side - 1) * (side - 1)) : 0u);
                writer.Write(scale.x);
                writer.Write(scale.y);
                writer.Write(scale.z);
                for (var z = 0; z < side; z++)
                {
                    for (var x = 0; x < side; x++) writer.Write(heights[z, x]);
                }
                if (holes)
                {
                    for (var z = 0; z < side - 1; z++)
                    {
                        for (var x = 0; x < side - 1; x++) writer.Write((byte)(solid[z, x] ? 0 : 1));
                    }
                }
            }
            if (File.Exists(file)) File.Delete(file);
            File.Move(written, file);
            var trees = 0;
#if PURR_UNITY_PHYSICS // (a project without the module has no Collider)
            var prototypes = data.treePrototypes;
            foreach (var tree in data.treeInstances)
            {
                var i = tree.prototypeIndex;
                if (i >= 0 && i < prototypes.Length && prototypes[i].prefab != null && prototypes[i].prefab.GetComponent<Collider>() != null) trees++;
            }
#endif
            File.WriteAllText(Path.ChangeExtension(file, ".txt"), $"{from}\ntrees {trees.ToString(CultureInfo.InvariantCulture)}\n");
        }
#endif
    }
}
