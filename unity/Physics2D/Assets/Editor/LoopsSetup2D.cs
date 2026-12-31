using PurrNet.Cheetah;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Yard2D.Editor
{
    // How the Loops2D scene was made, through Unity's own API: four PurrCharacterController2D, each on ground of its own,
    // 30 meters from the next along y. Fast runs around a loop, Slow falls off the same one, Climber goes up a slope and
    // stops at a wall, and Hopper jumps where it stands. A loop is two EdgeCollider2D on two layers that overlap at the
    // top, where a trigger switches the one a character runs on. Setup.Make makes it, so `run.mjs --setup` does: copy
    // Assets/Scenes/Loops2D.unity and its .meta back. Not in Build Settings: its test opens it by its path
    // (Assets/Tests/Play/Loops2DTests.cs).
    public static class LoopsSetup2D
    {
        const string ScenePath = "Assets/Scenes/Loops2D.unity";
        const float Radius = 4, Middle = 12;
        const int Edges = 24, Up = 4, Down = 5; // The layers of a loop's right half and its left half: Water and UI

        public static void Make()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            Loop("Fast", 0);
            Character("Fast", 0, 14);
            Loop("Slow", 30);
            Character("Slow", 30, 3);
            Ground("ClimberGround", 60, 0, new Vector2(-10, 0), new Vector2(5, 0), new Vector2(10, 2), new Vector2(20, 2), new Vector2(20, 12));
            Character("Climber", 60, 6);
            Ground("HopperGround", 90, 0, new Vector2(-10, 0), new Vector2(10, 0));
            Character("Hopper", 90, 0).jump = 6;

            Setup.Simulated(scene);
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static Runner2D Character(string name, float y, float speed)
        {
            var made = new GameObject(name);
            made.transform.position = new Vector3(0, y + 0.5f, 0);
            made.AddComponent<CircleCollider2D>().radius = 0.5f;
            made.AddComponent<PurrRigidbody2D>().bodyType = RigidbodyType2D.Kinematic;
            made.AddComponent<PurrCharacterController2D>().layerMask = 1 | 1 << Up;
            var runner = made.AddComponent<Runner2D>();
            runner.speed = speed;
            return runner;
        }

        static void Ground(string name, float y, int layer, params Vector2[] points)
        {
            var made = new GameObject(name) { layer = layer };
            made.transform.position = new Vector3(0, y, 0);
            made.AddComponent<EdgeCollider2D>().points = points;
        }

        // Ground with a wall at its end, and a loop on it
        static void Loop(string name, float y)
        {
            Ground(name + "Ground", y, 0, new Vector2(-10, 0), new Vector2(40, 0), new Vector2(40, 10));
            Ground(name + "Up", y, Up, Half(1));
            Ground(name + "Down", y, Down, Half(-1));
            var top = new GameObject(name + "Top");
            top.transform.position = new Vector3(Middle - 0.5f, y + 2 * Radius - 0.5f, 0);
            var trigger = top.AddComponent<BoxCollider2D>();
            trigger.size = new Vector2(0.2f, 1);
            trigger.isTrigger = true;
            top.AddComponent<LoopTop2D>().leaving = 1 | 1 << Down;
        }

        // Half a circle on the ground, from its foot to two edges past its top: the right one (1) or the left one (-1)
        static Vector2[] Half(int side)
        {
            var points = new Vector2[Edges + 3];
            for (var i = 0; i < points.Length; i++)
            {
                var angle = Mathf.PI * i / Edges;
                points[i] = new Vector2(Middle + side * Radius * Mathf.Sin(angle), Radius - Radius * Mathf.Cos(angle));
            }
            return points;
        }
    }
}
