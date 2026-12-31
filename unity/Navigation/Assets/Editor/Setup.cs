using System.Collections.Generic;
using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using Unity.AI.Navigation;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.AI;

// How the project's prefab, scenes and NavMeshes were made. Run again in a batch editor and commit what it writes:
//   node unity/tests/run.mjs --project unity/Navigation --setup --editor <Unity executable> --purr <purr> --purrnet <PurrNet> --work <folder>
public static class Setup
{
    const string Baked = "Assets/NavMeshes";
    const int Questions = 100;

    public static void Make()
    {
        foreach (var folder in new[] { "Assets/Prefabs", "Assets/Scenes", Baked }) System.IO.Directory.CreateDirectory(folder);
        AssetDatabase.Refresh();
        var large = Settings();
        var island = MakeIsland();

        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        Runner();
        // The level, neither at the origin nor square to it, so what's baked is moved as the object is
        var level = new GameObject("Level");
        level.transform.SetPositionAndRotation(new Vector3(6, 1, -4), Quaternion.Euler(0, 25, 0));
        Ground(level.transform, 40, 7);
        Bake(level, 0, "Level");
        Bake(level, large, "LevelLarge");
        var asker = new GameObject("Asker").AddComponent<Asker>();
        asker.islandPrefab = island;
        asker.islandAt = new Vector3(100, 5, 40);
        asker.islandTurned = 70;
        Ask(asker, level.transform);
        const string path = "Assets/Scenes/Navigation.unity";
        EditorSceneManager.SaveScene(scene, path);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(path, true) };
        MakeOlder();
        MakeAgents();
        MakeObstacles();
        MakeLinks();
        AssetDatabase.SaveAssets();
    }

    // The fourth area, Mud, costs five times the ground, and a second agent type, Large, is wide. The ID of that one
    static int Settings()
    {
        var settings = new SerializedObject(AssetDatabase.LoadAllAssetsAtPath("ProjectSettings/NavMeshAreas.asset")[0]);
        var mud = settings.FindProperty("areas").GetArrayElementAtIndex(3);
        mud.FindPropertyRelative("name").stringValue = "Mud";
        mud.FindPropertyRelative("cost").floatValue = 5;
        settings.ApplyModifiedPropertiesWithoutUndo();
        if (NavMesh.GetSettingsCount() > 1) return NavMesh.GetSettingsByIndex(1).agentTypeID;
        var made = NavMesh.CreateSettings();
        settings.Update();
        var all = settings.FindProperty("m_Settings");
        var last = all.GetArrayElementAtIndex(all.arraySize - 1);
        last.FindPropertyRelative("agentRadius").floatValue = 1.5f;
        last.FindPropertyRelative("agentClimb").floatValue = 0.9f;
        settings.FindProperty("m_SettingNames").GetArrayElementAtIndex(all.arraySize - 1).stringValue = "Large";
        settings.ApplyModifiedPropertiesWithoutUndo();
        return made.agentTypeID;
    }

    static void Box(Transform under, string name, Vector3 at, Vector3 size, Quaternion turned, int area = 0)
    {
        var box = GameObject.CreatePrimitive(PrimitiveType.Cube);
        box.name = name;
        box.transform.SetParent(under, false);
        box.transform.localPosition = at;
        box.transform.localRotation = turned;
        box.transform.localScale = size;
        if (area == 0) return;
        var modifier = box.AddComponent<NavMeshModifier>();
        modifier.overrideArea = true;
        modifier.area = area;
    }

    // Ground with walls about it, a pool of mud, and a deck up a ramp
    static void Ground(Transform under, float size, int seed)
    {
        Box(under, "Ground", new Vector3(0, -0.5f, 0), new Vector3(size, 1, size), Quaternion.identity);
        Box(under, "Mud", new Vector3(-6, -0.45f, 4), new Vector3(12, 1, 9), Quaternion.identity, 3);
        Box(under, "Ramp", new Vector3(9, 1, -8), new Vector3(4, 0.3f, 9), Quaternion.Euler(-15, 0, 0));
        Box(under, "Deck", new Vector3(9, 2.1f, -0.7f), new Vector3(7, 0.3f, 6), Quaternion.identity);
        var random = new System.Random(seed);
        float Next(float least, float most) => least + (float)random.NextDouble() * (most - least);
        for (var i = 0; i < size; i++)
            Box(under, "Wall", new Vector3(Next(-size, size) / 2, 1, Next(-size, size) / 2), new Vector3(Next(2, 6), 3, 0.6f), Quaternion.Euler(0, Next(0, 180), 0));
    }

    static void Bake(GameObject on, int agentType, string name)
    {
        var surface = on.AddComponent<NavMeshSurface>();
        surface.agentTypeID = agentType;
        surface.collectObjects = CollectObjects.Children;
        surface.useGeometry = NavMeshCollectGeometry.PhysicsColliders;
        surface.BuildNavMesh();
        AssetDatabase.CreateAsset(surface.navMeshData, $"{Baked}/{name}.asset");
    }

    static Island MakeIsland()
    {
        var made = new GameObject("Island");
        made.AddComponent<Island>();
        Box(made.transform, "Ground", new Vector3(0, -0.5f, 0), new Vector3(10, 1, 10), Quaternion.identity);
        Box(made.transform, "Rock", new Vector3(0, 0.5f, 0), new Vector3(1, 3, 4), Quaternion.identity);
        // Shown only: what's walked is baked, and nothing here is of the match's physics
        Bake(made, 0, "Island");
        foreach (var collider in made.GetComponentsInChildren<Collider>()) Object.DestroyImmediate(collider);
        var prefab = PrefabUtility.SaveAsPrefabAsset(made, "Assets/Prefabs/Island.prefab");
        Object.DestroyImmediate(made);
        return prefab.GetComponent<Island>();
    }

    // Places over the level, some of them in a wall, off the edge or above the ground
    static void Ask(Asker asker, Transform level)
    {
        var random = new System.Random(3);
        Vector3 Place() => level.TransformPoint(new Vector3((float)random.NextDouble() * 38 - 19, (float)random.NextDouble() * 2.5f, (float)random.NextDouble() * 38 - 19));
        for (var i = 0; i < Questions; i++)
        {
            // On the ground of the first agent type, for Unity's questions to be asked from the same place
            Vector3 a = Place(), b = Place();
            if (!NavMesh.SamplePosition(a, out var near, 5, NavMesh.AllAreas) || !NavMesh.SamplePosition(b, out var far, 5, NavMesh.AllAreas)) continue;
            asker.from.Add(near.position);
            asker.to.Add(far.position);
        }
    }

    // A scene the older Navigation window baked, whose NavMesh is the scene's and no object's
    static void MakeOlder()
    {
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        Runner();
        var ground = new GameObject("Ground");
        ground.transform.position = new Vector3(-8, 0, 3);
        Ground(ground.transform, 24, 11);
#pragma warning disable CS0618 // The older window's own, which Unity says are obsolete
        foreach (var part in ground.GetComponentsInChildren<Transform>())
            GameObjectUtility.SetStaticEditorFlags(part.gameObject, StaticEditorFlags.NavigationStatic);
        var asker = new GameObject("Asker").AddComponent<Asker>();
        const string path = "Assets/Scenes/Older.unity";
        EditorSceneManager.SaveScene(scene, path);
        UnityEditor.AI.NavMeshBuilder.BuildNavMesh();
#pragma warning restore CS0618
        Ask(asker, ground.transform);
        EditorSceneManager.SaveScene(scene, path);
    }

    // Two that walk by a PurrNavMeshAgent: one over a level like the first scene's, up its ramp, through the mud and round
    // the walls, and one on a raft whose ground code makes. And two pairs sent past each other, each on ground of their own: two
    // that matter the same, and two of which one matters more
    static void MakeAgents()
    {
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        Runner();
        var level = new GameObject("Level");
        level.transform.SetPositionAndRotation(new Vector3(6, 1, -4), Quaternion.Euler(0, 25, 0));
        Ground(level.transform, 40, 7);
        Bake(level, 0, "Agents");
        Vector3 On(float x, float y, float z) => NavMesh.SamplePosition(level.transform.TransformPoint(new Vector3(x, y, z)), out var near, 5, NavMesh.AllAreas) ? near.position : throw new System.Exception($"no ground at {x}, {y}, {z}");
        Walk("Walker", On(-16, 0, -16), On(9, 2.3f, -0.7f), On(-6, 0, 4), On(16, 0, 16), On(-16, 0, 14));
        Float("Raft", 200).rises = 0.5f;
        Walk("Rider", new Vector3(195, 3, 0), new Vector3(205, 3, 2), new Vector3(196, 3, -2));
        Meet(300, "Left", "Right");
        Meet(400, "First", "Second").avoidancePriority = 10;
        EditorSceneManager.SaveScene(scene, "Assets/Scenes/Agents.unity");
    }

    // Three rooms of a house, each with a doorway in the wall across it and someone sent through that, past a crate that's
    // scenery: the first two doorways have a door, whose obstacle carves, and the third an obstacle its code makes
    public static void MakeObstacles()
    {
        var crate = Crate("Crate", null, Vector3.zero);
        crate.GetComponent<NavMeshObstacle>().carving = false; // (its code turns it on)
        var prefab = PrefabUtility.SaveAsPrefabAsset(crate, "Assets/Prefabs/Crate.prefab");
        Object.DestroyImmediate(crate);

        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        Runner();
        var house = new GameObject("House");
        house.transform.SetPositionAndRotation(new Vector3(3, 0.5f, 2), Quaternion.Euler(0, 30, 0));
        for (var i = 0; i < 3; i++)
        {
            Box(house.transform, "Floor", new Vector3(0, -0.5f, i * 12), new Vector3(24, 1, 8), Quaternion.identity);
            foreach (var side in new[] { -2.75f, 2.75f }) Box(house.transform, "Wall", new Vector3(0, 1, i * 12 + side), new Vector3(0.4f, 3, 2.5f), Quaternion.identity);
        }
        Bake(house, 0, "House");
        for (var i = 0; i < 3; i++)
        {
            var name = new[] { "Guard", "Asking", "Waiting" }[i];
            Crate(name + "'s crate", house.transform, new Vector3(5, 1, i * 12));
            if (i < 2) Door(name + "'s door", house.transform, new Vector3(0, 0, i * 12));
            else
            {
                var barrier = new GameObject(name + "'s barrier").AddComponent<Barrier>();
                barrier.transform.SetParent(house.transform, false);
                barrier.transform.localPosition = new Vector3(0, 1, i * 12);
                barrier.cratePrefab = prefab;
            }
            Vector3 On(float x) => house.transform.TransformPoint(new Vector3(x, 0, i * 12));
            var agent = Capsule(name, On(-8));
            agent.autoRepath = i == 0;
            var guard = agent.gameObject.AddComponent<Guard>();
            guard.goal = On(9);
            guard.looks = i == 1;
            if (i > 0) continue;
            var shield = new GameObject("Shield").AddComponent<NavMeshObstacle>(); // (what one carries isn't in one's own way)
            shield.transform.SetParent(agent.transform, false);
            shield.transform.localPosition = new Vector3(0, 0, 1.5f);
        }
        EditorSceneManager.SaveScene(scene, "Assets/Scenes/Obstacles.unity");
    }

    // Five lanes of a yard, each two floors with a gap between them and someone to cross it: by themselves, in a leap, over the
    // two links of one bridge, and over Unity's older kind of link. And a cliff, whose NavMesh was baked with a link down it
    public static void MakeLinks()
    {
        const float lane = 12;
        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        Runner();
        var yard = new GameObject("Yard");
        yard.transform.SetPositionAndRotation(new Vector3(3, 0.5f, 2), Quaternion.Euler(0, 30, 0));
        for (var i = 0; i < 5; i++)
        {
            foreach (var side in new[] { -7, 7 }) Box(yard.transform, "Floor", new Vector3(side, -0.5f, i * lane), new Vector3(10, 1, 6), Quaternion.identity);
        }
        Bake(yard, 0, "Yard");
        Vector3 On(int i, float x) => yard.transform.TransformPoint(new Vector3(x, 0, i * lane));
        NavMeshLink Link(GameObject on, int i, float width)
        {
            var link = on.AddComponent<NavMeshLink>();
            link.startPoint = on.transform.InverseTransformPoint(On(i, -2.8f));
            link.endPoint = on.transform.InverseTransformPoint(On(i, 2.8f));
            link.width = width;
            return link;
        }
        Transform Under(string name, Vector3 at)
        {
            var made = new GameObject(name).transform;
            made.SetParent(yard.transform, false);
            made.position = at;
            return made;
        }
        Guard Sent(string name, Vector3 at, Vector3 goal)
        {
            var guard = Capsule(name, at).gameObject.AddComponent<Guard>();
            guard.goal = goal;
            return guard;
        }
        Link(Under("Plank", On(0, 0)).gameObject, 0, 0);
        Sent("Crosser", On(0, -9), On(0, 9));
        Link(Under("Ledge", On(1, 0)).gameObject, 1, 2);
        var leaper = Capsule("Leaper", On(1, -9));
        leaper.autoTraverseOffMeshLink = false;
        leaper.gameObject.AddComponent<Leaper>().goal = On(1, 9);
        var bridge = Under("Bridge", On(2, 0)).gameObject.AddComponent<Bridge>();
        bridge.link = Link(bridge.gameObject, 2, 0);
        bridge.other = Link(bridge.gameObject, 3, 1);
        Sent("Walker", On(2, -9), On(2, 9));
        Sent("Second", On(3, -9), On(3, 9));
#pragma warning disable CS0618 // Unity's older component, which scenes still have
        var older = Under("Older", On(4, 0)).gameObject.AddComponent<OffMeshLink>();
        older.startTransform = Under("From", On(4, -2.8f));
        older.endTransform = Under("To", On(4, 2.8f));
#pragma warning restore CS0618
        Sent("Oldtimer", On(4, -9), On(4, 9));

        var cliff = new GameObject("Cliff");
        cliff.transform.position = new Vector3(100, 1, 0);
        Box(cliff.transform, "Top", new Vector3(-5, 0.5f, 0), new Vector3(10, 5, 6), Quaternion.identity);
        Box(cliff.transform, "Bottom", new Vector3(5, -0.5f, 0), new Vector3(10, 1, 6), Quaternion.identity);
        var sources = new List<NavMeshBuildSource>();
        foreach (Transform box in cliff.transform)
            sources.Add(new NavMeshBuildSource { shape = NavMeshBuildSourceShape.Box, size = Vector3.one, transform = Matrix4x4.TRS(box.localPosition, box.localRotation, box.localScale), generateLinks = true });
        var falls = NavMesh.GetSettingsByID(0);
        falls.ledgeDropHeight = 4;
        var baked = NavMeshBuilder.BuildNavMeshData(falls, sources, new Bounds(Vector3.zero, new Vector3(40, 20, 40)), Vector3.zero, Quaternion.identity);
        AssetDatabase.CreateAsset(baked, $"{Baked}/Cliff.asset");
        var surface = cliff.AddComponent<NavMeshSurface>();
        surface.navMeshData = baked;
        Sent("Faller", new Vector3(93, 4, 0), new Vector3(107, 1, 0));
        Sent("Climber", new Vector3(107, 1, 2), new Vector3(93, 4, 2));
        EditorSceneManager.SaveScene(scene, "Assets/Scenes/Links.unity");
    }

    static GameObject Block(string name, Transform under, Vector3 at, Vector3 size)
    {
        var block = GameObject.CreatePrimitive(PrimitiveType.Cube);
        Object.DestroyImmediate(block.GetComponent<Collider>());
        block.name = name;
        block.transform.SetParent(under, false);
        block.transform.localPosition = at;
        block.transform.localScale = size;
        block.AddComponent<NavMeshObstacle>().carving = true; // (as large as the cube, as Unity fits one)
        return block;
    }

    static GameObject Crate(string name, Transform under, Vector3 at) => Block(name, under, at, new Vector3(2, 2, 2));

    static void Door(string name, Transform under, Vector3 at)
    {
        var door = new GameObject(name).AddComponent<Door>();
        door.transform.SetParent(under, false);
        door.transform.localPosition = at;
        door.blocks = Block("Blocks", door.transform, Vector3.up, new Vector3(0.4f, 2, 3.2f)).GetComponent<NavMeshObstacle>();
    }

    static Raft Float(string name, float x)
    {
        var raft = new GameObject(name).AddComponent<Raft>();
        raft.transform.position = new Vector3(x, 3, 0);
        return raft;
    }

    static PurrNavMeshAgent Meet(float x, string one, string other)
    {
        Float("Jetty of " + one, x);
        Vector3 left = new Vector3(x - 5, 3, 0), right = new Vector3(x + 5, 3, 0);
        Walk(other, right, left);
        return Walk(one, left, right);
    }

    static PurrNavMeshAgent Walk(string name, Vector3 at, params Vector3[] goals)
    {
        var agent = Capsule(name, at);
        agent.gameObject.AddComponent<Walker>().goals.AddRange(goals);
        return agent;
    }

    static PurrNavMeshAgent Capsule(string name, Vector3 at)
    {
        var walker = GameObject.CreatePrimitive(PrimitiveType.Capsule);
        Object.DestroyImmediate(walker.GetComponent<Collider>());
        walker.name = name;
        walker.transform.position = at + Vector3.up;
        var agent = walker.AddComponent<PurrNavMeshAgent>();
        agent.baseOffset = 1;
        agent.angularSpeed = 360;
        return agent;
    }

    // Its match starts as Play does
    static void Runner()
    {
        var runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.tickRate = 60;
        runner.arguments = "--start";
    }
}
