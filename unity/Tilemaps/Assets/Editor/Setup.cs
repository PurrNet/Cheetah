using PurrNet.Cheetah;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.Tilemaps;
using Directory = System.IO.Directory;
using File = System.IO.File;

// How the project's sprites, tiles, prefab and scene were made. Run again in a batch editor and commit what it writes:
//   node unity/tests/run.mjs --project unity/Tilemaps --setup --editor <Unity executable> --purr <purr> --purrnet <PurrNet> --work <folder>
public static class Setup
{
    const string Prefab = "Assets/Prefabs/Raft.prefab";
    static readonly string[] Names = { "Block", "Slope", "Red", "Gold", "Fence", "Air" }; // A field's tiles, in order

    public static void Make()
    {
        foreach (var folder in new[] { "Assets/Sprites", "Assets/Tiles", "Assets/Prefabs", "Assets/Scenes" }) Directory.CreateDirectory(folder);
        AssetDatabase.Refresh();
        Drawn("Block", (x, y) => true);
        Drawn("Slope", (x, y) => y <= x);
        Drawn("Post", (x, y) => x >= 24 && x < 40);
        Drawn("Rail", (x, y) => y >= 16 && y < 32);
        AssetDatabase.Refresh();

        var block = Tiled<Tile>("Block", "Block", Tile.ColliderType.Grid);
        var slope = Tiled<Tile>("Slope", "Slope", Tile.ColliderType.Sprite);
        slope.flags = TileFlags.None;
        var red = Tiled<Tile>("Red", "Slope", Tile.ColliderType.Sprite);
        red.color = new Color(1, 0.25f, 0.25f);
        red.transform = Matrix4x4.TRS(Vector3.zero, Quaternion.Euler(0, 0, 90), Vector3.one);
        red.flags = TileFlags.LockAll;
        var gold = Tiled<OreTile>("Gold", "Block", Tile.ColliderType.Grid);
        gold.hardness = 5;
        gold.leaves = slope;
        var fence = Asset<FenceTile>("Fence");
        fence.post = Sprite("Post");
        fence.rail = Sprite("Rail");
        var air = Asset<Tile>("Air"); // With no sprite, which collides with nothing
        air.colliderType = Tile.ColliderType.Sprite;
        foreach (var one in new Object[] { block, slope, red, gold, fence, air }) EditorUtility.SetDirty(one);
        AssetDatabase.SaveAssets();
        var tiles = new TileBase[] { block, slope, red, gold, fence, air };

        // A raft four tiles wide and two deep, whose body is the match's
        var raft = new GameObject("Raft").AddComponent<PurrRigidbody2D>();
        var deck = Map("Deck", raft.transform, GridLayout.CellLayout.Rectangle);
        for (var x = -2; x < 2; x++)
            for (var y = -1; y < 1; y++) deck.SetTile(new Vector3Int(x, y, 0), block);
        raft.gameObject.AddComponent<Raft>().map = deck;
        var prefab = PrefabUtility.SaveAsPrefabAsset(raft.gameObject, Prefab);
        Object.DestroyImmediate(raft.gameObject);

        var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
        // (A new scene lets go of the assets that nothing in it has)
        for (var i = 0; i < tiles.Length; i++) tiles[i] = AssetDatabase.LoadAssetAtPath<TileBase>($"Assets/Tiles/{Names[i]}.asset");
        prefab = AssetDatabase.LoadAssetAtPath<GameObject>(Prefab);
        var runner = new GameObject("Purr").AddComponent<PurrRunner>();
        runner.tickRate = 50;
        runner.arguments = "--start";
        // Five maps the match changes, each with one beside it, 60 meters down, whose physics is Unity's
        foreach (var own in new[] { false, true })
        {
            Field("Rectangle", 0, own, tiles, GridLayout.CellLayout.Rectangle).transform.parent.rotation = Quaternion.Euler(0, 0, 15);
            Field("Hexagon", 60, own, tiles, GridLayout.CellLayout.Hexagon);
            Field("Isometric", 120, own, tiles, GridLayout.CellLayout.Isometric);
            Merged(Field("Merged", 180, own, tiles, GridLayout.CellLayout.Rectangle), CompositeCollider2D.GeometryType.Polygons);
            Merged(Field("Outlined", 240, own, tiles, GridLayout.CellLayout.Rectangle), CompositeCollider2D.GeometryType.Outlines);
        }
        // Ground of two rows of tiles, whose top is at 0, with a crate on it
        var ground = Map("Ground", new GameObject("Ground's grid").transform, GridLayout.CellLayout.Rectangle);
        ground.transform.parent.position = new Vector3(0, 60, 0);
        for (var x = -6; x < 6; x++)
            for (var y = -2; y < 0; y++) ground.SetTile(new Vector3Int(x, y, 0), tiles[x == 4 ? 3 : 0]);
        Fielded(ground, tiles);
        var crate = new GameObject("Crate");
        crate.transform.position = new Vector3(0.5f, 60.55f, 0);
        crate.AddComponent<BoxCollider2D>().size = new Vector2(0.9f, 0.9f);
        crate.AddComponent<PurrRigidbody2D>();
        var dock = new GameObject("Dock").AddComponent<Dock>();
        dock.raftPrefab = prefab;
        const string path = "Assets/Scenes/Tilemaps.unity";
        foreach (var root in scene.GetRootGameObjects())
            foreach (var map in root.GetComponentsInChildren<Tilemap>())
                if (map.GetUsedTilesCount() == 0) throw new System.InvalidOperationException($"{map.name} has no tiles");
        EditorSceneManager.SaveScene(scene, path);
        EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(path, true) };
        AssetDatabase.SaveAssets();
    }

    static T Asset<T>(string name) where T : TileBase
    {
        var path = $"Assets/Tiles/{name}.asset";
        var made = AssetDatabase.LoadAssetAtPath<T>(path);
        if (made != null) return made;
        AssetDatabase.CreateAsset(ScriptableObject.CreateInstance<T>(), path);
        return AssetDatabase.LoadAssetAtPath<T>(path);
    }

    static T Tiled<T>(string name, string sprite, Tile.ColliderType collider) where T : Tile
    {
        var tile = Asset<T>(name);
        tile.sprite = Sprite(sprite);
        tile.colliderType = collider;
        return tile;
    }

    static Sprite Sprite(string name) => AssetDatabase.LoadAssetAtPath<Sprite>($"Assets/Sprites/{name}.png");

    // A sprite a meter across, white where it's said
    static void Drawn(string name, System.Func<int, int, bool> on)
    {
        const int side = 64;
        var path = $"Assets/Sprites/{name}.png";
        if (!File.Exists(path))
        {
            var texture = new Texture2D(side, side, TextureFormat.RGBA32, false);
            for (var y = 0; y < side; y++)
                for (var x = 0; x < side; x++) texture.SetPixel(x, y, on(x, y) ? Color.white : Color.clear);
            File.WriteAllBytes(path, texture.EncodeToPNG());
            Object.DestroyImmediate(texture);
            AssetDatabase.ImportAsset(path);
        }
        var importer = (TextureImporter)AssetImporter.GetAtPath(path);
        importer.textureType = TextureImporterType.Sprite;
        importer.spriteImportMode = SpriteImportMode.Single;
        importer.spritePixelsPerUnit = side;
        importer.filterMode = FilterMode.Point;
        importer.textureCompression = TextureImporterCompression.Uncompressed;
        importer.SaveAndReimport();
    }

    static Tilemap Map(string name, Transform under, GridLayout.CellLayout layout)
    {
        var grid = under.gameObject.AddComponent<Grid>();
        grid.cellLayout = layout;
        grid.cellSize = layout == GridLayout.CellLayout.Isometric ? new Vector3(1, 0.5f, 1) : new Vector3(1, 1, 0);
        var map = new GameObject(name).AddComponent<Tilemap>();
        map.transform.SetParent(under, false);
        map.gameObject.AddComponent<TilemapRenderer>();
        map.gameObject.AddComponent<TilemapCollider2D>();
        return map;
    }

    static void Fielded(Tilemap map, TileBase[] tiles)
    {
        var field = map.gameObject.AddComponent<Field>();
        field.map = map;
        field.tiles = tiles;
    }

    static Tilemap Field(string name, float x, bool unitys, TileBase[] tiles, GridLayout.CellLayout layout)
    {
        if (unitys) name = "Unity's " + name;
        var grid = new GameObject(name + " grid");
        grid.transform.position = new Vector3(x, unitys ? -60 : 0, 0);
        var map = Map(name, grid.transform, layout);
        for (var i = 0; i < 40; i++) map.SetTile(new Vector3Int(i * 7 % 24 - 12, i * 5 % 16 - 8, 0), tiles[i % tiles.Length]);
        map.SetTransformMatrix(new Vector3Int(-12, -8, 0), Matrix4x4.Rotate(Quaternion.Euler(0, 0, 180)));
        map.SetColor(new Vector3Int(-5, -3, 0), Color.green);
        if (unitys) grid.AddComponent<UnityOnlyPhysics>();
        else Fielded(map, tiles);
        return map;
    }

    static void Merged(Tilemap map, CompositeCollider2D.GeometryType geometry)
    {
        map.gameObject.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
        map.gameObject.AddComponent<CompositeCollider2D>().geometryType = geometry;
        map.GetComponent<TilemapCollider2D>().compositeOperation = Collider2D.CompositeOperation.Merge;
    }
}
