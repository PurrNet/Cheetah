using System.Collections.Generic;
using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Identities.Editor
{
    // How the Basic and Missile blueprints, the Gun and Cannon prefabs and the Workshop scene were made: through Unity's
    // own API, as MarketSetup.cs makes the market, so every byte of them and of their .meta files is Unity's. Each
    // blueprint names the prefab it makes, and each prefab's turret the blueprint it is made by.
    // Run again when TurretBlueprint.cs, Turret.cs or Builder.cs change what they hold, in a batch editor, and commit
    // what it writes:
    //   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod Identities.Editor.WorkshopSetup.Make
    // The scene is not in Build Settings: the game starts in the Arena, and the tests of this scene open it by its path
    // (WorkshopTests.cs).
    public static class WorkshopSetup
    {
        const string BasicPath = "Assets/Data/Basic.asset";
        const string MissilePath = "Assets/Data/Missile.asset";
        const string GunPath = "Assets/Prefabs/Gun.prefab";
        const string CannonPath = "Assets/Prefabs/Cannon.prefab";
        const string ScenePath = "Assets/Scenes/Workshop.unity";

        public static void Make()
        {
            Directory.CreateDirectory("Assets/Data");
            Directory.CreateDirectory("Assets/Prefabs");
            Directory.CreateDirectory("Assets/Scenes");
            AssetDatabase.Refresh();

            // The blueprints first, which the prefabs name, and then what each makes
            var basic = Blueprint<TurretBlueprint>(BasicPath, 100, 20, 40);
            var missile = Blueprint<RocketBlueprint>(MissilePath, 150, 60);
            missile.warhead = 35;
            basic.upgrade = missile;
            basic.prefab = Prefab("Gun", GunPath, basic, 0);
            missile.prefab = Prefab("Cannon", CannonPath, missile, 2);
            EditorUtility.SetDirty(basic);
            EditorUtility.SetDirty(missile);
            AssetDatabase.SaveAssets();

            // A new scene unloads what no scene uses: the blueprints are loaded again after it is made
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            basic = AssetDatabase.LoadAssetAtPath<TurretBlueprint>(BasicPath);
            missile = AssetDatabase.LoadAssetAtPath<RocketBlueprint>(MissilePath);
            var home = new GameObject("Builder");
            var builder = home.AddComponent<Builder>();
            builder.turretToBuild = basic;
            builder.shop = new List<TurretBlueprint> { basic, missile };
            // The plain script that reads the builder, on an object of its own
            new GameObject("Ledger").AddComponent<Ledger>().builder = builder;

            EditorSceneManager.SaveScene(scene, ScenePath);
            AssetDatabase.SaveAssets();
        }

        static T Blueprint<T>(string path, int cost, params int[] upgradeCosts) where T : TurretBlueprint
        {
            var made = ScriptableObject.CreateInstance<T>();
            made.cost = cost;
            made.upgradeCosts = upgradeCosts;
            AssetDatabase.CreateAsset(made, path);
            return made;
        }

        // A prefab whose root is a turret saved with the blueprint it is made by, at `level`
        static GameObject Prefab(string name, string path, TurretBlueprint blueprint, int level)
        {
            var made = new GameObject(name);
            var turret = made.AddComponent<Turret>();
            turret.blueprint = blueprint;
            turret.level = level;
            var saved = PrefabUtility.SaveAsPrefabAsset(made, path);
            Object.DestroyImmediate(made);
            return saved;
        }
    }
}
