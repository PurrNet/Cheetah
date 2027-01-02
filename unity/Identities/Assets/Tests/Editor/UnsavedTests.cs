// Play builds the scenes as the editor shows them: a scene with changes that aren't saved is built from a copy the
// editor writes of it before the build (Library/Purr/unsaved), which goes once the scene is saved or closed. So are the
// project's settings. A prefab's changes in Prefab Mode that aren't saved are said, and played as the prefab is saved, as
// Unity plays its own instances of it.

using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using PurrNet.Cheetah.Unity;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class UnsavedTests
    {
        const string ArenaScene = "Assets/Scenes/Arena.unity";   // In Build Settings: the Turner's Spinner turns 90
        const string MarketScene = "Assets/Scenes/Market.unity"; // In none: the Shed is a Stall prefab's, of stock 7
        const string StallPrefab = "Assets/Prefabs/Stall.prefab";

        static string Project => PurrSettings.ProjectFolder;
        static string Copies => Path.Combine(Project, "Library", "Purr", "unsaved");
        static string CopyOf(string path) => Path.Combine(Copies, path);

        // What the build baked of an asset (a scene, a prefab, or the untitled scene's copy)
        static string Baked(string path) => File.ReadAllText(Path.Combine(PurrLibrary.BuildFolder, "prefabs", path + ".tprefab"));

        // The value an entity's component has in a baked text, by the entity's name (or the asset's root, for null)
        static string Value(string baked, string entity, string component, string field)
        {
            var at = entity == null ? 0 : baked.IndexOf($"entity {entity} //", System.StringComparison.Ordinal);
            Assert.GreaterOrEqual(at, 0, $"the bake has {entity}:\n{baked}");
            var found = new Regex($@"\b{Regex.Escape(component)} \{{[^}}\n]*\b{field} = ([^,}} ]+)").Match(baked, at);
            Assert.IsTrue(found.Success, $"the bake has {component}.{field} after {entity ?? "its start"}:\n{baked}");
            return found.Groups[1].Value;
        }

        static void Set(Object target, string field, System.Action<SerializedProperty> to)
        {
            var saved = new SerializedObject(target);
            to(saved.FindProperty(field));
            saved.ApplyModifiedProperties(); // As the Inspector does
            // ...which in the editor marks the scene (or Prefab Mode's) changed too; in a batch run's test Unity hasn't
            // yet, so it is marked here as the Inspector's change has it
            var scene = target is Component component ? component.gameObject.scene : default;
            if (!scene.IsValid() || scene.isDirty) return;
            Debug.Log($"[measured] a SerializedObject's change applied in a batch run's test, on Unity {Application.unityVersion}: its scene isn't marked changed at once (marked by the test)");
            EditorSceneManager.MarkSceneDirty(scene);
        }

        static void Builds()
        {
            PurrBuild.ForPlay();
            Assert.IsFalse(PurrBuild.HasErrors, "the game builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        static T On<T>(Scene scene, string name) where T : Component
        {
            var found = scene.GetRootGameObjects().SelectMany(root => root.GetComponentsInChildren<T>(true)).FirstOrDefault(c => c.name == name);
            Assert.IsNotNull(found, $"{scene.path} has {name} with a {typeof(T).Name}");
            return found;
        }

        [Test]
        public void ScenesWithChangesThatArentSavedAreBuiltAsTheEditorShowsThem()
        {
            var arenaBytes = File.ReadAllBytes(Path.Combine(Project, ArenaScene));
            var marketBytes = File.ReadAllBytes(Path.Combine(Project, MarketScene));
            try
            {
                // Nothing changed: nothing is written
                var arena = EditorSceneManager.OpenScene(ArenaScene, OpenSceneMode.Single);
                Assert.IsFalse(arena.isDirty);
                Builds();
                DirectoryAssert.DoesNotExist(Copies, "a build with no scene changed writes no copy");
                Assert.AreEqual("90", Value(Baked(ArenaScene), "Turner", "Identities.Spinner", "turn"));

                // Two scenes changed, one loaded beside the other and in no Build Settings, and neither saved
                var market = EditorSceneManager.OpenScene(MarketScene, OpenSceneMode.Additive);
                Set(On<Spinner>(arena, "Turner"), "turn", p => p.floatValue = 45);
                Set(On<Stall>(market, "Shed"), "stock", p => p.intValue = 9);
                Assert.IsTrue(arena.isDirty && market.isDirty, "the Inspector's change marks a scene changed");
                Builds();
                FileAssert.Exists(CopyOf(ArenaScene));
                FileAssert.Exists(CopyOf(MarketScene));
                Assert.AreEqual("45", Value(Baked(ArenaScene), "Turner", "Identities.Spinner", "turn"), "the build has the change");
                Assert.AreEqual("9", Value(Baked(MarketScene), "Shed", "Identities.Stall", "stock"), "...in a scene in no Build Settings too");
                Assert.IsTrue(arena.isDirty && market.isDirty, "the copy leaves the scenes with their changes unsaved");
                Assert.AreEqual(ArenaScene, arena.path, "...and where they were");
                CollectionAssert.AreEqual(arenaBytes, File.ReadAllBytes(Path.Combine(Project, ArenaScene)), "...and their files as they were");
                Debug.Log($"[measured] EditorSceneManager.SaveScene(scene, path, saveAsCopy: true) on Unity {Application.unityVersion}: the scene stays changed and at its path");
                Assert.IsFalse(PurrBuild.Stale(), "nothing is owed once Play's build is made");

                // Saved: its copy goes at once, and the build is the same
                Assert.IsTrue(EditorSceneManager.SaveScene(arena));
                FileAssert.DoesNotExist(CopyOf(ArenaScene), "a scene saved has no copy");
                FileAssert.Exists(CopyOf(MarketScene));
                Builds();
                Assert.AreEqual("45", Value(Baked(ArenaScene), "Turner", "Identities.Spinner", "turn"), "the build is of the file now");
                Assert.AreEqual("9", Value(Baked(MarketScene), "Shed", "Identities.Stall", "stock"));

                // Closed with its changes left: its copy goes, and the build is of the scene as saved
                EditorSceneManager.CloseScene(market, true);
                FileAssert.DoesNotExist(CopyOf(MarketScene), "a scene closed has no copy");
                DirectoryAssert.DoesNotExist(Copies, "...and the folder goes with its last copy");
                Builds();
                Assert.AreEqual("7", Value(Baked(MarketScene), "Shed", "Identities.Stall", "stock"), "the build is of the scene as saved");
            }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                File.WriteAllBytes(Path.Combine(Project, ArenaScene), arenaBytes);
                File.WriteAllBytes(Path.Combine(Project, MarketScene), marketBytes);
                AssetDatabase.ImportAsset(ArenaScene, ImportAssetOptions.ForceUpdate);
                AssetDatabase.ImportAsset(MarketScene, ImportAssetOptions.ForceUpdate);
            }
            Assert.IsTrue(PurrBuild.Now(), "put back, it builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            Assert.AreEqual("90", Value(Baked(ArenaScene), "Turner", "Identities.Spinner", "turn"));
        }

        // The files purr wrote of the game for Unity to compile and import (Packages/dev.purrnet.cheetah.generated),
        // each by its bytes
        static string Generated()
        {
            var folder = Path.Combine(Project, "Packages", "dev.purrnet.cheetah.generated");
            var files = Directory.GetFiles(folder, "*", SearchOption.AllDirectories).Where(f => !f.EndsWith(".meta")).OrderBy(f => f, System.StringComparer.Ordinal);
            return string.Join("\n", files.Select(f => f.Substring(folder.Length + 1) + " " + Hash128.Compute(File.ReadAllBytes(f))));
        }

        static PurrSchema Built() => PurrSchema.Parse(File.ReadAllText(Path.Combine(PurrLibrary.BuildFolder, "schema.json")));

        // An object given another component makes an entity with components none had together: another game (its
        // hash is another), of the same types. What purr wrote of the game into the project is as it was, so Play
        // has nothing for Unity to import or compile first
        [Test, Timeout(900000)]
        public void AnObjectGivenAnotherComponentLeavesTheGamesCSharpAsItWas()
        {
            try
            {
                var arena = EditorSceneManager.OpenScene(ArenaScene, OpenSceneMode.Single);
                Builds();
                var generated = Generated();
                var game = Built();
                Assert.AreNotEqual(0ul, game.TypesHash, "the build's schema says the hash of the game's types");
                On<Spinner>(arena, "Turner").gameObject.AddComponent<Stall>();
                EditorSceneManager.MarkSceneDirty(arena);
                Builds();
                var changed = Built();
                Assert.AreNotEqual(game.hash, changed.hash, "the Turner, a Spinner and a Stall now, is another game");
                Assert.AreEqual(game.typesHash, changed.typesHash, "...of the same types");
                Assert.AreEqual(generated, Generated(), "...and what purr wrote of the game into the project is as it was");
            }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            }
            Assert.IsTrue(PurrBuild.Now(), "put back, it builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // Each of the project's settings that purr reads, with a field changed as Project Settings does and what the file
        // then has. Unity writes it only as the project is saved
        [TestCase("DynamicsManager", "m_Gravity.y", -33f, "m_Gravity: {x: 0, y: -33, z: 0}")]
        [TestCase("Physics2DSettings", "m_Gravity.y", -33f, "m_Gravity: {x: 0, y: -33}")]
        [TestCase("TagManager", "layers.Array.data[10]", "Ghost", "  - Ghost")]
        [TestCase("InputManager", "m_Axes.Array.data[0].dead", 33f, "    dead: 33")]
        [TestCase("EditorBuildSettings", "m_Scenes.Array.data[0].enabled", false, "  - enabled: 0")]
        [TestCase("NavMeshAreas", "areas.Array.data[3].cost", 33f, "    cost: 33")]
        public void SettingsWithChangesThatArentSavedAreBuiltAsTheEditorHasThem(string name, string field, object value, string written)
        {
            var path = $"ProjectSettings/{name}.asset";
            var file = Path.Combine(Project, path);
            var bytes = File.ReadAllBytes(file);
            var settings = AssetDatabase.LoadAllAssetsAtPath(path)[0];
            var was = new SerializedObject(settings).FindProperty(field).boxedValue;
            try
            {
                Builds();
                FileAssert.DoesNotExist(CopyOf(path), "settings with no change have no copy");
                Set(settings, field, p => p.boxedValue = value);
                Builds();
                StringAssert.Contains(written, File.ReadAllText(CopyOf(path)), "the build is of the change");
                CollectionAssert.AreEqual(bytes, File.ReadAllBytes(file), "...and the file as it was");
                Assert.IsTrue(EditorUtility.IsDirty(settings), "...with the change still to save");
                Assert.IsFalse(PurrBuild.Stale(), "nothing is owed once Play's build is made");
                Set(settings, field, p => p.boxedValue = was);
                Assert.IsTrue(PurrUnsaved.Write(), "changed again, they're copied again");
                StringAssert.DoesNotContain(written, File.ReadAllText(CopyOf(path)));

                // With a scene's changes beside them: Unity saves the settings as it copies the scene
                Set(settings, field, p => p.boxedValue = value);
                EditorSceneManager.MarkSceneDirty(EditorSceneManager.OpenScene(ArenaScene, OpenSceneMode.Single));
                Builds();
                FileAssert.Exists(CopyOf(ArenaScene));
                StringAssert.Contains(written, File.ReadAllText(PurrUnsaved.FileOf(name)));

                // A player's build has them too, as Unity gives them to the player, and the scenes as they're saved
                Set(settings, field, p => p.boxedValue = was);
                Assert.IsTrue(PurrUnsaved.WriteForPlayer());
                FileAssert.DoesNotExist(CopyOf(ArenaScene));
                StringAssert.DoesNotContain(written, File.ReadAllText(CopyOf(path)));

                Set(settings, field, p => p.boxedValue = value);
                AssetDatabase.SaveAssets();
                StringAssert.Contains(written, File.ReadAllText(file));
                DirectoryAssert.DoesNotExist(Copies, "saved, they have no copy");
            }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                Set(settings, field, p => p.boxedValue = was);
                File.WriteAllBytes(file, bytes);
                EditorUtility.ClearDirty(settings);
            }
            Assert.IsTrue(PurrBuild.Now(), "put back, it builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        [Test, Timeout(900000)]
        public void TheUntitledSceneIsBuiltFromItsCopyUntilItIsClosed()
        {
            try
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                new GameObject("Wheel").AddComponent<Spinner>().turn = 30;
                Builds();
                FileAssert.Exists(CopyOf("Untitled.unity"));
                Assert.AreEqual("30", Value(Baked("Untitled.unity"), "Wheel", "Identities.Spinner", "turn"));
                StringAssert.Contains("\"path\": \"\", \"scene\": true", File.ReadAllText(Path.Combine(PurrLibrary.BuildFolder, "unity.json")),
                    "the map has the untitled scene, at Unity's path for it");

                // An object a script makes, built, then destroys: what a script changes may leave the scene unmarked
                // (BuildTests' does, before LiveTests' Play), and the copy follows it all the same
                var cart = new GameObject("Cart");
                cart.AddComponent<Spinner>().turn = 60;
                Builds();
                Assert.AreEqual("60", Value(Baked("Untitled.unity"), "Cart", "Identities.Spinner", "turn"));
                Object.DestroyImmediate(cart);
                Debug.Log($"[measured] an object a script destroys in a batch run's test, on Unity {Application.unityVersion}: the untitled scene is {(EditorSceneManager.GetActiveScene().isDirty ? "" : "not ")}marked changed");
                Builds();
                StringAssert.DoesNotContain("entity Cart //", Baked("Untitled.unity"), "an object destroyed is gone from the copy");
                Assert.AreEqual("30", Value(Baked("Untitled.unity"), "Wheel", "Identities.Spinner", "turn"));

                // Another scene closing leaves it, as a level a build opens for what it exports does: that build reads it after
                EditorSceneManager.CloseScene(EditorSceneManager.OpenScene(MarketScene, OpenSceneMode.Additive), true);
                FileAssert.Exists(CopyOf("Untitled.unity"), "it's still open, so its copy is there");

                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                FileAssert.DoesNotExist(CopyOf("Untitled.unity"), "closed, its copy goes");
            }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            }
            // A new untitled scene's copy is saved once; unchanged, a build after it saves nothing
            Assert.IsFalse(EditorSceneManager.GetActiveScene().isDirty, "a new scene has no changes");
            var saves = 0;
            EditorSceneManager.SceneSavingCallback counted = (scene, path) => saves++;
            EditorSceneManager.sceneSaving += counted;
            try
            {
                Assert.IsTrue(PurrBuild.Now(), "it builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
                Assert.AreEqual(1, saves, "its copy is saved");
                Assert.IsTrue(PurrBuild.Now(), "it builds again: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
                Assert.AreEqual(1, saves, "unchanged, it isn't saved again");
            }
            finally
            {
                EditorSceneManager.sceneSaving -= counted;
            }
            Assert.IsFalse(File.Exists(Path.Combine(PurrLibrary.BuildFolder, "prefabs", "Untitled.unity.tprefab")),
                "an untitled scene of nothing the game has isn't baked");
        }

        [Test]
        public void APrefabsChangesInPrefabModeAreSaidAndPlayedAsItIsSaved()
        {
            var autoSave = EditorSettings.prefabModeAllowAutoSave;
            var stallBytes = File.ReadAllBytes(Path.Combine(Project, StallPrefab));
            PrefabStage stage = null;
            try
            {
                EditorSettings.prefabModeAllowAutoSave = false; // Prefab Mode with Auto Save off, the project's setting
                var market = EditorSceneManager.OpenScene(MarketScene, OpenSceneMode.Single);
                stage = PrefabStageUtility.OpenPrefab(StallPrefab);
                Set(stage.prefabContentsRoot.GetComponent<Stall>(), "stock", p => p.intValue = 11);
                Assert.IsTrue(stage.scene.isDirty, "Prefab Mode has a change");
                CollectionAssert.AreEqual(stallBytes, File.ReadAllBytes(Path.Combine(Project, StallPrefab)), "...that isn't saved");
                var shown = new SerializedObject(On<Stall>(market, "Shed")).FindProperty("stock").intValue;
                Debug.Log($"[measured] a prefab's change in Prefab Mode with Auto Save off, on Unity {Application.unityVersion}: the open scene's instance of it has stock {shown} (the prefab's saved value is 7, Prefab Mode's 11)");
                Assert.AreEqual(7, shown, "Unity's own instance is the prefab as saved, which Play starts from");

                LogAssert.Expect(LogType.Warning, new Regex(@"^purr: Assets/Prefabs/Stall\.prefab has unsaved changes in Prefab Mode, so the match uses the saved prefab\. Save it"));
                Builds();
                Assert.AreEqual("7", Value(Baked(StallPrefab), null, "Identities.Stall", "stock"), "the build has the prefab as saved");
                Assert.AreEqual("7", Value(Baked(MarketScene), "Shed", "Identities.Stall", "stock"), "...and so has its instance in the scene");
                DirectoryAssert.DoesNotExist(Copies, "nothing is copied of a prefab, nor of a scene with no change");
            }
            finally
            {
                if (stage != null) stage.ClearDirtiness(); // Left without saving, and without asking
                StageUtility.GoToMainStage();
                EditorSettings.prefabModeAllowAutoSave = autoSave;
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                if (!File.ReadAllBytes(Path.Combine(Project, StallPrefab)).SequenceEqual(stallBytes))
                {
                    File.WriteAllBytes(Path.Combine(Project, StallPrefab), stallBytes);
                    AssetDatabase.ImportAsset(StallPrefab, ImportAssetOptions.ForceUpdate);
                }
            }
        }
    }
}
