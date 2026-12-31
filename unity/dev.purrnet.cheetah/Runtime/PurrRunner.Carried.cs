using System;
using System.Collections.Generic;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Unity
{
    // A scene's object the match kept or moved out of its scene, on a machine that hasn't the scene: one that joined, or
    // took a checkpoint, after the scene went. Its GameObject is made from a copy of the scene's (PurrCarried).
    public sealed unsafe partial class PurrRunner
    {
        // By the asset and node in the map: the copies found or taken so far, and what has none, said once
        readonly Dictionary<(int asset, int node), GameObject> carriedCopies = new Dictionary<(int asset, int node), GameObject>();
        readonly HashSet<(int asset, int node)> carriedSaid = new HashSet<(int asset, int node)>();

        void ForgetCarried()
        {
            carriedCopies.Clear();
            carriedSaid.Clear();
        }

        // Whether the entity `row`, of a scene's file, is in the match without that scene's own entity above it
        bool LeftItsScene(int row, int asset)
        {
            for (var at = row; (uint)at < (uint)packet.EntityCount;)
            {
                if (SourceOf(at, out var of, out var node) && of == asset && node == 0) return false;
                var entity = packet.Entity(at);
                if (!entity.hasParent) break;
                at = (int)entity.parent;
            }
            return true;
        }

        // The row of the match's entity of `node` of a scene's file, `left` it or in it: -1 for none
        int RowOfNode(int asset, int node, bool left)
        {
            for (var i = 0; i < packet.EntityCount; i++)
            {
                if (SourceOf(i, out var of, out var its) && of == asset && its == node && !packet.Entity(i).local && LeftItsScene(i, asset) == left) return i;
            }
            return -1;
        }

        // Whether `found`, of a scene loaded here, is another entity's than one that left it: the scene loaded again brings
        // its own copy of an object kept from the last time
        bool TakenByAnother(Transform found, PurrEntityRow entity, int asset, int node) =>
            found.TryGetComponent<PurrEntity>(out var view) && ReferenceEquals(view.runner, this) && view.entity.Key != entity.Key
            || RowOfNode(asset, node, false) >= 0;

        bool SceneHere(string path)
        {
            foreach (var scene in sceneOf.Values)
            {
                if (scene.path == path) return true;
            }
            return false;
        }

        // The GameObject for an entity that left its scene, `node` of the file `a`: the one in the object it came along
        // under, or one `made` from its copy. Null while it is to come, and where there is no copy, which is said
        Transform Carried(PurrEntityRow entity, int asset, PurrUnityMap.Asset a, int node, out bool made)
        {
            made = false;
            if (carriedSaid.Contains((asset, node))) return null;
            // The match has the scene again: it's still loading here, and may bring the object. And what an Awake finds is
            // the match's scene, as for a prefab's
            if (sceneRoots.ContainsValue(asset) && !SceneHere(a.path) || FirstSceneComing()) return null;
            var path = a.nodes[node];
            // The nearest it is under in its file that left the scene too. What is above that may have stayed behind, and a
            // plain GameObject with no view has nothing to look in
            for (var up = a.Above(node); up > 0; up = a.Above(up))
            {
                var row = ShownByNone(map, asset, up) ? -1 : RowOfNode(asset, up, true);
                if (row < 0) continue;
                var over = ViewOf(row);
                if (over == null) return null; // It comes with that one
                var there = PurrUnityMap.Find(over.transform, path.Substring(a.nodes[up].Length + 1));
                if (there != null && !Another(there, path)) return there;
                break;
            }
            // Its own copy, or the one of what it is under that has one
            var copied = node;
            while (copied > 0 && Array.IndexOf(a.carried, copied) < 0) copied = a.Above(copied);
            var copy = copied > 0 ? CopyOf(asset, a, copied) : null;
            var from = copy == null ? null : copied == node ? copy.transform : PurrUnityMap.Find(copy.transform, path.Substring(a.nodes[copied].Length + 1));
            if (from == null)
            {
                carriedSaid.Add((asset, node));
                if (!SceneHere(a.path)) // (One destroyed in a scene that is here is SayLost's to say)
                {
                    Debug.LogError($"Purr: the match still has \"{path}\" of {a.path}, but this machine joined after that scene was unloaded, so nothing shows it here. " +
                        "Make it a prefab and Instantiate it in simulated code, so every machine can make it.", this);
                }
                return null;
            }
            made = true;
            var one = Asleep(from.gameObject);
            if (from != copy.transform) PurrCarried.PlaceAs(one.transform, from, copy.transform.parent);
            HideGone(one.transform, asset, a, node);
            one.transform.SetParent(null, false);
            // Where the match has it at the top: in a scene it was moved to, or in none
            if (entity.hasParent && IsScene((int)entity.parent) && sceneOf.TryGetValue(new SceneRoot(packet.Entity((int)entity.parent)), out var scene)
                && scene.IsValid() && scene.isLoaded) SceneManager.MoveGameObjectToScene(one, scene);
            else DontDestroyOnLoad(one);
            return one.transform;
        }

        // What is under a copy just made and is an entity the match has no more, off: as a scene's is (SettleShown)
        void HideGone(Transform made, int asset, PurrUnityMap.Asset a, int node)
        {
            HashSet<int> here = null;
            var under = a.nodes[node] + "/";
            for (var i = 1; i < a.nodes.Length; i++)
            {
                if (!a.nodes[i].StartsWith(under, StringComparison.Ordinal)) continue;
                if (here == null)
                {
                    here = new HashSet<int>();
                    for (var row = 0; row < packet.EntityCount; row++)
                    {
                        if (SourceOf(row, out var of, out var its) && of == asset && LeftItsScene(row, asset)) here.Add(its);
                    }
                }
                if (here.Contains(i)) continue;
                var gone = PurrUnityMap.Find(made, a.nodes[i].Substring(under.Length));
                if (gone != null) HideNode(a, i, gone.gameObject);
            }
        }

        // The copy of `node`, one of those the map says can leave the scene `a`: the player's build's, or in the editor,
        // one taken from the scene's file now
        GameObject CopyOf(int asset, PurrUnityMap.Asset a, int node)
        {
            if (carriedCopies.TryGetValue((asset, node), out var copy) && copy != null) return copy;
            copy = PurrBuilt.CarriedOf(PurrCarried.Key(a.guid, a.nodes[node]));
#if UNITY_EDITOR
            if (copy == null) PurrCarried.Copy(a.path, new[] { a.nodes[node] }, PoolRoot(), (_, one) => copy = one);
#endif
            return carriedCopies[(asset, node)] = copy;
        }
    }
}
