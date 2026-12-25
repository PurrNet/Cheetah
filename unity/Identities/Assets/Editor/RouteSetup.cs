using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Route scene was made: through Unity's own API, as NapsSetup.cs makes the Naps scene, so every byte of it
    // and of its .meta file is Unity's. The Route's points are three children, P0 at (0, 0, 4), P1 at (4, 0, 4) and P2
    // at (4, 0, 0): P0 and P2 empty but for a child with a Stop each (Sign, 1, and Post, 3), P1 a Stop itself (2). Loose,
    // with no script, has Pebble under it, and Far is a Stop (9) under no Route; the Route's code finds Post, Far and
    // Loose by their names. Goal, empty, is under Yard, a plain object, at (7, 0, 0) of the scene, and the Route's field is
    // set to it. Run again when Route.cs or Stop.cs changes what it holds, in a batch editor, and commit
    // what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.RouteSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (RouteTests.cs).
    public static class RouteSetup
    {
        const string ScenePath = "Assets/Scenes/Route.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var route = new GameObject("Route").AddComponent<Route>();
            var p0 = Under(new GameObject("P0"), route.transform, new Vector3(0, 0, 4));
            Under(Stop("Sign", 1), p0.transform, Vector3.zero);
            Under(Stop("P1", 2), route.transform, new Vector3(4, 0, 4));
            var p2 = Under(new GameObject("P2"), route.transform, new Vector3(4, 0, 0));
            Under(Stop("Post", 3), p2.transform, Vector3.zero);
            var loose = new GameObject("Loose");
            Under(new GameObject("Pebble"), loose.transform, new Vector3(1, 0, 0));
            Stop("Far", 9);
            var yard = new GameObject("Yard");
            yard.transform.localPosition = new Vector3(5, 0, 0);
            route.goal = Under(new GameObject("Goal"), yard.transform, new Vector3(2, 0, 0)).transform;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static GameObject Stop(string name, int n)
        {
            var stop = new GameObject(name).AddComponent<Stop>();
            stop.n = n;
            return stop.gameObject;
        }

        static GameObject Under(GameObject child, Transform parent, Vector3 at)
        {
            child.transform.SetParent(parent, false);
            child.transform.localPosition = at;
            return child;
        }
    }
}
