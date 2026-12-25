// What the editor's export of a level's tilemaps and composites costs (PurrShapes2D):
// a scene of three levels of 1,000 tiles each, as the Box2D package's tilemap bench has them (packages/box2d/test/
// tilemaps.purr: 125 columns of 8, 6, 8 or 10 tiles standing on y = 0, five columns a step, so its top is terraces), one a tilemap alone, one merged by a
// CompositeCollider2D into Polygons and one into Outlines. Made and saved here, then closed, as a build finds a scene
// that isn't open. Five rounds of: the first export of the three (no export there yet: the scene opened beside the
// others, each tilemap processed, its shapes asked and written, the scene closed), then an export with nothing
// changed (what every build pays: the hash of what the scene depends on, and each export's .txt and date looked at),
// then AssetDatabase.GetDependencies of the scene alone, and with the hash of each dependency, ten times each. The
// least and the median of each are logged as `[measured]` lines; nothing is checked of the times, which are the
// machine's. The exports are left in Library/PurrMeasured, which the bench's polygons and outlines were taken from.

using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.Tilemaps;
using Debug = UnityEngine.Debug;

namespace Yard2D.EditorTests
{
    public class TilemapExportMeasured
    {
        const string ScenePath = "Assets/Scenes/Measured1000.unity";
        const string TilePath = "Assets/Tiles/Ground.asset";
        const string Folder = "Library/PurrMeasured";
        const int Rounds = 5;

        // The column heights of the bench's level, five columns a step: 125 columns, 1,000 tiles
        static int Height(int column) => new[] { 8, 6, 8, 10 }[column / 5 % 4];

        static int CountTiles(Tilemap tilemap)
        {
            var count = 0;
            foreach (var at in tilemap.cellBounds.allPositionsWithin) count += tilemap.HasTile(at) ? 1 : 0;
            return count;
        }

        [TearDown]
        public void TheSceneGoes()
        {
            AssetDatabase.DeleteAsset(ScenePath);
        }

        [Test]
        public void ExportingAThousandTilesMeasured()
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            var tile = AssetDatabase.LoadAssetAtPath<Tile>(TilePath); // (after the new scene, which unloads what nothing holds)
            Assert.IsNotNull(tile, "the project has its tile (Assets/Editor/TilemapSetup2D.cs)");
            var colliders = new List<Collider2D>();
            foreach (var (name, x, type) in new[] { ("Tiles", 0f, (CompositeCollider2D.GeometryType?)null),
                                                    ("Polygons", 200f, CompositeCollider2D.GeometryType.Polygons),
                                                    ("Outlines", 400f, CompositeCollider2D.GeometryType.Outlines) })
            {
                var grid = new GameObject(name, typeof(Grid));
                SceneManager.MoveGameObjectToScene(grid, scene);
                grid.transform.localPosition = new Vector3(x, 0, 0);
                var map = new GameObject(name + "Tilemap");
                map.transform.SetParent(grid.transform, false);
                var tilemap = map.AddComponent<Tilemap>();
                var count = 0;
                for (var column = 0; column < 125; column++)
                {
                    for (var y = 0; y < Height(column); y++, count++) tilemap.SetTile(new Vector3Int(column, y, 0), tile);
                }
                Assert.AreEqual(1000, count, "a level of 1,000 tiles");
                Assert.AreEqual(1000, CountTiles(tilemap), "the tilemap has its 1,000 tiles");
                var collider = map.AddComponent<TilemapCollider2D>();
                if (type is CompositeCollider2D.GeometryType geometry)
                {
                    map.AddComponent<Rigidbody2D>().bodyType = RigidbodyType2D.Static;
                    var composite = map.AddComponent<CompositeCollider2D>();
                    composite.geometryType = geometry;
                    collider.compositeOperation = Collider2D.CompositeOperation.Merge;
                    colliders.Add(composite);
                }
                else colliders.Add(collider);
            }
            Assert.IsTrue(EditorSceneManager.SaveScene(scene, ScenePath), "the scene is saved");
            var guid = AssetDatabase.AssetPathToGUID(ScenePath);
            var ids = colliders.Select(c => unchecked((long)GlobalObjectId.GetGlobalObjectIdSlow(c).targetObjectId)).ToList();
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single); // ...and closed, as a build finds it
            var wanted = new Dictionary<string, List<long>> { [guid] = ids };

            var first = new List<double>();
            var unchanged = new List<double>();
            for (var round = 0; round < Rounds; round++)
            {
                if (Directory.Exists(Folder)) Directory.Delete(Folder, true);
                Directory.CreateDirectory(Folder);
                var clock = Stopwatch.StartNew();
                Assert.AreEqual(3, PurrShapes2D.Export(Folder, wanted), "the three levels are exported");
                first.Add(clock.Elapsed.TotalMilliseconds);
                clock.Restart();
                Assert.AreEqual(0, PurrShapes2D.Export(Folder, wanted), "nothing is exported again where nothing changed");
                unchanged.Add(clock.Elapsed.TotalMilliseconds);
            }

            var dependencies = new List<double>();
            var hashed = new List<double>();
            var found = 0;
            for (var round = 0; round < 10; round++)
            {
                var clock = Stopwatch.StartNew();
                found = AssetDatabase.GetDependencies(ScenePath, true).Length;
                dependencies.Add(clock.Elapsed.TotalMilliseconds);
                clock.Restart();
                var hash = new Hash128();
                foreach (var dependency in AssetDatabase.GetDependencies(ScenePath, true))
                    hash.Append(AssetDatabase.GetAssetDependencyHash(dependency).ToString());
                hashed.Add(clock.Elapsed.TotalMilliseconds);
            }

            static string Of(List<double> ms)
            {
                var sorted = ms.OrderBy(m => m).ToList();
                return $"least {sorted[0]:F2} ms, median {sorted[sorted.Count / 2]:F2} ms of {sorted.Count}";
            }
            Debug.Log($"[measured] Export of three 1000-tile levels, first: {Of(first)}");
            Debug.Log($"[measured] Export of three 1000-tile levels, nothing changed: {Of(unchanged)}");
            Debug.Log($"[measured] AssetDatabase.GetDependencies of the scene ({found} assets): {Of(dependencies)}; with each one's GetAssetDependencyHash: {Of(hashed)}");
            for (var i = 0; i < ids.Count; i++)
            {
                var file = Path.Combine(Folder, $"{guid}_{ids[i]}.shapes2d");
                var lines = File.ReadAllLines(file).Skip(1).Where(l => l.Length > 0).ToList();
                var points = lines.Sum(l => int.Parse(l.Split(' ')[2]));
                Debug.Log($"[measured] Export of {new[] { "Tiles", "Polygons", "Outlines" }[i]}: {lines.Count} shapes, {points} points, {new FileInfo(file).Length} bytes, {file}");
            }
        }
    }
}
