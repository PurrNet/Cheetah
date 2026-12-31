using System.Collections.Generic;
using UnityEngine;
using UnityEngine.SceneManagement;

namespace PurrNet.Cheetah.Unity
{
    // A scene's own object, or a part of a prefab, that the match puts under another parent (simulated code's
    // `transform.SetParent`): its GameObject goes under that parent's in Unity too, so Unity's hierarchy, what is asked
    // through it (GetComponentInParent, a parent's SetActive) and what an object drawn as a child depends on are the
    // match's. As its file has it, an object stays where it is in Unity, under GameObjects that are no entities, or are
    // for their place alone (PurrRunner.Plain.cs), too;
    // so only one whose parent entity is another than its file's is moved, and it is put back, under the GameObject
    // its file has it under and at its place among that one's children, as the match puts it back or lets it go. One
    // under such GameObjects alone is under its scene's own entity in the match: taken out from there it is under none.
    public sealed unsafe partial class PurrRunner
    {
        // The objects under another parent than their files'
        readonly List<PurrEntity> strays = new List<PurrEntity>();
        // The instances of prefabs whose entities are gone while a part of theirs is under another object: handed to
        // the spawner or the pool as their last part is back, so neither gives out an instance with a part missing
        readonly List<PurrEntity> partless = new List<PurrEntity>();
        // A scene's objects, and a prefab's instance's, by the paths the map has them by, read before the first of them
        // is moved: a path is names and places among siblings, which moving one changes for others
        readonly Dictionary<Scene, Dictionary<string, Transform>> homesOf = new Dictionary<Scene, Dictionary<string, Transform>>();
        readonly Dictionary<Transform, Dictionary<string, Transform>> homesIn = new Dictionary<Transform, Dictionary<string, Transform>>();

        // The objects of each scene a match has shown its entities through, by those paths: the next match in that scene
        // shows its own through the same ones, whatever a script renamed them to, or moved them under or out to, since
        internal readonly Dictionary<Scene, Dictionary<string, Transform>> showedIn = new Dictionary<Scene, Dictionary<string, Transform>>();

        Transform FoundInScene(Scene scene, string path)
        {
            if (showedIn.TryGetValue(scene, out var showed) && showed.TryGetValue(path, out var had) && had != null) return had;
            Transform found;
            if (homesOf.Count > 0 && homesOf.TryGetValue(scene, out var homes)) homes.TryGetValue(path, out found);
            else found = PurrUnityMap.FindInScene(scene, path);
            // (Known by another path: the next of its name, once one before it was destroyed or renamed)
            return found != null && found.TryGetComponent<PurrEntity>(out var view) && view.Path != null && view.Path != path && view.FromScene == scene ? null : found;
        }

        void ShowedIn(Scene scene, string path, Transform found)
        {
            if (!showedIn.TryGetValue(scene, out var showed)) showedIn[scene] = showed = new Dictionary<string, Transform>(System.StringComparer.Ordinal);
            showed[path] = found;
        }

        // Whether every object of a scene that a match showed something through is still there. One that a script
        // destroyed leaves a hole for the next match, as Unity can't make a scene's object again
        bool Whole(Scene scene)
        {
            if (!showedIn.TryGetValue(scene, out var showed)) return true;
            foreach (var one in showed.Values)
            {
                if (one == null) return false;
            }
            return true;
        }

        // A scene that no match takes again: its objects that a script moved out of it (DontDestroyOnLoad) and that wait
        // for the next match, hidden, go with it. One a match still shows is let go as its entity goes (Release)
        void OutsideGo(Scene scene)
        {
            if (!showedIn.TryGetValue(scene, out var showed)) return;
            foreach (var one in showed.Values)
            {
                if (one == null || one.gameObject.scene == scene) continue;
                if (one.TryGetComponent<PurrEntity>(out var view) && ReferenceEquals(view.runner, null)) Destroy(one.gameObject);
            }
        }

        Transform FoundIn(Transform instance, string path)
        {
            if (homesIn.Count > 0 && homesIn.TryGetValue(instance, out var homes)) return homes.TryGetValue(path, out var found) ? found : null;
            return PurrUnityMap.Find(instance, path);
        }

        // Puts an authored object under its parent entity's object where that is another than its file's, and back where
        // its file has it where it is that one again. `over`: the parent's row in the packet; `parent`: the object
        // that shows it, or null. Asked only as an object is first placed, or comes under another than the last.
        // `above`: the node its file has it under, where that isn't the nearest above it (ReparentThrough).
        void Reparent(PurrEntity view, Transform moved, uint over, PurrEntity parent, bool placed, int above = -1)
        {
            var asset = SourceIn(view);
            if (above < 0) above = asset != null ? asset.Above(view.SourceNode) : -1;
            if (above < 0) return;
            var under = parent != null ? parent.transform : null;
            var overIs = over < (uint)packet.EntityCount;
            // Under an entity nothing shows (one whose GameObject was destroyed): left where it is. A scene's own
            // entity is no GameObject: what is right under it is at the top of its scene.
            if (parent == null && overIs && !view.Strayed && !IsScene((int)over)) return;
            bool home;
            if (parent == null)
            {
                // ...of its own: at the top of another the match moved it to (Scene.Move), it isn't home. Where a script
                // put it (DontDestroyOnLoad) while the match has it in its own scene, it is
                // One the match has under nothing at all was taken out: from under what its file has it under, if that is
                // a GameObject that is no entity
                home = asset.scene && above == 0
                    && (!overIs ? (view.Strayed ? view.HomeTop : moved.parent == null) : !sceneOf.TryGetValue(new SceneRoot(packet.Entity((int)over)), out var top)
                        || (view.Strayed ? top == view.HomeScene : top == view.FromScene || top == moved.gameObject.scene));
            }
            else
            {
                SourceIn(parent);
                // (The same node of another instance of its prefab, or of its scene, is another parent)
                var at = view.Strayed ? view.HomeParent : moved;
                home = parent.SourceAsset == view.SourceAsset && parent.SourceNode == above && at != null && at.IsChildOf(under);
            }
            if (home && (!view.Strayed || ComeHome(view, false))) return;
            if (under != null && under.IsChildOf(moved)) return; // (Unity has no such place for it)
            if (!view.Strayed) Stray(view, moved);
            if (moved.parent != under) moved.SetParent(under, !placed);
            if (under == null)
            {
                // At the top of the scene the match has it in, or its own: not of the last parent's, which may go
                // (A part of an instance that is yet to wake comes out of the pool's root into the scene that's active, as
                // the instance does)
                var scene = view.Waking && !view.KeptAcross ? SceneManager.GetActiveScene() : view.HomeScene;
                if (overIs && sceneOf.TryGetValue(new SceneRoot(packet.Entity((int)over)), out var its)) scene = its;
                if (scene.IsValid() && scene.isLoaded && moved.gameObject.scene != scene) SceneManager.MoveGameObjectToScene(moved.gameObject, scene);
                return;
            }
            // The objects above it move its colliders now, which the physics mirror follows (PhysicsMoved)
            if (!view.Collides && !view.Collides2D) return;
            for (var t = under; t != null; t = t.parent)
            {
                if (!t.TryGetComponent<PurrEntity>(out var one) || !ReferenceEquals(one.runner, this)) continue;
                one.Collides |= view.Collides;
                one.Collides2D |= view.Collides2D;
                if (one.JobAt >= 0) RecheckJobViews = true;
            }
        }

        // Whether the game moves or keeps objects across scenes (SceneManager.MoveGameObjectToScene and DontDestroyOnLoad in
        // simulated code): its scenes have UnityEngine.SceneContainer then, and in any other game nothing here is asked
        bool movesScenes;

        // An object at the top of a scene, `over` the scene's row in the packet, is under no GameObject in either of two
        // scenes: moved from one to the other, it is placed again, which moves its GameObject there. While Unity still
        // loads the scene it waits, where it is.
        void AtTop(PurrEntity view, uint over)
        {
            if (over >= (uint)packet.EntityCount) return;
            var root = packet.Entity((int)over);
            if (view.PlacedIn == root.Key || !sceneOf.ContainsKey(new SceneRoot(root))) return;
            view.PlacedIn = root.Key;
            view.Placed = false;
        }

        // A prefab's instance the match put at the top of a scene: in that one
        void ToItsScene(Transform moved, uint over)
        {
            if (over >= (uint)packet.EntityCount || !sceneOf.TryGetValue(new SceneRoot(packet.Entity((int)over)), out var its)) return;
            if (its.IsValid() && its.isLoaded && moved.gameObject.scene != its) SceneManager.MoveGameObjectToScene(moved.gameObject, its);
        }

        bool IsScene(int row)
        {
            return SourceOf(row, out var asset, out var node) && node == 0 && map.Of(asset) is PurrUnityMap.Asset of && of.scene;
        }

        // Keeps where an object's file has it, before it is first moved from there
        void Stray(PurrEntity view, Transform moved)
        {
            // Its prefab's instance, or its scene: what is above it is where its file has it, up to one that strayed
            Transform instance = null;
            var scene = moved.gameObject.scene;
            for (var t = moved.parent; t != null; t = t.parent)
            {
                if (!t.TryGetComponent<PurrEntity>(out var one)) continue;
                if (one.Strayed)
                {
                    instance = one.HomeInstance;
                    scene = one.HomeScene;
                    break;
                }
                if (one.MadeFrom == null) continue;
                instance = t;
                break;
            }
            if (instance != null)
            {
                if (!homesIn.ContainsKey(instance)) homesIn[instance] = PurrUnityMap.Paths(instance, null);
            }
            else if (!homesOf.ContainsKey(scene))
            {
                var roots = new List<GameObject>();
                if (scene.IsValid() && scene.isLoaded) scene.GetRootGameObjects(roots);
                homesOf[scene] = PurrUnityMap.Paths(null, roots);
            }
            strays.RemoveAll(one => one == null); // (What a script destroyed meanwhile)
            Leave(view, moved);
            view.Strayed = true;
            view.HomeParent = moved.parent;
            view.HomeTop = moved.parent == null;
            view.HomePlace = moved.GetSiblingIndex();
            view.HomeInstance = instance;
            view.HomeScene = scene;
            strays.Add(view);
        }

        // Puts an object back where its file has it in Unity's hierarchy, if it isn't: at its file's place there, or
        // where it is now in the world (`stays`). False where that place is gone: its scene unloaded, or the object it
        // was under destroyed.
        bool ComeHome(PurrEntity view, bool stays)
        {
            if (!view.Strayed) return true;
            var parent = view.HomeParent;
            if (view.HomeTop ? !view.HomeScene.IsValid() || !view.HomeScene.isLoaded : parent == null) return false;
            var moved = view.transform;
            moved.SetParent(parent, stays);
            if (view.HomeTop && moved.gameObject.scene != view.HomeScene) SceneManager.MoveGameObjectToScene(moved.gameObject, view.HomeScene);
            moved.SetSiblingIndex(view.HomePlace);
            if (!stays)
            {
                moved.SetLocalPositionAndRotation(view.HomeAt, view.HomeTurn);
                moved.localScale = view.HomeSize;
            }
            view.Strayed = false;
            view.HomeParent = view.HomeInstance = null;
            strays.Remove(view);
            return true;
        }

        // Whether a part of the instance `view` is the root of is under another object. Its entity is gone, and it is
        // hidden until that part is back, where it would be used again; one that is destroyed is let go as ever.
        bool PartsAway(PurrEntity view)
        {
            if (strays.Count == 0 || view.MadeFrom == null || (spawner == null && !pool) || !Away(view.transform)) return false;
            view.gameObject.SetActive(false);
            partless.Add(view);
            ViewUnbound?.Invoke(view); // (It shows none from here; LetGo tells it again, which changes nothing)
            return true;
        }

        bool Away(Transform instance)
        {
            foreach (var stray in strays)
            {
                if (stray != null && ReferenceEquals(stray.HomeInstance, instance)) return true;
            }
            return false;
        }

        // A part of `instance` was let go: the instance is too, where its entity went before and this was its last part
        void PartCame(Transform instance)
        {
            for (var i = partless.Count - 1; i >= 0; i--)
            {
                var view = partless[i];
                if (view != null && (view.transform != instance || Away(instance))) continue;
                partless.RemoveAt(i);
                if (view != null) LetGo(view);
            }
        }

        // The runner ends: what stays (a scene's objects, a spawner's instances) is whole again, each object where the
        // match last had it. Nothing is put back in a scene that is going itself, as all of them are when Play ends.
        void AllHome()
        {
            for (var i = strays.Count - 1; i >= 0; i--)
            {
                var view = strays[i];
                if (view == null || !view.gameObject.scene.isLoaded) continue;
                if (!(view.HomeParent != null ? view.HomeParent.gameObject.scene : view.HomeScene).isLoaded) continue;
                if (!ComeHome(view, true)) Destroy(view.gameObject);
            }
            strays.Clear();
            foreach (var view in partless)
            {
                if (view == null) continue;
                if (spawner != null) Ends(() => LetGo(view));
                else Destroy(view.gameObject);
            }
            partless.Clear();
            foreach (var scene in showedIn.Keys) OutsideGo(scene);
            showedIn.Clear();
            noneOutside.Clear();
            homesOf.Clear();
            homesIn.Clear();
        }
    }
}
