using System;
using System.Collections.Generic;
using UnityEngine;
using Object = UnityEngine.Object;

namespace PurrNet.Cheetah.Unity
{
    // The objects of a scene that the match can have without the scene: one its code keeps across scene loads
    // (DontDestroyOnLoad) or moves to another scene (SceneManager.MoveGameObjectToScene). A machine that joins after the
    // scene went never had them, so each is made there from a copy of the scene's. The bake's map says which they are
    // (PurrUnityMap.Asset.carried).
    //
    // A copy is taken from the scene opened as a preview, where nothing of the scene wakes or is drawn, and is as Unity
    // saves an object that leaves its scene: what it named of the rest of the scene is null. The editor's Play takes it
    // as it's first needed (PurrRunner.Carried.cs); a player can open no preview, so its build takes them all, into its
    // first scene beside PurrBuilt.
    static class PurrCarried
    {
        // What a player's build calls the copy of the object at `path` of the scene `guid`
        internal static string Key(string guid, string path) => guid + "/" + path;

        // Gives `one`, a copy of `from`, the place `from` has in the world, or among what is under `root`: the match has it
        // under nothing, and an entity with no Transform of the simulation's stays where Unity has it
        internal static void PlaceAs(Transform one, Transform from, Transform root)
        {
            var at = from.position;
            var turn = from.rotation;
            var size = from.lossyScale;
            if (root != null)
            {
                at = root.InverseTransformPoint(at);
                turn = Quaternion.Inverse(root.rotation) * turn;
                var over = root.lossyScale;
                size = new Vector3(Per(size.x, over.x), Per(size.y, over.y), Per(size.z, over.z));
            }
            one.SetLocalPositionAndRotation(at, turn);
            one.localScale = size;

            static float Per(float size, float over) => over != 0 ? size / over : size;
        }

#if UNITY_EDITOR
        /// <summary>
        /// Copies the objects at `paths` (the map's nodes) of the scene file `scene` under `under`, which is off, so no
        /// copy wakes. `made` is told each path and its copy; one the scene has no object at is left out.
        /// </summary>
        internal static void Copy(string scene, IEnumerable<string> paths, Transform under, Action<string, GameObject> made)
        {
            // Public from Unity 6 on
            var open = typeof(UnityEditor.SceneManagement.EditorSceneManager).GetMethod("OpenPreviewScene",
                System.Reflection.BindingFlags.Static | System.Reflection.BindingFlags.Public | System.Reflection.BindingFlags.NonPublic,
                null, new[] { typeof(string) }, null);
            if (open == null) return;
            var preview = (UnityEngine.SceneManagement.Scene)open.Invoke(null, new object[] { scene });
            if (!preview.IsValid()) return;
            try
            {
                foreach (var path in paths)
                {
                    var from = PurrUnityMap.FindInScene(preview, path);
                    if (from == null) continue;
                    var copy = Object.Instantiate(from.gameObject, under, false);
                    copy.name = from.name;
                    PlaceAs(copy.transform, from, null);
                    made(path, copy);
                }
            }
            finally
            {
                UnityEditor.SceneManagement.EditorSceneManager.ClosePreviewScene(preview);
            }
        }
#endif
    }
}
