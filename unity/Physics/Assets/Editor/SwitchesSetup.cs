using System.Collections.Generic;
using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Switches scene was made, through Unity's own API: the simulation's at
    // x = 0 (Shutter) and Unity's own at x = 40 (UnityShutter, every object kept Unity's by UnityOnlyPhysics). On each: a
    // floor whose top is at y = 0; a SwitchWall 2 up with two box colliders of a meter, the second 3 meters along, and a
    // child, SwitchKnob, 6 along, whose box is off; a SwitchSlab 9 along, whose MeshCollider is off; and a crate half a
    // meter across dropped over each, SwitchCrate0 to 3. The wall has no simulated class: the Shutter changes them all by
    // the fields the Inspector fills. Setup.Make makes it: `run.mjs --setup`, then copy Assets/Scenes/Switches.unity and
    // its .meta back. Not in Build Settings: its test opens it by its path.
    public static class SwitchesSetup
    {
        const string ScenePath = "Assets/Scenes/Switches.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 40f) })
            {
                var made = new List<GameObject>();
                GameObject Made(string name, Transform parent, Vector3 at)
                {
                    var item = new GameObject(prefix + name);
                    if (parent != null) item.transform.SetParent(parent, false);
                    item.transform.localPosition = at;
                    made.Add(item);
                    return item;
                }

                Made("SwitchFloor", null, new Vector3(x, -0.5f, 0)).AddComponent<BoxCollider>().size = new Vector3(30, 1, 10);
                var wall = Made("SwitchWall", null, new Vector3(x, 2, 0));
                wall.AddComponent<BoxCollider>();
                var second = wall.AddComponent<BoxCollider>();
                second.center = new Vector3(3, 0, 0);
                var knob = Made("SwitchKnob", wall.transform, new Vector3(6, 0, 0)).AddComponent<BoxCollider>();
                knob.enabled = false;
                var slab = Made("SwitchSlab", null, new Vector3(x + 9, 2, 0)).AddComponent<MeshCollider>();
                slab.sharedMesh = Resources.GetBuiltinResource<Mesh>("Cube.fbx");
                slab.enabled = false;
                for (var i = 0; i < 4; i++)
                {
                    var crate = Made("SwitchCrate" + i, null, new Vector3(x + 3 * i, 5, 0));
                    crate.AddComponent<BoxCollider>().size = new Vector3(0.5f, 0.5f, 0.5f);
                    crate.AddComponent<Rigidbody>();
                }
                var code = Made("Shutter", null, new Vector3(x, 0, 0));
                if (prefix == "")
                {
                    var shutter = code.AddComponent<Shutter>();
                    (shutter.wall, shutter.second, shutter.knob, shutter.slab) = (wall, second, knob, slab);
                }
                else
                {
                    var shutter = code.AddComponent<UnityShutter>();
                    (shutter.wall, shutter.second, shutter.knob, shutter.slab) = (wall, second, knob, slab);
                    foreach (var item in made) item.AddComponent<UnityOnlyPhysics>();
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
