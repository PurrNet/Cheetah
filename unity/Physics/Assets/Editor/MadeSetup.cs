using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using PurrHingeJoint = PurrNet.Cheetah.PurrHingeJoint;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.Editor
{
    // How the Made scene, and the disc and the doll its Rink spawns, were made, through Unity's own API. One more doll is placed
    // in the scene. Setup.Make makes them, so `run.mjs --setup` does: copy Assets/Scenes/Made.unity, Disc.prefab and Doll.prefab
    // of Assets/Prefabs, and their .meta files back. Not in Build Settings: its tests open it by its path
    // (Assets/Tests/Play/MadeTests.cs).
    public static class MadeSetup
    {
        const string DiscPath = "Assets/Prefabs/Disc.prefab";
        const string DollPath = "Assets/Prefabs/Doll.prefab";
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
            // A doll: a root that stays where it is, and a limb a meter right of it on a hinge about z to the root's body
            var doll = new GameObject("Doll");
            var root = doll.AddComponent<PurrRigidbody>();
            root.isKinematic = true;
            var limb = new GameObject("Limb");
            limb.transform.SetParent(doll.transform, false);
            limb.transform.localPosition = new Vector3(1, 0, 0);
            limb.AddComponent<SphereCollider>().radius = 0.25f;
            var hinge = limb.AddComponent<PurrHingeJoint>();
            hinge.anchor = new Vector3(-1, 0, 0);
            hinge.axis = new Vector3(0, 0, 1);
            hinge.connectedBody = root;
            limb.AddComponent<Limb>();
            var dollPrefab = PrefabUtility.SaveAsPrefabAsset(doll, DollPath);
            Object.DestroyImmediate(doll);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var rink = new GameObject("Rink").AddComponent<Rink>();
            rink.puckPrefab = prefab.GetComponent<Disc>();
            rink.bodyPrefab = prefab.GetComponent<PurrRigidbody>();
            rink.dollPrefab = dollPrefab;
            var placed = (GameObject)PrefabUtility.InstantiatePrefab(dollPrefab);
            placed.name = "PlacedDoll";
            placed.transform.localPosition = new Vector3(0, 5, 50);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
