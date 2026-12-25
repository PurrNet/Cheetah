using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Chick prefab and the Hatchery scene were made: through Unity's own API, as Setup.cs makes the Ball and
    // the Arena, so every byte of them and of their .meta files is Unity's, a prefab's reference, a scene's and a
    // [Flags] value among them. Run again when Hatchery.cs, Chick.cs or Beak.cs change what they hold, in a batch
    // editor, and commit what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.HatcherySetup.Make
    // The scene is not in Build Settings: the game starts in the Arena, and the tests of this scene open it by its
    // path (HatcheryTests.cs).
    public static class HatcherySetup
    {
        const string ChickPath = "Assets/Prefabs/Chick.prefab";
        const string ScenePath = "Assets/Scenes/Hatchery.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();

            // The prefab: a chick with a beak under it, whose two fields are the chick itself, as dragged in the
            // Inspector (the root's Chick into the field of that class, the root's object into the GameObject's)
            var chick = new GameObject("Chick");
            var root = chick.AddComponent<Chick>();
            var part = new GameObject("Beak");
            part.transform.SetParent(chick.transform, false);
            part.transform.localPosition = new Vector3(0, 0, 0.5f);
            var beak = part.AddComponent<Beak>();
            beak.owner = root;
            beak.body = chick;
            var (its, parts) = (chick.AddComponent<Twig>(), part.AddComponent<Twig>());
            (its.at, parts.at) = (part.transform, chick.transform);
            its.those.Add(part);
            parts.those.Add(chick);
            PrefabUtility.SaveAsPrefabAsset(chick, ChickPath);
            Object.DestroyImmediate(chick);
            var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(ChickPath);

            // The scene: an instance of the prefab with a value of its own, and the hatchery that names both the
            // prefab and that instance
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var first = (GameObject)PrefabUtility.InstantiatePrefab(prefab, scene);
            first.name = "First";
            first.transform.localPosition = new Vector3(-2, 0, 5);
            first.GetComponent<Chick>().wards = Wards.Frost | Wards.Storm;

            var home = new GameObject("Hatchery");
            var hatchery = home.AddComponent<Hatchery>();
            hatchery.chickPrefab = prefab.GetComponent<Chick>();
            hatchery.first = first.GetComponent<Chick>();
            hatchery.wards = Wards.Fire | Wards.Storm;
            // Everything, as the Inspector's own menu sets it: every bit of the number, -1
            var serialized = new SerializedObject(hatchery);
            serialized.FindProperty("every").intValue = -1;
            serialized.ApplyModifiedPropertiesWithoutUndo();

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
