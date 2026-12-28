using Arena;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.UI;

// The Arena sample's scene, prefabs and materials, made in the folder the Package Manager imports the sample to
// (unity/tests/samples.mjs copies Samples~/Arena there). `node unity/tests/samples.mjs --setup` runs Make and copies
// what it made back into the package; every run of the tests runs TestScenes.
public static class MakeArena
{
    public const string Dir = "Assets/Samples/PurrNet Cheetah/0.0.0/Arena/";

    public static void Make()
    {
        // The effect a shot leaves where it lands: only shown, never part of the match
        var fxGo = new GameObject("HitEffect");
        var ps = fxGo.AddComponent<ParticleSystem>();
        ps.Stop(true, ParticleSystemStopBehavior.StopEmittingAndClear);
        var main = ps.main;
        main.duration = 0.3f; main.loop = false; main.startLifetime = 0.35f; main.startSpeed = 4f; main.startSize = 0.15f;
        main.stopAction = ParticleSystemStopAction.Destroy;
        var emission = ps.emission;
        emission.rateOverTime = 0;
        emission.SetBursts(new[] { new ParticleSystem.Burst(0, 16) });
        var shape = ps.shape; shape.shapeType = ParticleSystemShapeType.Sphere; shape.radius = 0.1f;
        var bits = fxGo.GetComponent<ParticleSystemRenderer>();
        bits.renderMode = ParticleSystemRenderMode.Mesh;
        bits.mesh = Resources.GetBuiltinResource<Mesh>("Cube.fbx");
        var white = Paint("White", Color.white); // PlayerLook colors the player's
        bits.sharedMaterial = white;
        var fx = PrefabUtility.SaveAsPrefabAsset(fxGo, Dir + "HitEffect.prefab");
        Object.DestroyImmediate(fxGo);

        var shotGo = GameObject.CreatePrimitive(PrimitiveType.Sphere);
        shotGo.name = "Projectile";
        shotGo.transform.localScale = Vector3.one * 0.4f;
        Object.DestroyImmediate(shotGo.GetComponent<Collider>()); // it looks ahead with a SphereCast instead
        shotGo.GetComponent<Renderer>().sharedMaterial = white;
        shotGo.AddComponent<Projectile>().hitEffect = fx;
        PrefabUtility.SaveAsPrefabAsset(shotGo, Dir + "Projectile.prefab");
        Object.DestroyImmediate(shotGo);
        var shot = AssetDatabase.LoadAssetAtPath<Projectile>(Dir + "Projectile.prefab");

        var playerGo = GameObject.CreatePrimitive(PrimitiveType.Capsule);
        playerGo.name = "Player";
        playerGo.GetComponent<Renderer>().sharedMaterial = white;
        Object.DestroyImmediate(playerGo.GetComponent<Collider>()); // the CharacterController is its collider
        var controller = playerGo.AddComponent<CharacterController>();
        controller.height = 2; controller.radius = 0.5f; controller.center = Vector3.zero;
        playerGo.AddComponent<Player>().projectilePrefab = shot;
        playerGo.AddComponent<PlayerLook>().body = playerGo.GetComponent<Renderer>();
        var nose = GameObject.CreatePrimitive(PrimitiveType.Cube); // which way it faces
        nose.name = "Nose";
        nose.GetComponent<Renderer>().sharedMaterial = white;
        Object.DestroyImmediate(nose.GetComponent<Collider>());
        nose.transform.SetParent(playerGo.transform, false);
        nose.transform.localPosition = new Vector3(0, 0.5f, 0.5f);
        nose.transform.localScale = new Vector3(0.3f, 0.2f, 0.4f);
        PrefabUtility.SaveAsPrefabAsset(playerGo, Dir + "Player.prefab");
        Object.DestroyImmediate(playerGo);
        var player = AssetDatabase.LoadAssetAtPath<Player>(Dir + "Player.prefab");

        var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects, NewSceneMode.Single);
        var camera = Camera.main.transform;
        camera.position = new Vector3(0, 19, -13);
        camera.rotation = Quaternion.Euler(56, 0, 0);

        Block("Floor", new Vector3(0, -0.5f, 0), new Vector3(20, 1, 20), new Color(0.32f, 0.34f, 0.38f));
        var wall = new Color(0.55f, 0.57f, 0.6f);
        Block("Wall North", new Vector3(0, 1, 10.25f), new Vector3(21, 2, 0.5f), wall);
        Block("Wall South", new Vector3(0, 1, -10.25f), new Vector3(21, 2, 0.5f), wall);
        Block("Wall East", new Vector3(10.25f, 1, 0), new Vector3(0.5f, 2, 20), wall);
        Block("Wall West", new Vector3(-10.25f, 1, 0), new Vector3(0.5f, 2, 20), wall);
        var pillar = new Color(0.45f, 0.47f, 0.52f);
        Block("Pillar", new Vector3(-3.5f, 1, -3.5f), new Vector3(1.5f, 2, 1.5f), pillar);
        Block("Pillar", new Vector3(3.5f, 1, 3.5f), new Vector3(1.5f, 2, 1.5f), pillar);
        Block("Pillar", new Vector3(-3.5f, 1, 3.5f), new Vector3(1.5f, 2, 1.5f), pillar);
        Block("Pillar", new Vector3(3.5f, 1, -3.5f), new Vector3(1.5f, 2, 1.5f), pillar);

        new GameObject("Spawner").AddComponent<Spawner>().playerPrefab = player;
        new GameObject("Purr").AddComponent<PurrNet.Cheetah.Unity.PurrRunner>(); // Starts nothing by itself: the menu does

        var canvas = new GameObject("Canvas", typeof(Canvas), typeof(CanvasScaler), typeof(GraphicRaycaster));
        canvas.GetComponent<Canvas>().renderMode = RenderMode.ScreenSpaceOverlay;
        var scaler = canvas.GetComponent<CanvasScaler>();
        scaler.uiScaleMode = CanvasScaler.ScaleMode.ScaleWithScreenSize;
        scaler.referenceResolution = new Vector2(1280, 720);
        var hud = canvas.AddComponent<Hud>();
        hud.scores = Label(canvas.transform, "Scores", new Vector2(0, 1), new Vector2(16, -16), new Vector2(300, 120), TextAnchor.UpperLeft);
        hud.health = Label(canvas.transform, "Health", new Vector2(0, 0), new Vector2(16, 16), new Vector2(400, 30), TextAnchor.LowerLeft);
        hud.status = Label(canvas.transform, "Status", new Vector2(1, 1), new Vector2(-16, -96), new Vector2(420, 60), TextAnchor.UpperRight);
        hud.host = MakeButton(canvas.transform, "Host", new Vector2(-16, -16), new Vector2(100, 32));
        hud.code = MakeField(canvas.transform, new Vector2(-16, -56), new Vector2(180, 32));
        hud.join = MakeButton(canvas.transform, "Join", new Vector2(-204, -56), new Vector2(100, 32));
        EditorSceneManager.SaveScene(scene, Dir + "Arena.unity");
        AssetDatabase.SaveAssets();
    }

    // The tests' own scenes, from the sample's: the arena with a player nobody owns to the right of the host's spawn
    // point. Build Settings list the arena first, as a project that imported the sample and added its scene has them.
    public static void TestScenes()
    {
        var scene = EditorSceneManager.OpenScene(Dir + "Arena.unity", OpenSceneMode.Single);
        var target = (GameObject)PrefabUtility.InstantiatePrefab(AssetDatabase.LoadAssetAtPath<GameObject>(Dir + "Player.prefab"));
        target.name = "Target";
        target.transform.position = new Vector3(-4, 1, -7);
        EditorSceneManager.SaveScene(scene, "Assets/Tests/ArenaTarget.unity", true);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(Dir + "Arena.unity", true), new EditorBuildSettingsScene("Assets/Tests/ArenaTarget.unity", true) };
        AssetDatabase.SaveAssets();
    }

    static void Block(string name, Vector3 at, Vector3 size, Color color)
    {
        var go = GameObject.CreatePrimitive(PrimitiveType.Cube);
        go.name = name;
        go.transform.position = at;
        go.transform.localScale = size;
        go.isStatic = true;
        go.GetComponent<Renderer>().sharedMaterial = Paint(name.Split(' ')[0], color);
    }

    // A material of the sample's own shader: Unity's (Standard, and the primitives' default) are pink in URP
    static Material Paint(string name, Color color)
    {
        var path = Dir + name + ".mat";
        var shader = AssetDatabase.LoadAssetAtPath<Shader>(Dir + "Arena.shader");
        var material = AssetDatabase.LoadAssetAtPath<Material>(path);
        if (material == null) AssetDatabase.CreateAsset(material = new Material(shader), path);
        material.shader = shader;
        material.color = color;
        EditorUtility.SetDirty(material);
        return material;
    }

    static Font Font => Resources.GetBuiltinResource<Font>("LegacyRuntime.ttf");

    static void Rect(GameObject go, Transform parent, Vector2 corner, Vector2 at, Vector2 size)
    {
        go.transform.SetParent(parent, false);
        var rt = go.GetComponent<RectTransform>();
        rt.anchorMin = rt.anchorMax = rt.pivot = corner;
        rt.anchoredPosition = at;
        rt.sizeDelta = size;
    }

    static Text Label(Transform parent, string name, Vector2 corner, Vector2 at, Vector2 size, TextAnchor align)
    {
        var go = new GameObject(name, typeof(RectTransform), typeof(Text));
        Rect(go, parent, corner, at, size);
        var t = go.GetComponent<Text>();
        t.font = Font; t.fontSize = 20; t.alignment = align; t.color = Color.white;
        go.AddComponent<Shadow>();
        return t;
    }

    static Button MakeButton(Transform parent, string label, Vector2 at, Vector2 size)
    {
        var go = new GameObject(label, typeof(RectTransform), typeof(Image), typeof(Button));
        Rect(go, parent, new Vector2(1, 1), at, size);
        go.GetComponent<Image>().color = new Color(0.2f, 0.45f, 0.85f);
        var text = new GameObject("Text", typeof(RectTransform), typeof(Text));
        Fill(text, go.transform);
        var t = text.GetComponent<Text>();
        t.font = Font; t.fontSize = 18; t.alignment = TextAnchor.MiddleCenter; t.color = Color.white; t.text = label;
        return go.GetComponent<Button>();
    }

    static InputField MakeField(Transform parent, Vector2 at, Vector2 size)
    {
        var go = new GameObject("Code", typeof(RectTransform), typeof(Image), typeof(InputField));
        Rect(go, parent, new Vector2(1, 1), at, size);
        var placeholder = new GameObject("Placeholder", typeof(RectTransform), typeof(Text));
        Fill(placeholder, go.transform);
        var p = placeholder.GetComponent<Text>();
        p.font = Font; p.fontSize = 18; p.fontStyle = FontStyle.Italic; p.color = new Color(0, 0, 0, 0.45f); p.text = "Room code";
        p.alignment = TextAnchor.MiddleLeft;
        var text = new GameObject("Text", typeof(RectTransform), typeof(Text));
        Fill(text, go.transform);
        var t = text.GetComponent<Text>();
        t.font = Font; t.fontSize = 18; t.color = Color.black; t.alignment = TextAnchor.MiddleLeft; t.supportRichText = false;
        var field = go.GetComponent<InputField>();
        field.textComponent = t;
        field.placeholder = p;
        return field;
    }

    static void Fill(GameObject go, Transform parent)
    {
        go.transform.SetParent(parent, false);
        var rt = go.GetComponent<RectTransform>();
        rt.anchorMin = Vector2.zero; rt.anchorMax = Vector2.one;
        rt.offsetMin = new Vector2(8, 2); rt.offsetMax = new Vector2(-8, -2);
    }
}
