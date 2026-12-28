// Makes the arena's scene, its prefabs and its materials, as text, in a batch editor:
//   node unity/tests/demo.mjs ... --setup     (Unity -batchmode -nographics -quit -executeMethod Demo.Editor.DemoSetup.Make)
// What it writes is committed, so the project opens with everything in it. Run again, it writes the same files under
// the same GUIDs: a material, a prefab and the scene are written over where they are.

using System;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Rendering;
using Object = UnityEngine.Object;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Demo.Editor
{
    public static class DemoSetup
    {
        public const string Scene = "Assets/Scenes/Arena.unity";

        public static void Make()
        {
            foreach (var folder in new[] { "Materials", "Prefabs", "Scenes" })
            {
                if (!AssetDatabase.IsValidFolder("Assets/" + folder)) AssetDatabase.CreateFolder("Assets", folder);
            }
            var floor = Material("Floor", new Color(0.36f, 0.4f, 0.45f));
            var wall = Material("Wall", new Color(0.2f, 0.22f, 0.27f));
            var crate = Material("Crate", new Color(0.62f, 0.43f, 0.24f));
            var target = Material("Target", new Color(0.95f, 0.95f, 0.95f));
            var body = Material("Player", Color.white);
            var nose = Material("Nose", new Color(0.1f, 0.1f, 0.12f));
            var shot = Material("Bullet", new Color(1f, 0.9f, 0.3f));

            var bullet = MakeBullet(shot);
            var player = MakePlayer(body, nose, bullet);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            RenderSettings.skybox = null;
            RenderSettings.ambientMode = AmbientMode.Flat;
            RenderSettings.ambientLight = new Color(0.45f, 0.47f, 0.52f);

            var camera = new GameObject("Main Camera").AddComponent<Camera>();
            camera.tag = "MainCamera";
            camera.transform.position = new Vector3(0, 20, -14);
            camera.transform.rotation = Quaternion.LookRotation(new Vector3(0, -20, 13));
            camera.fieldOfView = 50;
            camera.clearFlags = CameraClearFlags.SolidColor;
            camera.backgroundColor = new Color(0.11f, 0.13f, 0.17f);

            var sun = new GameObject("Sun").AddComponent<Light>();
            sun.type = LightType.Directional;
            sun.intensity = 1.1f;
            sun.shadows = LightShadows.Soft;
            sun.transform.rotation = Quaternion.Euler(55, -35, 0);

            Box("Floor", new Vector3(0, -0.5f, 0), new Vector3(24, 1, 14), floor);
            Box("Wall North", new Vector3(0, 0.75f, 7.25f), new Vector3(25, 1.5f, 0.5f), wall);
            Box("Wall South", new Vector3(0, 0.75f, -7.25f), new Vector3(25, 1.5f, 0.5f), wall);
            Box("Wall East", new Vector3(12.25f, 0.75f, 0), new Vector3(0.5f, 1.5f, 14), wall);
            Box("Wall West", new Vector3(-12.25f, 0.75f, 0), new Vector3(0.5f, 1.5f, 14), wall);

            var arena = new GameObject("Arena").AddComponent<Arena>();
            arena.playerPrefab = player;

            var x = new[] { -7f, 0f, 7f };
            var pace = new[] { 1f, 1.4f, 0.8f };
            for (var i = 0; i < 3; i++)
            {
                var one = Box($"Target {i + 1}", new Vector3(x[i], 0.8f, 0), new Vector3(1, 1.6f, 1), target).AddComponent<Target>();
                one.pace = pace[i];
            }

            var crates = new[] { new Vector3(-3.5f, 0.5f, -3), new Vector3(3.5f, 0.5f, -3), new Vector3(-3.5f, 0.5f, 3), new Vector3(3.5f, 0.5f, 3), new Vector3(0, 0.5f, -5), new Vector3(0, 0.5f, 5) };
            for (var i = 0; i < crates.Length; i++)
            {
                var box = Box($"Crate {i + 1}", crates[i], Vector3.one, crate);
                var rb = box.AddComponent<PurrRigidbody>();
                rb.mass = 2;
                rb.linearDamping = 2;
                rb.angularDamping = 2;
                rb.constraints = RigidbodyConstraints.FreezeRotationX | RigidbodyConstraints.FreezeRotationZ;
                box.AddComponent<Crate>();
            }

            // PurrNet's UDP Transport and the arena's Match Transport beside it, which keeps it on 127.0.0.1
            // (Assets/Network/LoopbackTransport.cs). Named by type so this compiles without PurrNet; without it the
            // scene has no network and the panel says what to do.
            var network = new GameObject("Network");
            foreach (var name in new[] { "PurrNet.Transports.UDPTransport, PurrNet.Runtime", "LoopbackTransport, Demo.Network" })
            {
                var type = Type.GetType(name);
                if (type == null) throw new InvalidOperationException($"{name} isn't in this project. Add PurrNet with `node unity/demo.mjs setup --purrnet <folder>`");
                network.AddComponent(type);
            }

            new GameObject("Hud").AddComponent<Hud>();
            var runner = new GameObject("Purr").AddComponent<PurrRunner>();
            runner.tickRate = 30;
            runner.arguments = "--start"; // Alone, till a player hosts or joins

            EditorSceneManager.SaveScene(scene, Scene);
            EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(Scene, true) };
            AssetDatabase.SaveAssets();
            Console.WriteLine($"[DemoSetup] made {Scene}, the Player and Bullet prefabs and 7 materials");
        }

        // A material of the built-in pipeline's Standard shader, written over where it is (its GUID kept)
        static Material Material(string name, Color color)
        {
            var path = $"Assets/Materials/{name}.mat";
            var material = AssetDatabase.LoadAssetAtPath<Material>(path);
            if (material == null)
            {
                material = new Material(Shader.Find("Standard"));
                AssetDatabase.CreateAsset(material, path);
            }
            material.color = color;
            material.SetFloat("_Glossiness", 0.2f);
            EditorUtility.SetDirty(material);
            return material;
        }

        static GameObject Box(string name, Vector3 at, Vector3 size, Material material)
        {
            var box = GameObject.CreatePrimitive(PrimitiveType.Cube);
            box.name = name;
            box.transform.position = at;
            box.transform.localScale = size;
            box.GetComponent<MeshRenderer>().sharedMaterial = material;
            return box;
        }

        // A small sphere with no collider of its own: it finds what it hits with a query (Bullet.cs)
        static Bullet MakeBullet(Material material)
        {
            var made = GameObject.CreatePrimitive(PrimitiveType.Sphere);
            made.name = "Bullet";
            made.transform.localScale = Vector3.one * 0.3f;
            Object.DestroyImmediate(made.GetComponent<Collider>());
            made.GetComponent<MeshRenderer>().sharedMaterial = material;
            made.AddComponent<Bullet>();
            var prefab = PrefabUtility.SaveAsPrefabAsset(made, "Assets/Prefabs/Bullet.prefab");
            Object.DestroyImmediate(made);
            return prefab.GetComponent<Bullet>();
        }

        // A capsule standing on the floor, its PurrRigidbody kept upright and at its height, with a nose that shows where
        // it faces
        static Player MakePlayer(Material material, Material noseMaterial, Bullet bullet)
        {
            var made = GameObject.CreatePrimitive(PrimitiveType.Capsule);
            made.name = "Player";
            made.GetComponent<MeshRenderer>().sharedMaterial = material;
            var rb = made.AddComponent<PurrRigidbody>();
            rb.useGravity = false;
            rb.constraints = RigidbodyConstraints.FreezeRotation | RigidbodyConstraints.FreezePositionY;
            var player = made.AddComponent<Player>();
            player.bulletPrefab = bullet;
            var nose = GameObject.CreatePrimitive(PrimitiveType.Cube);
            nose.name = "Nose";
            Object.DestroyImmediate(nose.GetComponent<Collider>());
            nose.GetComponent<MeshRenderer>().sharedMaterial = noseMaterial;
            nose.transform.SetParent(made.transform, false);
            nose.transform.localPosition = new Vector3(0, 0.5f, 0.45f);
            nose.transform.localScale = new Vector3(0.35f, 0.25f, 0.3f);
            var prefab = PrefabUtility.SaveAsPrefabAsset(made, "Assets/Prefabs/Player.prefab");
            Object.DestroyImmediate(made);
            return prefab.GetComponent<Player>();
        }
    }
}
