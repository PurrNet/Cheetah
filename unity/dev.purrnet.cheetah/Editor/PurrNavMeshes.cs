#if PURR_UNITY_AI
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using UnityEditor;
using UnityEngine;
using UnityEngine.AI;
using PurrNet.Cheetah.Unity;

namespace PurrNet.Cheetah.Editor
{
    // The NavMeshes the project's NavMeshSurfaces and scenes have, exported for the simulated code that asks them
    // (Navigation.FindPath). A build lists each it meets (PurrMeshes' wanted.txt, a line `<guid> <fileID> navmesh`), where
    // the game asks any, and reads each as this writes it: Library/Purr/meshes/<guid>_<fileID>.navmesh, beside it a .txt of
    // what it was exported from.
    //
    // An export is what was baked and no setting of the project's: the agent type it was baked for and how large that was,
    // where, its triangles in its own space, each with its area, and the links the bake generated between them (Generate Links
    // of its surface, and of its objects). What the areas cost, how high the agent type steps and what it's called are read from
    // the project's settings by the build, so changing them needs no export.
    //
    // Unity gives a NavMesh's triangles only of all the editor has loaded at once, so the NavMesh is loaded beside those of
    // the open scenes for a moment, and what they have is left out. They stay as they are, and so does a match being played.
    // An obstacle of an open scene would carve this one too: the match cuts its own holes, so none carves in that moment.
    static class PurrNavMeshes
    {
        const uint Version = 3;

        // A triangle by its corners' numbers and its area. Unity gives them in an order that depends on what else is loaded,
        // so it isn't kept: they are written sorted, each from its least corner on, and the export is the same anywhere
        readonly struct Triangle : IEquatable<Triangle>, IComparable<Triangle>
        {
            public readonly Vector3 a, b, c;
            public readonly int area;

            public Triangle(Vector3 a, Vector3 b, Vector3 c, int area)
            {
                this.area = area;
                bool second = Compare(b, a) < 0 && Compare(b, c) <= 0, third = !second && Compare(c, a) < 0;
                this.a = second ? b : third ? c : a;
                this.b = second ? c : third ? a : b;
                this.c = second ? a : third ? b : c;
            }

            internal static int Compare(Vector3 p, Vector3 q) =>
                p.x != q.x ? p.x.CompareTo(q.x) : p.z != q.z ? p.z.CompareTo(q.z) : p.y.CompareTo(q.y);

            public int CompareTo(Triangle other)
            {
                var by = Compare(a, other.a);
                if (by == 0) by = Compare(b, other.b);
                if (by == 0) by = Compare(c, other.c);
                return by != 0 ? by : area.CompareTo(other.area);
            }

            public bool Equals(Triangle other) => CompareTo(other) == 0;
            public override bool Equals(object other) => other is Triangle t && Equals(t);
            public override int GetHashCode() => HashCode.Combine(a.x, a.y, a.z, b.x, b.z, c.x, c.z, area);
        }

        /// <summary>
        /// Exports the NavMesh where its export is missing or older than its asset; whether it did. One it can't is said in
        /// the Console.
        /// </summary>
        internal static bool Export(string folder, string guid, long id)
        {
            var path = AssetDatabase.GUIDToAssetPath(guid);
            if (string.IsNullOrEmpty(path)) return false; // Not in the project: the build says so at its surface
            var name = Path.Combine(folder, $"{guid}_{id.ToString(CultureInfo.InvariantCulture)}");
            var from = $"PURRNAV {Version} " + AssetDatabase.GetAssetDependencyHash(path);
            if (PurrMeshes.Current(name + ".navmesh", name + ".txt", from, Path.Combine(PurrSettings.ProjectFolder, path))) return false;
            NavMeshData data = null;
            foreach (var o in AssetDatabase.LoadAllAssetsAtPath(path))
            {
                if (o is NavMeshData n && AssetDatabase.TryGetGUIDAndLocalFileIdentifier(n, out string _, out long local) && local == id) data = n;
            }
            if (data == null)
            {
                Cant(path, "the NavMesh isn't there anymore", "Press Bake on its NavMeshSurface again and save the scene or prefab.");
                return false;
            }
            try
            {
                var text = Written(data);
                Directory.CreateDirectory(folder);
                File.WriteAllText(name + ".navmesh.tmp", text);
                File.Copy(name + ".navmesh.tmp", name + ".navmesh", true);
                File.Delete(name + ".navmesh.tmp");
                File.WriteAllText(name + ".txt", from);
            }
            catch (Exception e)
            {
                Cant(path, e.Message, "Fix the reported problem, then press Bake on its NavMeshSurface again.");
                return false;
            }
            return true;
        }

        static void Cant(string path, string why, string fix)
        {
            Debug.LogFormat(LogType.Warning, LogOption.NoStacktrace, null, "{0}",
                $"purr: can't export the NavMesh {path} ({why}). Simulated code finds no path on it. {fix}");
        }

        static string Written(NavMeshData data)
        {
            var baked = new SerializedObject(data);
            var agent = baked.FindProperty("m_AgentTypeID");
            if (agent == null) throw new InvalidOperationException("this version of Unity doesn't say its agent type");
            // How large who walks it is: a hole is as much wider. (Where Unity doesn't say, the build takes its agent type's)
            var sizes = new StringBuilder();
            foreach (var size in new[] { "agentRadius", "agentHeight" })
            {
                if (baked.FindProperty("m_NavMeshBuildSettings." + size) is SerializedProperty found && found.floatValue > 0)
                    sizes.Append(size == "agentRadius" ? ", \"radius\": " : ", \"height\": ").Append(Num(found.floatValue));
            }
            var triangles = Triangles(data);
            var points = new Dictionary<Vector3, int>();
            var all = new List<Vector3>();
            int Place(Vector3 p)
            {
                if (points.TryGetValue(p, out var at)) return at;
                points.Add(p, at = all.Count);
                all.Add(p);
                return at;
            }
            StringBuilder indices = new StringBuilder(), areas = new StringBuilder();
            foreach (var t in triangles)
            {
                var separator = areas.Length > 0 ? "," : "";
                indices.Append(separator).Append(Place(t.a)).Append(',').Append(Place(t.b)).Append(',').Append(Place(t.c));
                areas.Append(separator).Append(t.area);
            }
            // The build takes the lists as they stand, from "vertices" on (unity_navmeshes.inc)
            var o = new StringBuilder();
            Vector3 position = data.position;
            Quaternion rotation = data.rotation;
            o.Append("{ \"purrnavmesh\": 1, \"agentTypeID\": ").Append(agent.intValue.ToString(CultureInfo.InvariantCulture))
                .Append(", \"position\": [").Append(Num(position.x)).Append(',').Append(Num(position.y)).Append(',').Append(Num(position.z))
                .Append("], \"rotation\": [").Append(Num(rotation.x)).Append(',').Append(Num(rotation.y)).Append(',').Append(Num(rotation.z)).Append(',').Append(Num(rotation.w))
                .Append(']').Append(sizes).Append(",\n\"vertices\": [");
            for (var i = 0; i < all.Count; i++)
            {
                if (i > 0) o.Append(i % 8 == 0 ? ",\n" : ",");
                o.Append(Num(all[i].x)).Append(',').Append(Num(all[i].y)).Append(',').Append(Num(all[i].z));
            }
            Links(baked, o.Append("],\n\"indices\": [").Append(indices).Append("],\n\"areas\": [").Append(areas).Append(']'));
            return o.Append(" }\n").ToString();
        }

        // Its generated links, by the names of the package's own (Navigation.BakedLink): each goes one way, down or across, and
        // one agent at a time takes it. Its Radius is how far to the side its ends join ground, and an agent's step how far up or down
        static void Links(SerializedObject baked, StringBuilder o)
        {
            var links = baked.FindProperty("m_OffMeshLinks");
            if (links == null || links.arraySize == 0) return;
            o.Append(",\n\"links\": [");
            for (var i = 0; i < links.arraySize; i++)
            {
                var link = links.GetArrayElementAtIndex(i);
                SerializedProperty Of(string name) => link.FindPropertyRelative(name) ?? throw new InvalidOperationException($"this version of Unity doesn't say its links' {name}");
                Vector3 start = Of("m_Start").vector3Value, end = Of("m_End").vector3Value;
                var area = Of("m_Area").intValue;
                o.Append(i > 0 ? ",\n" : "\n").Append("{ \"start\": [").Append(Num(start.x)).Append(',').Append(Num(start.y)).Append(',').Append(Num(start.z))
                    .Append("], \"end\": [").Append(Num(end.x)).Append(',').Append(Num(end.y)).Append(',').Append(Num(end.z))
                    .Append("], \"bothWays\": ").Append(Of("m_LinkDirection").intValue == 0 ? "false" : "true")
                    .Append(", \"area\": ").Append(area).Append(", \"mask\": ").Append(unchecked((int)(1u << area)))
                    .Append(", \"reach\": ").Append(Num(Of("m_Radius").floatValue)).Append(", \"rise\": -1, \"single\": true, \"kind\": ").Append(Of("m_LinkType").intValue).Append(" }");
            }
            o.Append(']');
        }

        static string Num(float f) => (f + 0f).ToString("R", CultureInfo.InvariantCulture); // (no -0)

        // The NavMesh's own triangles, sorted: those there are with it loaded where it wasn't baked but at the origin, which is
        // its own space, less those there are without it. (Unity fills an obstacle's hole as a NavMesh is loaded after it stopped
        // carving, so what's there without this one is asked last)
        static List<Triangle> Triangles(NavMeshData data)
        {
            var carving = new List<NavMeshObstacle>();
            foreach (var one in Resources.FindObjectsOfTypeAll<NavMeshObstacle>())
            {
                if (one.isActiveAndEnabled && one.carving) carving.Add(one);
            }
            foreach (var one in carving) one.carving = false;
            try
            {
                var instance = NavMesh.AddNavMeshData(data, Vector3.zero, Quaternion.identity);
                if (!instance.valid) throw new InvalidOperationException("Unity can't load it");
                List<Triangle> all;
                try
                {
                    all = new List<Triangle>(Loaded());
                }
                finally
                {
                    instance.Remove();
                }
                var others = new Dictionary<Triangle, int>();
                foreach (var t in Loaded())
                {
                    others.TryGetValue(t, out var count);
                    others[t] = count + 1;
                }
                var own = new List<Triangle>();
                foreach (var t in all)
                {
                    if (others.TryGetValue(t, out var count) && count > 0) others[t] = count - 1;
                    else own.Add(t);
                }
                own.Sort();
                return own;
            }
            finally
            {
                foreach (var one in carving) one.carving = true;
            }
        }

        static IEnumerable<Triangle> Loaded()
        {
            var all = NavMesh.CalculateTriangulation();
            for (var i = 0; i + 3 <= all.indices.Length; i += 3)
                yield return new Triangle(all.vertices[all.indices[i]], all.vertices[all.indices[i + 1]], all.vertices[all.indices[i + 2]], all.areas[i / 3]);
        }
    }
}
#endif
