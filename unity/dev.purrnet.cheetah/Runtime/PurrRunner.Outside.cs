using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Unity
{
    // Objects that aren't where their file has them as this machine first looks for them. A manager's `Awake`, which Unity
    // runs before a match looks at the scene, takes its object out from under its parent and out of its scene
    // (`transform.SetParent(null)`, then `DontDestroyOnLoad(gameObject)`), so the path the map has it by leads nowhere: it
    // is among Unity's DontDestroyOnLoad objects, by its name. And a part of a prefab that the match took out from under
    // its instance has no instance above it to be found in.
    public sealed unsafe partial class PurrRunner
    {
        // How an object's simulated classes go with the entity `row` of the packet (PurrIdentities): 1 where the entity has
        // one of them, 0 for an object with none, -1 where it has none of those the object has. With no row, 1 for any class
        internal static Func<PurrRunner, Transform, int, int> ClassesFit;

        static Scene keptScene; // Unity's DontDestroyOnLoad, which only an object in it gives
        readonly List<GameObject> keptRoots = new List<GameObject>(), keptNow = new List<GameObject>(), sceneTops = new List<GameObject>();
        int keptAt = -1; // The frame `keptRoots` was asked in
        // The entities none was found for, with the scene each was looked for from. One whose scene isn't open here is
        // asked for in every frame, so none of them is looked for again until what is kept has changed
        readonly Dictionary<PurrEntityId, Scene> noneOutside = new Dictionary<PurrEntityId, Scene>();

        List<GameObject> KeptRoots()
        {
            if (keptAt == Time.frameCount || !Application.isPlaying) return keptRoots; // (Nothing is kept outside of Play)
            keptAt = Time.frameCount;
            if (!keptScene.IsValid())
            {
                var probe = new GameObject("Purr");
                DontDestroyOnLoad(probe);
                keptScene = probe.scene;
                DestroyImmediate(probe);
            }
            keptScene.GetRootGameObjects(keptNow);
            var same = keptNow.Count == keptRoots.Count;
            for (var i = 0; same && i < keptNow.Count; i++) same = ReferenceEquals(keptNow[i], keptRoots[i]);
            if (same) return keptRoots;
            keptRoots.Clear();
            keptRoots.AddRange(keptNow);
            noneOutside.Clear();
            return keptRoots;
        }

        // The object the scene `from` had at `path`, where a script took it, or what it is under, out from there before the
        // match looked: at the top of that scene, or kept. A machine that hasn't the scene (`from` is none) can have one its
        // own copy of it left. `row`: its entity's, or -1 to ask for any that shows none. Null for none
        Transform Outside(Scene from, string path, int row)
        {
            KeptRoots();
            if (row >= 0 && noneOutside.TryGetValue(packet.Entity(row).Key, out var since) && since == from) return null;
            var here = from.IsValid() && from.isLoaded;
            sceneTops.Clear();
            if (here) from.GetRootGameObjects(sceneTops);
            var parts = PurrUnityMap.Parts(path);
            for (var i = parts.Count - 1; i >= 0; i--)
            {
                // (The path from the scene's own top is the one that led nowhere)
                var found = Under(keptRoots, parts, i) ?? (i > 0 ? Under(sceneTops, parts, i) : null);
                if (found != null) return found;
            }
            if (row >= 0) noneOutside[packet.Entity(row).Key] = from;
            return null;

            Transform Under(List<GameObject> roots, List<string> parts, int first)
            {
                PurrUnityMap.Split(parts[first], out var name, out _); // (Its place among its siblings was the one it left)
                foreach (var root in roots)
                {
                    if (root == null || root.name != name) continue;
                    var at = root.transform;
                    for (var i = first + 1; i < parts.Count && at != null; i++) at = PurrUnityMap.Child(at, parts[i]);
                    if (at == null || !Free(at)) continue;
                    var fit = ClassesFit != null ? ClassesFit(this, at, row) : 0;
                    // One with no simulated class has its name alone to go by: that of a whole object of this scene's top
                    if (fit > 0 || fit == 0 && row >= 0 && here && first == 0) return at;
                }
                return null;
            }

            // No entity's, nor another object's of a scene
            bool Free(Transform at) => !at.TryGetComponent<PurrEntity>(out var view)
                || ReferenceEquals(view.runner, null) && view.MadeFrom == null && (view.Path == null || view.Path == path && (!here || view.FromScene == from));
        }

        // The rows of this frame's prefab roots by their assets, and the parts that are under theirs
        readonly Dictionary<int, List<int>> instancesOf = new Dictionary<int, List<int>>();
        readonly HashSet<(int row, int node)> partsIn = new HashSet<(int row, int node)>();
        int instancesAt = -1; // The frame they were listed in

        void ListInstances()
        {
            if (instancesAt == frames) return;
            instancesAt = frames;
            foreach (var rows in instancesOf.Values) rows.Clear();
            partsIn.Clear();
            for (var row = 0; row < packet.EntityCount; row++)
            {
                if (!SourceOf(row, out var asset, out var node) || map.Of(asset) is not { scene: false }) continue;
                if (node != 0)
                {
                    var over = RootOver(row, asset);
                    if (over >= 0) partsIn.Add((over, node));
                    continue;
                }
                if (!instancesOf.TryGetValue(asset, out var rows)) instancesOf[asset] = rows = new List<int>();
                rows.Add(row);
            }
        }

        // The row of the entity above `row` that is the root of `asset`, its prefab or its scene: -1 for none
        int RootOver(int row, int asset)
        {
            for (var at = packet.Entity(row); at.hasParent && at.parent < (uint)packet.EntityCount;)
            {
                var up = (int)at.parent;
                if (SourceOf(up, out var its, out var node) && its == asset && node == 0) return up;
                at = packet.Entity(up);
            }
            return -1;
        }

        // The GameObject for a prefab's part whose entity is under no instance of it: in the part it is under, or an
        // instance's that shows none, or one `made` from the prefab, where the instance is gone. `asleep`: the instance is
        // yet to wake. Null while it is to come
        Transform Loose(PurrEntityRow entity, int row, int asset, PurrUnityMap.Asset a, int node, out bool made, out bool asleep)
        {
            made = asleep = false;
            var path = a.nodes[node];
            for (var at = entity; at.hasParent && at.parent < (uint)packet.EntityCount;)
            {
                var up = (int)at.parent;
                at = packet.Entity(up);
                if (!SourceOf(up, out var its, out var over) || its != asset || over == 0 || !path.StartsWith(a.nodes[over] + "/", StringComparison.Ordinal)) continue;
                if (ShownByNone(map, asset, over)) continue;
                var part = ViewOf(up);
                if (part == null) return null; // It comes with that one
                var there = PurrUnityMap.Find(part.transform, path.Substring(a.nodes[over].Length + 1));
                if (there != null && !Shows(there)) return there;
                break;
            }
            ListInstances();
            if (instancesOf.TryGetValue(asset, out var rows))
            {
                foreach (var up in rows)
                {
                    if (packet.Entity(up).local != entity.local || partsIn.Contains((up, node))) continue;
                    var instance = ViewOf(up);
                    var part = instance != null ? PartOf(instance, path) : null;
                    if (part == null || Shows(part)) continue;
                    asleep = instance.Waking;
                    return part;
                }
            }
            if (!entity.local && FirstSceneComing()) return null;
            var prefab = PrefabOf(a.guid);
            var from = prefab != null ? PurrUnityMap.Find(prefab.transform, path) : null;
            if (from == null) return null;
            made = true;
            var one = Asleep(from.gameObject);
            HideGone(one.transform, asset, a, node);
            one.transform.SetParent(null, false);
            SceneManager.MoveGameObjectToScene(one, SceneManager.GetActiveScene()); // As an instance of the prefab
            return one.transform;
        }

        static bool Shows(Transform at) => at.TryGetComponent<PurrEntity>(out var view) && !ReferenceEquals(view.runner, null);

        // A copy of `from` under the pool's root, where nothing of it wakes
        GameObject Asleep(GameObject from)
        {
            var one = Instantiate(from, PoolRoot());
            one.SetActive(false);
            one.name = from.name;
            return one;
        }

        // An object that plain C# kept (DontDestroyOnLoad of its own object, or of a plain one it is under) and whose entity
        // went with its scene, as the match was never told: said, as nothing in Unity says why it is gone
        void SayKeptAlone(PurrEntity view)
        {
            if (SourceIn(view) is not { scene: true } a) return;
            var top = view.transform.root;
            var by = top == view.transform ? "it" : $"\"{top.name}\", which it is under,";
            Debug.LogWarning($"Purr: \"{view.Path}\" went with {a.path}, though plain C# kept {by} across scene loads: the match doesn't hear of that. " +
                $"Keep it in its own class: `transform.SetParent(null); DontDestroyOnLoad(gameObject);` in its `Awake` or its `[On<Events.EarlySpawned>]` method.", this);
        }
    }
}
