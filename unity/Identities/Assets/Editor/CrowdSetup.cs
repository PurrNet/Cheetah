using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Member prefab, the Gathering's and the Crowd scene were made: through Unity's own API, as HatcherySetup
    // makes its own. Run again when Crowd.cs, Member.cs or Gathering.cs change what they hold, in a batch editor, and
    // commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.CrowdSetup.Make
    // The scene is not in Build Settings: CrowdTests opens it by its path.
    public static class CrowdSetup
    {
        const string MemberPath = "Assets/Prefabs/Member.prefab";
        const string ScenePath = "Assets/Scenes/Crowd.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();

            var member = new GameObject("Member");
            member.AddComponent<Member>();
            PrefabUtility.SaveAsPrefabAsset(member, MemberPath);
            Object.DestroyImmediate(member);
            var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(MemberPath);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var home = new GameObject("Crowd");
            home.AddComponent<Crowd>().memberPrefab = prefab.GetComponent<Member>();
            var gathering = new GameObject("Gathering").AddComponent<Gathering>();
            gathering.onlookerPrefab = Make<Onlooker>(0);
            gathering.callerPrefab = Make<Caller>(0);
            gathering.guestPrefab = Make<Guest>(LayerMask.NameToLayer("Water"));

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static T Make<T>(int layer) where T : Component
        {
            var path = "Assets/Prefabs/" + typeof(T).Name + ".prefab";
            var one = new GameObject(typeof(T).Name) { layer = layer };
            one.AddComponent<T>();
            PrefabUtility.SaveAsPrefabAsset(one, path);
            Object.DestroyImmediate(one);
            return AssetDatabase.LoadAssetAtPath<GameObject>(path).GetComponent<T>();
        }
    }
}
