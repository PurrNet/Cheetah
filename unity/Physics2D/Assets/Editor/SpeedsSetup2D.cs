using System.IO;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Speeds2D scene was made, through Unity's own API: for each way an object comes at
    // a crate a meter across (Comes), a lane ten meters from the next along y, the simulation's at x = 0 (Comer2D) and
    // Unity's own at x = 40 (UnityComer2D, kept Unity's by UnityOnlyPhysics). Nothing falls. Setup.Make makes it, so
    // `run.mjs --setup` does: copy Assets/Scenes/Speeds2D.unity and its .meta back. Not in Build Settings: its test
    // opens it by its path (Assets/Tests/Play/Speeds2DTests.cs).
    public static class SpeedsSetup2D
    {
        const string ScenePath = "Assets/Scenes/Speeds2D.unity";

        // Where each starts, from the crate, 40 steps a second: those that touch it in a step their code picks are 5 cm
        // short of it, or as far as four steps at 5 m/s and a half
        static Vector3 Starts(Comes way) => way switch
        {
            Comes.SentOnce or Comes.SentSlower => new Vector3(-1.05f, 0, 0),
            Comes.Slowed or Comes.Pushed => new Vector3(-1.5625f, 0, 0),
            Comes.Turned => new Vector3(-1.2f, 1, 0),
            _ => new Vector3(-1.3f, 0, 0),
        };

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            foreach (var (prefix, x) in new[] { ("", 0f), ("Unity", 40f) })
            {
                for (var way = Comes.Thrown; way <= Comes.Turned; way++)
                {
                    void Made(string name, Vector3 at, Comes comes)
                    {
                        var item = new GameObject(prefix + name);
                        item.transform.position = new Vector3(x, 10 * (int)way, 0) + at;
                        if (comes == Comes.Spun || comes == Comes.Turned)
                        {
                            var ball = item.AddComponent<CircleCollider2D>();
                            ball.radius = 0.5f;
                            ball.offset = comes == Comes.Turned ? new Vector2(0, -1) : Vector2.zero;
                        }
                        else item.AddComponent<BoxCollider2D>().size = Vector2.one;
                        var body = item.AddComponent<Rigidbody2D>();
                        body.gravityScale = 0;
                        if (comes == Comes.Sent || comes == Comes.SentOnce || comes == Comes.SentSlower || comes == Comes.Turned)
                            body.bodyType = RigidbodyType2D.Kinematic;
                        if (prefix == "") item.AddComponent<Comer2D>().way = comes;
                        else
                        {
                            item.AddComponent<UnityComer2D>().way = comes;
                            item.AddComponent<UnityOnlyPhysics>();
                        }
                    }

                    Made(way + "Crate", Vector3.zero, Comes.Waits);
                    Made(way.ToString(), Starts(way), way);
                }
            }
            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
