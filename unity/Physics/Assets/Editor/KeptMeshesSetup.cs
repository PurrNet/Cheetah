using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the KeptMeshes scene and the KeptShelf prefab were made, through Unity's own API:
    // MeshColliders whose meshes are kept in the scene's or the prefab's own file, as ProBuilder keeps its, not in a
    // model or a mesh asset. Each mesh is made here, a copy of the points and triangles of one of Unity's primitives
    // (the Plane, the Cube), and saved with the scene or added to the prefab; nothing else holds it. The same layout
    // as the Physics scene's meshes of Unity's own (Setup.cs, MeshFloor): the simulation's at z = 0, its twin kept
    // Unity's by UnityOnlyPhysics at z = 15. On each: a floor of the Plane, 10 meters square with its top 10 meters up;
    // a ramp of the Cube on it, 6 meters long rising 15 degrees toward +z; a ball dropped onto the floor and one onto the
    // ramp's high end, which rolls down it; a crate whose collider is a Convex MeshCollider of the Cube on its
    // Rigidbody, 1 by 0.5 by 2 and turned 45 degrees; and 20 meters along x an instance of KeptShelf, a floor of the
    // Plane kept in the prefab, 3 meters square and 5 meters up, with a ball dropped onto it. Setup.Make makes it:
    // `run.mjs --setup`, then copy Assets/Scenes/KeptMeshes.unity, Assets/Prefabs/KeptShelf.prefab and their .meta
    // back. Not in Build Settings: its test opens it by its path.
    public static class KeptMeshesSetup
    {
        const string ScenePath = "Assets/Scenes/KeptMeshes.unity";
        const string ShelfPath = "Assets/Prefabs/KeptShelf.prefab";

        // A mesh of the primitive's points and triangles, made here: no asset holds it
        static Mesh Kept(PrimitiveType type, string name)
        {
            var made = GameObject.CreatePrimitive(type);
            var from = made.GetComponent<MeshFilter>().sharedMesh;
            var mesh = new Mesh { name = name, vertices = from.vertices, triangles = from.triangles };
            Object.DestroyImmediate(made);
            return mesh;
        }

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();

            // The prefab: its floor's mesh one of its own assets, saved in its file
            var made = new GameObject("KeptShelf");
            made.transform.localScale = new Vector3(0.3f, 1, 0.3f);
            made.AddComponent<MeshCollider>();
            var shelf = PrefabUtility.SaveAsPrefabAsset(made, ShelfPath);
            Object.DestroyImmediate(made);
            var shelfMesh = Kept(PrimitiveType.Plane, "KeptShelfPlane");
            AssetDatabase.AddObjectToAsset(shelfMesh, ShelfPath);
            shelf.GetComponent<MeshCollider>().sharedMesh = shelfMesh;
            PrefabUtility.SavePrefabAsset(shelf);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var plane = Kept(PrimitiveType.Plane, "KeptPlane");
            var cube = Kept(PrimitiveType.Cube, "KeptCube");
            foreach (var (suffix, z) in new[] { ("", 0f), ("Unity", 15f) })
            {
                var floor = new GameObject("KeptFloor" + suffix);
                floor.transform.localPosition = new Vector3(0, 10, z);
                floor.AddComponent<MeshCollider>().sharedMesh = plane;
                var ramp = new GameObject("KeptRamp" + suffix);
                ramp.transform.localPosition = new Vector3(2, 11, z + 1);
                ramp.transform.localRotation = Quaternion.Euler(-15, 0, 0);
                ramp.transform.localScale = new Vector3(3, 0.2f, 6);
                ramp.AddComponent<MeshCollider>().sharedMesh = cube;
                var stand = (GameObject)PrefabUtility.InstantiatePrefab(shelf, scene);
                stand.name = "KeptStand" + suffix;
                stand.transform.localPosition = new Vector3(20, 5, z);
                if (suffix == "Unity")
                {
                    floor.AddComponent<UnityOnlyPhysics>();
                    ramp.AddComponent<UnityOnlyPhysics>();
                    stand.AddComponent<UnityOnlyPhysics>();
                }
                Rigged("KeptBall" + suffix, new Vector3(-2, 12, z - 2), suffix).AddComponent<SphereCollider>();
                Rigged("KeptRoller" + suffix, new Vector3(2, 12.4f, z + 3), suffix).AddComponent<SphereCollider>();
                Rigged("KeptShelfBall" + suffix, new Vector3(20, 7, z), suffix).AddComponent<SphereCollider>();
                var crate = Rigged("KeptCrate" + suffix, new Vector3(-3, 13, z + 3), suffix);
                crate.transform.localRotation = Quaternion.Euler(0, 45, 0);
                crate.transform.localScale = new Vector3(1, 0.5f, 2);
                var hull = crate.AddComponent<MeshCollider>();
                hull.convex = true;
                hull.sharedMesh = cube;
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static GameObject Rigged(string name, Vector3 at, string suffix)
        {
            var rig = new GameObject(name);
            rig.transform.localPosition = at;
            rig.AddComponent<Rigidbody>();
            if (suffix == "Unity") rig.AddComponent<UnityOnlyPhysics>();
            return rig;
        }
    }
}
