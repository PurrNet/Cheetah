// What purr made of the 2D physics project as Unity built it: the project's
// Physics 2D gravity and bounce threshold as the match's, the Box2D package in the build with no
// line of purr.packages and Box3D not, and what the simulation can't carry yet said of the object that has it, in the
// Console, at its scene.

using System;
using System.Collections;
using System.Globalization;
using System.IO;
using System.Linq;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;
using UnityEngine.Tilemaps;

namespace Yard2D.EditorTests
{
    public class ProjectTests
    {
        static string Project => PurrSettings.ProjectFolder;

        // A build that changed nothing says nothing of the assets (purr: "nothing changed since the last build"), and
        // the run that built the game before these tests started was such a build's last: the scene is touched so this
        // one bakes it again, and says what it says of it
        [OneTimeSetUp]
        public void TheGameIsBuiltFromTheScene()
        {
            File.SetLastWriteTimeUtc(Path.Combine(Project, "Assets/Scenes/Physics2D.unity"), DateTime.UtcNow);
            Assert.IsTrue(PurrBuild.Now(), "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // The project's own settings, as purr wrote them for the match: gravity 12 down and
        // a bounce threshold of 2
        [Test]
        public void TheProjectsGravityIsTheMatchs()
        {
            var said = File.ReadAllText(Path.Combine(Project, "Library/Purr/UnityProject.purr"));
            StringAssert.DoesNotContain("tickRate", said, "the match's rate is the runner's, and not Fixed Timestep");
            StringAssert.Contains("physics.gravity = float2(0, -12);", said, "ProjectSettings/Physics2DSettings.asset's Gravity");
            StringAssert.Contains("physics.bounceSpeed = 2;", said, "ProjectSettings/Physics2DSettings.asset's Bounce Threshold");
            StringAssert.DoesNotContain("Box3D", said, "a project of 2D physics alone has no 3D settings");
        }

        // Box2D is the simulation's 2D physics, which purr adds to a Unity project's build by itself: the project lists
        // no package, and the schedule has Box2D's step and the systems of its Unity glue, and nothing of Box3D's, which
        // a project with no Rigidbody doesn't need
        [Test]
        public void Box2DIsInTheBuildWithNoLineOfPurrPackages()
        {
            Assert.IsFalse(File.Exists(Path.Combine(Project, "Assets/purr.packages")), "the build wrote no purr.packages");
            Assert.IsTrue(PurrSchedule.Now(), "purr gives the schedule:\n" + PurrSchedule.Text);
            StringAssert.Contains("Box2D.Simulate", PurrSchedule.Text);
            StringAssert.Contains("Box2D.FollowTransform", PurrSchedule.Text);
            StringAssert.DoesNotContain("Box3D.", PurrSchedule.Text);
        }

        // The one-way platform and wall (Use One Way Grouping and Rotational Offset too), the polygons, the edges and the
        // bouncy material are baked as Unity has them: the build says nothing of any
        [Test]
        public void NothingIsLeftOutOfTheSimulation() => SaysOnlyWhatItHasTo("the build has nothing else to say");

        // All it says is of one box in the Sizes2D scene, which Auto Tiling makes as wide as its sprite and whose class sizes
        // colliders, and of the states of the Looks2D and the Hitboxes2D scene's that have no clip and leave their bones as
        // they were
        static void SaysOnlyWhatItHasTo(string what)
        {
            what += ":\n" + string.Join("\n", PurrBuild.Messages.Select(m => m.text));
            Assert.AreEqual(3, PurrBuild.Messages.Count, what);
            Assert.IsTrue(PurrBuild.Messages.Any(m => m.text.Contains("ShapedTile (\"ShapedTile\") has a BoxCollider2D with Auto Tiling whose size your code uses, ")), what);
            Assert.AreEqual(2, PurrBuild.Messages.Count(m => m.text.Contains("Off has Write Defaults off in the state Still, ")), what);
        }

        // A checkout or a copy gives a file a new date and the same content. Unity goes by the content, so nothing is
        // exported again for it, and purr by the dates: what was exported before them all isn't called old for it, in
        // this build or any after
        [Test]
        public void AnAnimatorsFilesWithNewDatesAreNoChange()
        {
            var exports = Directory.GetFiles(Path.Combine(Project, "Library/Purr/animators"), "*.json");
            Assert.IsNotEmpty(exports, "the Swings2D scene's PurrAnimator has its controller and its clip exported");
            var texts = exports.Select(File.ReadAllText).ToArray();
            foreach (var export in exports) File.SetLastWriteTimeUtc(export, DateTime.UtcNow.AddHours(-2));
            foreach (var name in new[] { "Figure.controller", "Swing.anim", "FigureModel.prefab" })
            {
                foreach (var file in new[] { name, name + ".meta" })
                    File.SetLastWriteTimeUtc(Path.Combine(Project, "Assets/Swings", file), DateTime.UtcNow.AddHours(-1));
            }
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            SaysOnlyWhatItHasTo("nothing is said of their dates");
            CollectionAssert.AreEqual(texts, exports.Select(File.ReadAllText).ToArray(), "what was exported is as it was");
        }

        // A tile's Collider Type is in no file purr reads, only in the shapes the editor exports of the scenes and prefabs
        // that have the tile: the game is built again for it all the same, so Play has the level as it's shown
        [Test]
        public void ATilesChangedColliderOwesABuild()
        {
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            Assert.IsFalse(PurrBuild.Stale(), "nothing changed since");
            var before = Shapes();
            Ground(Tile.ColliderType.None);
            Assert.IsTrue(PurrBuild.Stale(), "the tile has no collider now");
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            Assert.IsFalse(PurrBuild.Stale(), "the build has it");
            Assert.Less(Shapes(), before, "the tiles' shapes are gone");
            Assert.AreEqual(UnitysShapes(), Shapes(), "the levels have the shapes Unity's own colliders have");
        }

        // ...which Play makes as it's pressed, opening the levels that aren't open for it: a match may go to them. (No
        // local outlives the wait for Play, which may load the scripts)
        [UnityTest]
        public IEnumerator PlayStartsWithATilesColliderAsItIs()
        {
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            Assert.IsTrue(PurrBuild.Now(), "the game builds");
            Ground(Tile.ColliderType.None);
            SessionState.SetInt(UnitysKey, UnitysShapes());
            Assert.Greater(Shapes(), SessionState.GetInt(UnitysKey, -1), "nothing is exported for it before Play");
            yield return new EnterPlayMode();
            Assert.IsTrue(EditorApplication.isPlaying, "the editor entered Play");
            Assert.AreEqual(SessionState.GetInt(UnitysKey, -1), Shapes(), "Play started with the shapes Unity's own colliders have");
        }

        [UnityTearDown]
        public IEnumerator TheTileIsAsItWas()
        {
            if (EditorApplication.isPlaying) yield return new ExitPlayMode();
            if (AssetDatabase.LoadAssetAtPath<Tile>(GroundPath).colliderType == Tile.ColliderType.Grid) yield break;
            Ground(Tile.ColliderType.Grid);
            Assert.IsTrue(PurrBuild.Now(), "put back, it builds");
        }

        // The tile of every tilemap in the project's scenes and prefabs, whose Collider Type is Grid
        const string GroundPath = "Assets/Tiles/Ground.asset";

        static void Ground(Tile.ColliderType type)
        {
            var tile = AssetDatabase.LoadAssetAtPath<Tile>(GroundPath);
            tile.colliderType = type;
            EditorUtility.SetDirty(tile);
            AssetDatabase.SaveAssets();
        }

        // Those the last build asked for: a Library that was another checkout's keeps the exports of colliders that are gone,
        // which no build reads
        static string[] Exports() => File.ReadAllLines(Path.Combine(Project, "Library/Purr/meshes/wanted.txt")).Where(line => line.EndsWith(" shapes2d"))
            .Select(line => line.Split(' ')).Select(asked => Path.Combine(Project, $"Library/Purr/meshes/{asked[0]}_{asked[1]}.shapes2d")).ToArray();

        // How many shapes the project's tilemaps and composites are exported with
        static int Shapes() => Exports().Sum(file => File.ReadAllLines(file).Length - 1);

        const string UnitysKey = "Yard2D.UnitysShapes";

        // How many shapes Unity's own colliders have that those exports are of, their scenes opened as they are, and an
        // instance made of each prefab, its tiles as they are now, as in Play. With no
        // collider on the tile that's none, but in 2022.3: Unity 6 saved these scenes, and 2022.3 doesn't read which
        // colliders it had their composites merge (m_CompositeOperation). They merge nothing there and keep the shapes in
        // the scene's file, in Play too, so the match has them
        static int UnitysShapes()
        {
            var count = 0;
            foreach (var exports in Exports().Select(file => Path.GetFileNameWithoutExtension(file).Split('_')).GroupBy(name => name[0]))
            {
                var ids = exports.Select(name => long.Parse(name[1], CultureInfo.InvariantCulture)).ToList();
                var path = AssetDatabase.GUIDToAssetPath(exports.Key);
                var prefab = AssetDatabase.LoadAssetAtPath<GameObject>(path);
                var loaded = SceneManager.GetSceneByPath(path).isLoaded;
                var scene = prefab != null ? EditorSceneManager.NewPreviewScene() : EditorSceneManager.OpenScene(path, OpenSceneMode.Additive);
                if (prefab != null)
                {
                    foreach (var tiles in ((GameObject)PrefabUtility.InstantiatePrefab(prefab, scene)).GetComponentsInChildren<Tilemap>(true)) tiles.RefreshAllTiles();
                }
                var colliders = scene.GetRootGameObjects().SelectMany(root => root.GetComponentsInChildren<Collider2D>(true)).ToList();
                foreach (var map in colliders.OfType<TilemapCollider2D>()) map.ProcessTilemapChanges(); // (a composite merges what these have)
                foreach (var c in colliders)
                {
                    if (!ids.Contains(prefab != null ? PurrShapes2D.IdInPrefab(c) : PurrShapes2D.IdInScene(c))) continue;
                    var on = c.enabled;
                    c.enabled = true; // One that's off has no shapes to count, and is exported all the same
                    if (c is TilemapCollider2D off && !on) off.ProcessTilemapChanges();
                    count += c.shapeCount;
                    c.enabled = on;
                }
                if (prefab != null) EditorSceneManager.ClosePreviewScene(scene);
                else if (!loaded) EditorSceneManager.CloseScene(scene, true);
            }
            return count;
        }
    }
}
