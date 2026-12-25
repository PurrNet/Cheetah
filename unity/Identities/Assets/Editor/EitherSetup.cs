using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Either scene was made: through Unity's own API, as NapsSetup.cs makes the Naps scene, so every byte of it,
    // its prefabs and their .meta files is Unity's. Two Muzzles of one class (Assets/Game/Either/Muzzle.cs), whose
    // `shot` the Inspector decides: the Gun's is the Slug prefab, a simulated class, and the Barrel's the Puff prefab, a
    // ParticleSystem alone. Run again when Muzzle.cs or Slug.cs changes what it holds, in a batch editor, and commit
    // what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.EitherSetup.Make
    // The scene is not in Build Settings: its tests open it by its path (EitherTests.cs).
    public static class EitherSetup
    {
        const string ScenePath = "Assets/Scenes/Either.unity";
        const string SlugPath = "Assets/Prefabs/Slug.prefab";
        const string PuffPath = "Assets/Shown/Puff.prefab";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Shown");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();
            var slug = new GameObject("Slug");
            slug.AddComponent<Either.Slug>();
            var slugPrefab = PrefabUtility.SaveAsPrefabAsset(slug, SlugPath);
            Object.DestroyImmediate(slug);
            var puff = new GameObject("Puff");
            puff.AddComponent<ParticleSystem>();
            var puffPrefab = PrefabUtility.SaveAsPrefabAsset(puff, PuffPath);
            Object.DestroyImmediate(puff);

            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var gun = new GameObject("Gun");
            gun.transform.localPosition = new Vector3(-2, 0, 0);
            gun.AddComponent<Either.Muzzle>().shot = slugPrefab;
            var barrel = new GameObject("Barrel");
            barrel.transform.localPosition = new Vector3(2, 0, 0);
            barrel.AddComponent<Either.Muzzle>().shot = puffPrefab;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }
    }
}
