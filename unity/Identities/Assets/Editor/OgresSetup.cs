using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // Makes the Ogres scene again, as BellsSetup.cs makes the Bells scene: an Ogre, and an OgreHud that references it. Run
    // when Ogre.cs or OgreHud.cs change what they hold, in a batch editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.OgresSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (OgresTests.cs).
    public static class OgresSetup
    {
        const string ScenePath = "Assets/Scenes/Ogres.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var ogre = new GameObject("Ogre").AddComponent<Ogre>();
            var hud = new GameObject("Hud").AddComponent<OgreHud>();
            hud.ogre = ogre;
            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
