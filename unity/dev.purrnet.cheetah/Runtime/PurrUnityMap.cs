using System;
using System.Collections.Generic;
using System.IO;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // What `purr unity` writes beside each build as unity.json: the prefabs and
    // scenes it read from the project, in the numbers of each entity's
    // UnityEngine.Source { asset, node }, and each node's GameObject as a path of names
    // from the asset's root ("Body/Arm", "Arm#1" for a second Arm under one
    // parent; "" for the root, and for a scene's own entity, which no GameObject
    // is). And the rows of each data type the build baked from the game's
    // ScriptableObject assets, in their numbers' order from 1: the asset each row is,
    // by its file's GUID and its ID in the file.
    [Serializable]
    public sealed class PurrUnityMap
    {
        [Serializable]
        public sealed class Asset
        {
            public string guid;
            public string path;
            public bool scene;
            public string[] nodes;
            // A scene's nodes that the match can have without the scene, kept, moved or taken out of it (PurrCarried)
            public int[] carried = Array.Empty<int>();
            // Its plain GameObjects that are entities for their place alone, by their nodes, where each is under what its
            // file has it under (ten numbers each: place, turn and size), and those of them the game's code can name
            // (compiler/cli/unity_plain.inc). The match has them; their GameObjects are Unity's side's until the match
            // itself changes one (PurrRunner.Plain.cs)
            public int[] plain = Array.Empty<int>();
            public float[] plainPlaces = Array.Empty<float>();
            public int[] plainReached = Array.Empty<int>();

            // `node` among them, or -1. They are in the nodes' order
            internal int Plain(int node) => plain.Length == 0 ? -1 : Array.BinarySearch(plain, node) is var at && at >= 0 ? at : -1;
            internal bool Reached(int node) => Array.BinarySearch(plainReached, node) >= 0;

            [NonSerialized] int[] above;

            // The node an entity of `node` is under as the bake writes it: the nearest above it in its file that is a
            // node too, 0 (the prefab's root, or the scene's own entity) where no other is. -1 for node 0 and for none.
            internal int Above(int node)
            {
                if (nodes == null || (uint)node >= (uint)nodes.Length) return -1;
                if (above == null)
                {
                    var of = new Dictionary<string, int>(nodes.Length, StringComparer.Ordinal);
                    for (var i = 0; i < nodes.Length; i++) of[nodes[i]] = i;
                    var found = new int[nodes.Length];
                    for (var i = 0; i < nodes.Length; i++)
                    {
                        found[i] = i == 0 ? -1 : 0;
                        for (var path = Outer(nodes[i]); path.Length > 0; path = Outer(path))
                        {
                            if (!of.TryGetValue(path, out var at)) continue;
                            found[i] = at;
                            break;
                        }
                    }
                    above = found;
                }
                return above[node];
            }

            [NonSerialized] Dictionary<string, int> places;

            // The node of `path`, -1 for none
            internal int NodeOf(string path)
            {
                if (places == null)
                {
                    places = new Dictionary<string, int>(nodes?.Length ?? 0, StringComparer.Ordinal);
                    for (var i = 0; nodes != null && i < nodes.Length; i++) places[nodes[i]] = i;
                }
                return places.TryGetValue(path, out var at) ? at : -1;
            }
        }

        // Which build's numbers these are, as its schema says (PurrSchema.numbers): empty where purr didn't say, as for a player
        [SerializeField] internal string numbers;

        // Whether it numbers the prefabs and scenes as the game of `schema` does, whose entities say those numbers
        internal bool Fits(PurrSchema schema) =>
            string.IsNullOrEmpty(numbers) || string.IsNullOrEmpty(schema?.numbers) || numbers == schema.numbers;

        // What an object's numbers are once its asset, or its place there, is gone: no entity says them (one with none says -1)
        internal const int Gone = -2;

        [NonSerialized] PurrUnityMap numberedFrom;
        [NonSerialized] int[] numbered; // By the asset's number there, its number here

        // An asset and a node of it as `from` numbers them, as this map does: one asset more or less in the project
        // gives those after it others. An asset is known by its GUID, a node by its path
        internal void Renumber(PurrUnityMap from, ref int asset, ref int node)
        {
            if (from == null || ReferenceEquals(from, this) || asset < 0) return;
            if (!string.IsNullOrEmpty(numbers) && numbers == from.numbers) return;
            if (!ReferenceEquals(from, numberedFrom))
            {
                var byGuid = new Dictionary<string, int>(assets.Length, StringComparer.Ordinal);
                for (var i = 0; i < assets.Length; i++) byGuid[assets[i].guid ?? ""] = i;
                numbered = new int[from.assets.Length];
                for (var i = 0; i < numbered.Length; i++) numbered[i] = byGuid.TryGetValue(from.assets[i].guid ?? "", out var to) ? to : Gone;
                numberedFrom = from;
            }
            var was = from.Of(asset);
            asset = was != null ? numbered[asset] : Gone;
            var path = was?.nodes != null && (uint)node < (uint)was.nodes.Length ? was.nodes[node] : null;
            node = asset >= 0 && path != null ? assets[asset].NodeOf(path) : -1;
            if (node < 0) asset = node = Gone;
        }

        public Asset[] assets = Array.Empty<Asset>();

        // A ScriptableObject class of the game's, whose assets are its data type's rows
        [Serializable]
        public sealed class Data
        {
            public string type;   // The data type, as the game names it: Game.TurretBlueprint
            public string @class; // The C# class, as Type.FullName has it
            public Row[] rows;
        }

        [Serializable]
        public sealed class Row
        {
            public string guid;
            public long file;
            public string name;
        }

        public Data[] data = Array.Empty<Data>();

        // What the cells of a scene's or a prefab's Tilemap have, once each, where simulated code uses Tilemaps: a tile, by
        // its row's name, and what of it is those cells' own (compiler/cli/unity_tilemaps.inc)
        [Serializable]
        public sealed class Kind
        {
            public string tile;
            public int own; // packages/tiles' Looks
            public int collider, flags;
            public float[] turn = Array.Empty<float>(), move = Array.Empty<float>(), color = Array.Empty<float>();
        }

        [Serializable]
        public sealed class Cells
        {
            public Kind[] kinds = Array.Empty<Kind>();
        }

        public Cells[] tilemaps = Array.Empty<Cells>(); // In their rows' order, from 1

        // What a PurrAnimator's clips change that the match doesn't have, which each machine plays itself (PurrLooks): its
        // controller, and each thing they change, in parts where a state leaves those its own clips don't have as they were
        // (compiler/cli/unity_clip_sets.inc)
        [Serializable]
        public sealed class Looks
        {
            public int hash; // The controller's, as the match has it
            public string controller, avatar;
            public long controllerFile, avatarFile;
            public bool mixed;
            public Curve[] curves = Array.Empty<Curve>();
        }

        [Serializable]
        public struct Curve
        {
            public string path, type, property;
            public int set;
        }

        public Looks[] looks = Array.Empty<Looks>();

        // The time its file had as this was read from it. None (`default`) for a map that is no file's: a player's
        // own, and what stands in for one that could not be read, which is so stale wherever there is a file.
        [NonSerialized] public DateTime written;

        // The map `purr unity` left in `folder`, with its file's time. Where there is no file, an empty one with the
        // time of none: no build wrote one, and there is nothing to ask for again until one does.
        //
        // Null, with `why`, where there is a file and it could not be read whole. Another program holds it: purr
        // writes the map beside the file and renames it over (compiler/cli/build.c), so it is never found half
        // written, but for the instant of that rename Windows gives the file to no reader, and a program that looks
        // at what was just written holds it a little longer. Or it has no text, or its text is cut short: a file
        // written in place, met between two writes. None of these is a build with no prefab and no scene, which is
        // what an empty map says, and none is given the file's time: whoever asked asks again.
        internal static PurrUnityMap Read(string folder, out string why)
        {
            why = null;
            var path = Path.Combine(folder, "unity.json");
            // The time before the text: a file written between the two is then newer than its map says, and read again
            var written = File.GetLastWriteTimeUtc(path);
            try
            {
                if (!File.Exists(path)) return new PurrUnityMap { written = written };
                string text;
                // Shared with whatever else has it or would have it: purr's rename over the file is refused while a
                // reader holds it without sharing its deletion, and its build would fail for that
                using (var file = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
                using (var reader = new StreamReader(file)) text = reader.ReadToEnd();
                var map = string.IsNullOrWhiteSpace(text) ? null : JsonUtility.FromJson<PurrUnityMap>(text);
                if (map == null)
                {
                    why = "it's empty";
                    return null;
                }
                map.assets ??= Array.Empty<Asset>();
                map.data ??= Array.Empty<Data>();
                map.tilemaps ??= Array.Empty<Cells>();
                map.looks ??= Array.Empty<Looks>();
                map.written = written;
                return map;
            }
            catch (Exception e)
            {
                why = e.Message;
                return null;
            }
        }

        // ...for what reads it once and goes on (a player's build asking which scenes hold entities): the map, or
        // after saying why it has none, an empty one that is no file's.
        public static PurrUnityMap Load(string folder)
        {
            var map = Read(folder, out var why);
            if (map != null) return map;
            Debug.LogWarning($"Purr: can't read {Path.Combine(folder, "unity.json")}: {why}");
            return new PurrUnityMap();
        }

        public static PurrUnityMap Parse(string json)
        {
            var map = JsonUtility.FromJson<PurrUnityMap>(json) ?? new PurrUnityMap();
            map.assets ??= Array.Empty<Asset>();
            map.data ??= Array.Empty<Data>();
            map.tilemaps ??= Array.Empty<Cells>();
            map.looks ??= Array.Empty<Looks>();
            return map;
        }

        // Whether `purr unity` has written another since this one.
        public bool Stale(string folder)
        {
            return File.GetLastWriteTimeUtc(Path.Combine(folder, "unity.json")) != written;
        }

        public Asset Of(int asset)
        {
            return (uint)asset < (uint)assets.Length ? assets[asset] : null;
        }

        // The rows of the ScriptableObject class `fullName` (Type.FullName), or null where the build has none
        public Data DataOf(string fullName)
        {
            foreach (var one in data)
            {
                if (one != null && one.@class == fullName) return one;
            }
            return null;
        }

        internal const string Tiles = "UnityEngine.Tilemaps.TileBase";

        // The rows an asset of the class `type` is among: its class's, or those of the class at the root of the ones it extends,
        // which has all of theirs. A tile's, whatever its class, are all the tiles
        internal Data DataOf(Type type)
        {
            for (var at = type; at != null; at = at.BaseType)
            {
                if (at.FullName == Tiles) return DataOf(Tiles);
            }
            for (var at = type; at != null && at != typeof(ScriptableObject); at = at.BaseType)
            {
                if (DataOf(at.FullName) is { } its) return its;
            }
            return null;
        }

        // The GameObject at `path` under `root` (a prefab's root or instance), or null. A path is names from the root,
        // "/" between them and "#1" after a second of one name among siblings; a name's own '/', '#' and '\' have a
        // '\' before them.
        public static Transform Find(Transform root, string path)
        {
            if (root == null) return null;
            if (string.IsNullOrEmpty(path)) return root;
            var at = root;
            foreach (var part in Parts(path))
            {
                at = Child(at, part);
                if (at == null) return null;
            }
            return at;
        }

        // ...in a scene: its first name is one of the scene's roots.
        public static Transform FindInScene(UnityEngine.SceneManagement.Scene scene, string path)
        {
            if (!scene.IsValid() || !scene.isLoaded || string.IsNullOrEmpty(path)) return null;
            var parts = Parts(path);
            Split(parts[0], out var name, out var nth);
            foreach (var root in scene.GetRootGameObjects())
            {
                if (root.name != name || nth-- > 0) continue;
                var at = root.transform;
                for (var i = 1; i < parts.Count && at != null; i++) at = Child(at, parts[i]);
                return at;
            }
            return null;
        }

        // The path FindInScene finds `at` by, of an object of the scene whose roots are `roots` (as
        // Scene.GetRootGameObjects gives them): what the map's nodes of that scene are compared with, to ask whether an
        // object is one of them without finding each node.
        internal static string PathInScene(Transform at, List<GameObject> roots)
        {
            var parts = new List<string>();
            for (var t = at; t != null; t = t.parent)
            {
                var name = t.name;
                var nth = 0; // Which of its name it is among its siblings, as Child and FindInScene count them
                if (t.parent != null)
                {
                    for (int i = 0, index = t.GetSiblingIndex(); i < index; i++)
                    {
                        if (t.parent.GetChild(i).name == name) nth++;
                    }
                }
                else
                {
                    foreach (var root in roots)
                    {
                        if (root.transform == t) break;
                        if (root.name == name) nth++;
                    }
                }
                parts.Add(Part(name, nth));
            }
            parts.Reverse();
            return string.Join("/", parts);
        }

        // Every GameObject under `top` (a prefab's instance; null: the scene whose roots are `roots`), by the path Find
        // or FindInScene finds it by
        internal static Dictionary<string, Transform> Paths(Transform top, List<GameObject> roots)
        {
            var found = new Dictionary<string, Transform>(StringComparer.Ordinal);
            var level = new List<Transform>();
            if (top != null)
            {
                found[""] = top;
                for (var i = 0; i < top.childCount; i++) level.Add(top.GetChild(i));
            }
            else
            {
                foreach (var root in roots) level.Add(root.transform);
            }
            var left = new Stack<(string path, List<Transform> children)>();
            left.Push(("", level));
            var named = new Dictionary<string, int>(StringComparer.Ordinal); // How many of a name came among these siblings
            while (left.Count > 0)
            {
                var (path, children) = left.Pop();
                named.Clear();
                foreach (var child in children)
                {
                    var name = child.name;
                    named.TryGetValue(name, out var nth);
                    named[name] = nth + 1;
                    var at = path.Length > 0 ? path + "/" + Part(name, nth) : Part(name, nth);
                    found[at] = child;
                    if (child.childCount == 0) continue;
                    var under = new List<Transform>(child.childCount);
                    for (var i = 0; i < child.childCount; i++) under.Add(child.GetChild(i));
                    left.Push((at, under));
                }
            }
            return found;
        }

        // A name as a path has it: escaped, and which of its name among its siblings it is, from the second on
        static string Part(string name, int nth)
        {
            var part = new System.Text.StringBuilder(name.Length + 4);
            foreach (var c in name)
            {
                if (c == '/' || c == '#' || c == '\\') part.Append('\\');
                part.Append(c);
            }
            if (nth > 0) part.Append('#').Append(nth);
            return part.ToString();
        }

        // A path without its last part: "" for one of one part. A '/' is a name's own where an odd number of '\'
        // comes before it.
        internal static string Outer(string path)
        {
            for (var i = path.Length - 1; i > 0; i--)
            {
                if (path[i] != '/') continue;
                var escapes = 0;
                while (escapes < i && path[i - 1 - escapes] == '\\') escapes++;
                if (escapes % 2 == 0) return path.Substring(0, i);
            }
            return "";
        }

        internal static Transform Child(Transform parent, string part)
        {
            Split(part, out var name, out var nth);
            for (var i = 0; i < parent.childCount; i++)
            {
                var child = parent.GetChild(i);
                if (child.name == name && nth-- == 0) return child;
            }
            return null;
        }

        // A path's parts, split at each '/' that has no '\' before it, escapes kept.
        internal static List<string> Parts(string path)
        {
            var parts = new List<string>();
            var start = 0;
            for (var i = 0; i < path.Length; i++)
            {
                if (path[i] == '\\') i++;
                else if (path[i] == '/')
                {
                    parts.Add(path.Substring(start, i - start));
                    start = i + 1;
                }
            }
            parts.Add(path.Substring(start));
            return parts;
        }

        // A part's name, unescaped, and which of its name among its siblings it is: the number after its last '#'
        // that has no '\' before it, or 0.
        internal static void Split(string part, out string name, out int nth)
        {
            nth = 0;
            var hash = -1;
            for (var i = 0; i < part.Length; i++)
            {
                if (part[i] == '\\') i++;
                else if (part[i] == '#') hash = i;
            }
            var named = part;
            if (hash > 0 && int.TryParse(part.Substring(hash + 1), out var n))
            {
                nth = n;
                named = part.Substring(0, hash);
            }
            var plain = new System.Text.StringBuilder(named.Length);
            for (var i = 0; i < named.Length; i++)
            {
                if (named[i] == '\\' && i + 1 < named.Length) i++;
                plain.Append(named[i]);
            }
            name = plain.ToString();
        }
    }
}
