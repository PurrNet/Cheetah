using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using PurrRigidbody = PurrNet.Cheetah.PurrRigidbody;

namespace Yard.Editor
{
    // How the Follows scene was made, through Unity's own API: a skater whose code moves a blade under its body and a
    // wall beside it, the simulation's at x = 0 (Skater) and Unity's own at x = 40 (UnitySkater, kept Unity's by
    // UnityOnlyPhysics), and on the simulation's a load with a body of its own; and at x = 12 and 52, a row of objects
    // whose code sizes them, a collider each (Sizer, UnitySizer). Nothing falls. Setup.Make makes it, so
    // `run.mjs --setup` does: copy Assets/Scenes/Follows.unity and its .meta back. Not in Build Settings: its test opens
    // it by its path (Assets/Tests/Play/FollowsTests.cs).
    public static class FollowsSetup
    {
        const string ScenePath = "Assets/Scenes/Follows.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 40f) })
            {
                var skater = Body(prefix + "Skater", null, new Vector3(x, 0, 0));
                // Half a meter across and two long, a meter ahead: turned a quarter it's two along x
                var blade = new GameObject(prefix + "Blade").transform;
                blade.SetParent(skater.transform, false);
                blade.localPosition = new Vector3(0, 0, 1);
                blade.gameObject.AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 2);
                var wall = new GameObject(prefix + "Wall").transform;
                wall.position = new Vector3(x + 5, 0, 0);
                wall.gameObject.AddComponent<BoxCollider>();
                if (prefix == "Unity")
                {
                    var twin = skater.AddComponent<UnitySkater>();
                    (twin.blade, twin.wall) = (blade, wall);
                    skater.AddComponent<UnityOnlyPhysics>();
                    var theirs = new GameObject("UnitySizer").AddComponent<UnitySizer>();
                    theirs.sized = Sized(prefix, x + 12);
                    foreach (var each in theirs.sized) each.gameObject.AddComponent<UnityOnlyPhysics>();
                    continue;
                }
                var its = skater.AddComponent<Skater>();
                (its.blade, its.wall) = (blade, wall);
                Body("Load", skater.transform, new Vector3(0, 2, 0)).AddComponent<BoxCollider>();
                new GameObject("Sizer").AddComponent<Sizer>().sized = Sized(prefix, x + 12);
            }
            Setup.Simulated(scene);
            GameObject.Find("Skater").GetComponent<Skater>().load = GameObject.Find("Load").GetComponent<PurrRigidbody>();
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        // What a Sizer sizes, 8 meters between them: colliders with no body, a box off its object's middle, a sphere, a
        // capsule along y and one along z, and the cylinder's mesh, convex and not; and bodies, one with a box of its own and one
        // with a box turned 30 degrees under it
        static Transform[] Sized(string prefix, float x)
        {
            var cylinder = Resources.GetBuiltinResource<Mesh>("Cylinder.fbx");
            var made = new List<Transform>();
            GameObject Next(string name, bool body = false)
            {
                var at = new Vector3(x, 0, 8 * made.Count);
                var item = body ? Body(prefix + name, null, at) : new GameObject(prefix + name);
                item.transform.position = at;
                made.Add(item.transform);
                return item;
            }

            Next("SizedBox").AddComponent<BoxCollider>().center = new Vector3(0.25f, 0.5f, 0);
            Next("SizedSphere").AddComponent<SphereCollider>().center = new Vector3(0, 0.25f, 0);
            Next("SizedPill").AddComponent<CapsuleCollider>().height = 2;
            var lying = Next("SizedLying").AddComponent<CapsuleCollider>();
            (lying.height, lying.direction) = (2, 2);
            var hull = Next("SizedHull").AddComponent<MeshCollider>();
            (hull.sharedMesh, hull.convex) = (cylinder, true);
            Next("SizedMesh").AddComponent<MeshCollider>().sharedMesh = cylinder;
            Next("SizedCrate", true).AddComponent<BoxCollider>();
            var board = new GameObject(prefix + "SizedBoard").transform;
            board.SetParent(Next("SizedCart", true).transform, false);
            board.localPosition = new Vector3(0.25f, 0.5f, 0);
            board.localRotation = Quaternion.Euler(0, 30, 0);
            board.gameObject.AddComponent<BoxCollider>().size = new Vector3(2, 0.5f, 0.5f);
            return made.ToArray();
        }

        static GameObject Body(string name, Transform under, Vector3 at)
        {
            var made = new GameObject(name);
            made.transform.SetParent(under, false);
            made.transform.localPosition = at;
            var body = made.AddComponent<Rigidbody>();
            body.useGravity = false;
            body.isKinematic = true;
            return made;
        }
    }
}
