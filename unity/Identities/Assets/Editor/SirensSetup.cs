using System.IO;
using UnityEditor;
using UnityEditor.Events;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Events;

namespace Identities.Editor
{
    // How the Sirens scene was made: through Unity's own API, as BellsSetup.cs makes the Bells scene, so every byte of it
    // and of its .meta file is Unity's. A Siren whose `onSounded` the Inspector wires to a Warden's `Heard` (a simulated
    // class's method, which the match calls) and to a SirenLight's `Flash` (plain C#, which stays Unity's), both
    // handed the raise's value. And a Precinct, which spawns the prefab Post: a Siren and a Warden on its root, and a Siren
    // under it, both wired to the root's Warden. Run again when one of their classes changes what it holds, in a batch
    // editor, and commit what it writes; the build of an editor that opens the project writes the listeners' file
    // (Assets/Game/PurrListeners.g.cs), which is committed with it:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.SirensSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (SirensTests.cs).
    public static class SirensSetup
    {
        const string ScenePath = "Assets/Scenes/Sirens.unity";
        const string PostPath = "Assets/Prefabs/Post.prefab";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Scenes");
            Directory.CreateDirectory("Assets/Prefabs");
            AssetDatabase.Refresh();
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);

            var siren = new GameObject("Siren").AddComponent<Siren>();
            var warden = new GameObject("Warden").AddComponent<Warden>();
            var light = new GameObject("Light").AddComponent<SirenLight>();
            Wired(siren, warden);
            UnityEventTools.AddPersistentListener(siren.onSounded, light.Flash);

            var post = new GameObject("Post");
            var its = post.AddComponent<Warden>();
            Wired(post.AddComponent<Siren>(), its);
            var horn = new GameObject("Horn");
            horn.transform.SetParent(post.transform, false);
            Wired(horn.AddComponent<Siren>(), its);
            var postPrefab = PrefabUtility.SaveAsPrefabAsset(post, PostPath);
            Object.DestroyImmediate(post);
            new GameObject("Precinct").AddComponent<Precinct>().postPrefab = postPrefab;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static void Wired(Siren siren, Warden warden)
        {
            if (siren.onSounded == null) siren.onSounded = new UnityEvent<int>();
            UnityEventTools.AddPersistentListener(siren.onSounded, warden.Heard);
        }
    }
}
