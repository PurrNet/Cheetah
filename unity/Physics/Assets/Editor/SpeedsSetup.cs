using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard.Editor
{
    // How the Speeds scene was made, through Unity's own API: for each way an object comes at a
    // crate a meter across (Comes), a lane ten meters from the next along z, the simulation's at x = 0 (Comer, and
    // WalkingComer) and Unity's own at x = 40 (UnityComer, kept Unity's by UnityOnlyPhysics). Nothing falls. Setup.Make
    // makes it, so `run.mjs --setup` does: copy Assets/Scenes/Speeds.unity and its .meta back. Not in Build Settings: its
    // test opens it by its path (Assets/Tests/Play/SpeedsTests.cs).
    public static class SpeedsSetup
    {
        const string ScenePath = "Assets/Scenes/Speeds.unity";

        // Where each starts, from the crate, 40 steps a second: those that touch it in a step their code picks are 5 cm
        // short of it, or as far as four steps at 5 m/s and a half
        static float Starts(Comes way) => way switch
        {
            Comes.SentOnce or Comes.SentSlower => -1.05f,
            Comes.Slowed or Comes.Pushed => -1.5625f,
            Comes.Walks => 1.5f,
            _ => -1.3f,
        };

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 40f) })
            {
                for (var way = Comes.Thrown; way <= Comes.Walks; way++)
                {
                    GameObject Made(string name, Vector3 at, Comes comes)
                    {
                        var item = new GameObject(prefix + name);
                        item.transform.position = new Vector3(x, 0, 10 * (int)way) + at;
                        if (comes == Comes.Walks) item.AddComponent<CharacterController>();
                        else
                        {
                            item.AddComponent<BoxCollider>().center = comes == Comes.Turned ? new Vector3(2, 0, 0) : Vector3.zero;
                            var body = item.AddComponent<Rigidbody>();
                            body.useGravity = false;
                            body.isKinematic = comes == Comes.Sent || comes == Comes.SentOnce || comes == Comes.SentSlower || comes == Comes.Turned;
                        }
                        if (prefix == "" && comes == Comes.Walks) item.AddComponent<WalkingComer>();
                        else if (prefix == "") item.AddComponent<Comer>().way = comes;
                        else
                        {
                            item.AddComponent<UnityComer>().way = comes;
                            item.AddComponent<UnityOnlyPhysics>();
                        }
                        return item;
                    }

                    var turned = way == Comes.Turned;
                    Made(way + "Crate", turned ? new Vector3(2, 0, -1.6f) : Vector3.zero, way == Comes.Walks ? Comes.Follows : Comes.Waits);
                    Made(way.ToString(), turned ? Vector3.zero : new Vector3(Starts(way), 0, 0), way);
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
