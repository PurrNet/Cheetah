using PurrNet.Cheetah;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.UI;
using Button = UnityEngine.UI.Button;
using Directory = System.IO.Directory;

// Shove's prefabs and scene, as someone makes them by hand in the editor:
//   Unity -batchmode -nographics -quit -projectPath <project> -executeMethod MakeGuide.Make
public static class MakeGuide
{
    public static void Make()
    {
        foreach (var folder in new[] { "Assets/Scenes", "Assets/Prefabs" }) Directory.CreateDirectory(folder);
        AssetDatabase.Refresh();
        var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects, NewSceneMode.Single);

        var sparkle = new GameObject("Taken", typeof(ParticleSystem));
        var main = sparkle.GetComponent<ParticleSystem>().main;
        main.loop = false;
        main.startLifetime = 0.3f;
        main.duration = 0.3f;
        main.stopAction = ParticleSystemStopAction.Destroy;
        var taken = Prefab(sparkle);

        var disc = Shape("Coin", PrimitiveType.Sphere, Vector3.zero, Vector3.one * 0.6f);
        disc.GetComponent<Collider>().isTrigger = true;
        disc.AddComponent<Coin>().takenEffect = taken;
        var coin = Prefab(disc);

        var capsule = Shape("Shover", PrimitiveType.Capsule, Vector3.zero, Vector3.one);
        var shover = capsule.AddComponent<Shover>();
        shover.rb = Body(capsule, 2);
        var player = Prefab(capsule);

        Shape("Platform", PrimitiveType.Cube, new Vector3(0, -0.5f, 0), new Vector3(16, 1, 16));
        var round = new GameObject("Round").AddComponent<Round>();
        round.playerPrefab = player.GetComponent<Shover>();
        round.coinPrefab = coin.GetComponent<Coin>();

        var box = Shape("Hunter", PrimitiveType.Cube, new Vector3(0, 0.6f, 6), Vector3.one);
        var hunter = box.AddComponent<Hunter>();
        hunter.rb = Body(box, 0);
        hunter.round = round;

        var canvas = new GameObject("Canvas", typeof(Canvas), typeof(CanvasScaler), typeof(GraphicRaycaster));
        canvas.GetComponent<Canvas>().renderMode = RenderMode.ScreenSpaceOverlay;
        var hud = canvas.AddComponent<Hud>();
        hud.round = round;
        hud.line = Child<Text>(canvas, "Line");
        hud.scores = Child<Text>(canvas, "Scores");
        hud.ready = Child<Button>(canvas, "Ready");
        hud.host = Child<Button>(canvas, "Host");
        hud.join = Child<Button>(canvas, "Join");
        hud.code = Child<InputField>(canvas, "Code");
        hud.code.textComponent = Child<Text>(hud.code.gameObject, "Text");

        EditorSceneManager.SaveScene(scene, "Assets/Scenes/Shove.unity");
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene("Assets/Scenes/Shove.unity", true) };
        AssetDatabase.SaveAssets();
    }

    static GameObject Shape(string name, PrimitiveType type, Vector3 at, Vector3 size)
    {
        var made = GameObject.CreatePrimitive(type);
        made.name = name;
        made.transform.position = at;
        made.transform.localScale = size;
        return made;
    }

    static PurrRigidbody Body(GameObject on, float damping)
    {
        var body = on.AddComponent<PurrRigidbody>();
        body.constraints = RigidbodyConstraints.FreezeRotation;
        body.linearDamping = damping;
        return body;
    }

    static T Child<T>(GameObject under, string name) where T : Component
    {
        var made = new GameObject(name, typeof(RectTransform));
        made.transform.SetParent(under.transform, false);
        return made.AddComponent<T>();
    }

    static GameObject Prefab(GameObject made)
    {
        var prefab = PrefabUtility.SaveAsPrefabAsset(made, $"Assets/Prefabs/{made.name}.prefab");
        Object.DestroyImmediate(made);
        return prefab;
    }
}
