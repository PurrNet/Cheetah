using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Shelves scene was made: through Unity's own API, as FollowsSetup.cs makes the Follows scene, so every byte of
    // it and of its .meta file is Unity's. The Rack, the Shelf and the Cart have no script, and each has one thing in it
    // that the match knows nothing of. Run again when Jar.cs, Caliper.cs or Lifter.cs changes what it holds, in a batch
    // editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Yard.Editor.ShelvesSetup.Make
    // The scene is not in Build Settings: its test opens it by its path (ShelvesTests.cs).
    public static class ShelvesSetup
    {
        const string ScenePath = "Assets/Scenes/Shelves.unity";

        static Transform Put(string name, Transform under, Vector3 at)
        {
            var made = new GameObject(name).transform;
            made.SetParent(under, false);
            made.localPosition = at;
            return made;
        }

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var rack = Put("Rack", null, new Vector3(10, 0, 0));
            rack.localRotation = Quaternion.Euler(0, 90, 0);
            rack.localScale = new Vector3(2, 2, 2);
            var shelf = Put("Shelf", rack, new Vector3(0, 1, 0));
            var jar = Put("Jar", shelf, new Vector3(1, 0, 0)).gameObject.AddComponent<Jar>();
            jar.speed = 0.01f;
            Put("Still", shelf, new Vector3(0, 0, 1)).gameObject.AddComponent<Jar>();
            Put("Label", shelf, Vector3.zero);
            Put("Caliper", null, Vector3.zero).gameObject.AddComponent<Caliper>().jar = jar;

            var cart = Put("Cart", null, new Vector3(0, 0, 20));
            Put("Lifter", cart, new Vector3(0, 2, 0)).gameObject.AddComponent<Lifter>().cart = cart;
            Put("Sign", cart, new Vector3(1, 0, 0));

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
