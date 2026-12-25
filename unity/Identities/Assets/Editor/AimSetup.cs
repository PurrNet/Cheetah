using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Aim scene was made: through Unity's own API, as MarketSetup.cs makes the Market, so every byte of it and
    // of its .meta file is Unity's. A camera tagged MainCamera, above and behind, looking down at the middle, and an
    // Aimer there. Run again when Aimer.cs changes what it holds, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.AimSetup.Make
    // The scene is not in Build Settings: the game starts in the Arena, and the tests of this scene open it by its
    // path (AimTests.cs).
    public static class AimSetup
    {
        const string ScenePath = "Assets/Scenes/Aim.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var eye = new GameObject("Main Camera");
            eye.tag = "MainCamera";
            var camera = eye.AddComponent<Camera>();
            camera.fieldOfView = 60;
            eye.transform.SetPositionAndRotation(new Vector3(0, 10, -10), Quaternion.Euler(45, 0, 0));

            new GameObject("Aimer").AddComponent<Aimer>();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
