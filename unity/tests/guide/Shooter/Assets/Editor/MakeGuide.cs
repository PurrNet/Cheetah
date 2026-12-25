using System.IO;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.UI;

// What the arena shooter's guide (Documentation~/shooter.md, "The scene") has someone make by hand, made from a batch run:
//   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod MakeGuide.Make
public static class MakeGuide
{
    public static void Make()
    {
        foreach (var folder in new[] { "Assets/Scenes", "Assets/Prefabs" }) Directory.CreateDirectory(folder);
        AssetDatabase.Refresh();
        var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects, NewSceneMode.Single);

        // 1. The shot, and the particles where it lands
        var effect = new GameObject("Hit", typeof(ParticleSystem));
        var main = effect.GetComponent<ParticleSystem>().main;
        main.loop = false;
        main.duration = 0.3f;
        main.startLifetime = 0.3f;
        main.stopAction = ParticleSystemStopAction.Destroy;
        var hit = Prefab(effect);

        var ball = GameObject.CreatePrimitive(PrimitiveType.Sphere);
        ball.name = "Shot";
        ball.transform.localScale = Vector3.one * 0.4f;
        Object.DestroyImmediate(ball.GetComponent<Collider>());
        ball.AddComponent<Projectile>().hitEffect = hit;
        var shot = Prefab(ball);

        // 2. The player
        var capsule = GameObject.CreatePrimitive(PrimitiveType.Capsule);
        capsule.name = "Player";
        capsule.AddComponent<Player>().projectilePrefab = shot.GetComponent<Projectile>();
        var player = Prefab(capsule);

        // 3. The arena
        var floor = GameObject.CreatePrimitive(PrimitiveType.Plane);
        floor.name = "Floor";
        floor.transform.localScale = Vector3.one * 2;
        new GameObject("Spawner").AddComponent<Spawner>().playerPrefab = player.GetComponent<Player>();

        // 4. The HUD
        var canvas = new GameObject("Canvas", typeof(Canvas), typeof(CanvasScaler), typeof(GraphicRaycaster));
        canvas.GetComponent<Canvas>().renderMode = RenderMode.ScreenSpaceOverlay;
        var hud = canvas.AddComponent<Hud>();
        hud.scores = new GameObject("Scores", typeof(Text)).GetComponent<Text>();
        hud.health = new GameObject("Health", typeof(Text)).GetComponent<Text>();
        hud.scores.transform.SetParent(canvas.transform, false);
        hud.health.transform.SetParent(canvas.transform, false);

        EditorSceneManager.SaveScene(scene, "Assets/Scenes/Arena.unity");
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene("Assets/Scenes/Arena.unity", true) };
        AssetDatabase.SaveAssets();
    }

    static GameObject Prefab(GameObject made)
    {
        var prefab = PrefabUtility.SaveAsPrefabAsset(made, $"Assets/Prefabs/{made.name}.prefab");
        Object.DestroyImmediate(made);
        return prefab;
    }
}
