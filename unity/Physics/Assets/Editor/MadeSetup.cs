using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.Editor
{
    // How the Made scene and the disc its Rink spawns were made, through Unity's own API. Setup.Make makes them, so
    // `run.mjs --setup` does: copy Assets/Scenes/Made.unity, Assets/Prefabs/Disc.prefab and their .meta files back. Not in Build
    // Settings: its test opens it by its path (Assets/Tests/Play/MadeTests.cs).
    public static class MadeSetup
    {
        const string DiscPath = "Assets/Prefabs/Disc.prefab";
        const string ScenePath = "Assets/Scenes/Made.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var disc = new GameObject("Disc");
            disc.AddComponent<SphereCollider>().radius = 0.25f;
            disc.AddComponent<PurrRigidbody>().mass = 2;
            disc.AddComponent<Disc>();
            var prefab = PrefabUtility.SaveAsPrefabAsset(disc, DiscPath);
            Object.DestroyImmediate(disc);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            new GameObject("Rink").AddComponent<Rink>().puckPrefab = prefab.GetComponent<Disc>();
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
