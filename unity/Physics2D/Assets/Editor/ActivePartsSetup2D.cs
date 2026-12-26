using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // The ActiveParts2D scene: a floor whose top is at y = 0; a StowCart 2 up, a kinematic body with a box a meter
    // across, its child StowLid 3 along with another and its child StowShelf 6 along with none, whose child StowPin has
    // one; a crate half a meter across resting on each, StowCrate0 to 2; and the Stower2D, which turns the lid and the shelf
    // by the fields the Inspector fills. Setup.Make makes it: `run.mjs --setup`, then copy
    // Assets/Scenes/ActiveParts2D.unity and its .meta back. Not in Build Settings: its test opens it by its path.
    public static class ActivePartsSetup2D
    {
        const string ScenePath = "Assets/Scenes/ActiveParts2D.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            GameObject Made(string name, Transform parent, Vector3 at)
            {
                var item = new GameObject(name);
                if (parent != null) item.transform.SetParent(parent, false);
                item.transform.localPosition = at;
                return item;
            }

            Made("StowFloor", null, new Vector3(0, -0.5f, 0)).AddComponent<BoxCollider2D>().size = new Vector2(30, 1);
            var cart = Made("StowCart", null, new Vector3(0, 2, 0));
            cart.AddComponent<BoxCollider2D>();
            cart.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Kinematic;
            var lid = Made("StowLid", cart.transform, new Vector3(3, 0, 0));
            lid.AddComponent<BoxCollider2D>();
            var shelf = Made("StowShelf", cart.transform, new Vector3(6, 0, 0));
            Made("StowPin", shelf.transform, Vector3.zero).AddComponent<BoxCollider2D>();
            for (var i = 0; i < 3; i++)
            {
                var crate = Made("StowCrate" + i, null, new Vector3(3 * i, 2.75f, 0));
                crate.AddComponent<BoxCollider2D>().size = new Vector2(0.5f, 0.5f);
                crate.AddComponent<Rigidbody2D>();
            }
            var stower = Made("Stower", null, Vector3.zero).AddComponent<Stower2D>();
            (stower.lid, stower.shelf) = (lid, shelf);
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
