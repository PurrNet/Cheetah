// The file of a prefab or a scene saved before a simulated class's code took a component is without it, and the
// build, which reads the files, refuses it. The editor's build finds each such file, has Unity save it with what its
// classes require, and builds again; a batch run's refuses it.
//
// Unity adds what a class requires as the class is added, and refuses to take it away, so no call of Unity's makes
// such a file: each test saves a whole one, and takes the required script out of the file's text, as an older
// project's file has it.

using System.Collections;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Editor;
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

namespace Identities.EditorTests
{
    public class RequirementTests
    {
        static string Project => PurrSettings.ProjectFolder;

        static string HealthGuid => AssetDatabase.AssetPathToGUID("Assets/Game/Health.cs");

        static string TextOf(string path) => File.ReadAllText(Path.Combine(Project, path));

        // Takes the one script of `type` out of the text of the prefab or scene at `path`, and off its object's
        // list, and has Unity read the file again
        static void Without(string path, System.Type type)
        {
            var guid = AssetDatabase.AssetPathToGUID($"Assets/Game/{type.Name}.cs");
            Assert.IsNotEmpty(guid, $"{type.Name} is a script of the game");
            var file = Path.Combine(Project, path);
            var text = File.ReadAllText(file).Replace("\r\n", "\n");
            // A file of Unity's is documents, each from a line "--- !u!<kind> &<id>" on
            var its = Regex.Split(text, @"(?m)^(?=--- )").Where(document => document.Contains($"guid: {guid}")).ToArray();
            Assert.AreEqual(1, its.Length, $"{path} has one {type.Name}:\n{text}");
            var id = Regex.Match(its[0], @"^--- !u!114 &(-?\d+)").Groups[1].Value;
            var rest = text.Replace(its[0], "");
            // Its object lists it, or, where its object is a nested prefab's, the nesting lists it as added
            var listed = $"  - component: {{fileID: {id}}}\n";
            var added = new Regex(@"    - targetCorrespondingSourceObject: \{[^}\n]*\}\n      insertIndex: -?\d+\n      addedObject: \{fileID: " + Regex.Escape(id) + @"\}\n");
            if (rest.Contains(listed)) rest = rest.Replace(listed, "");
            else
            {
                Assert.IsTrue(added.IsMatch(rest), $"{path} lists its {type.Name}:\n{text}");
                rest = added.Replace(rest, "");
            }
            File.WriteAllText(file, rest);
            LogAssert.ignoreFailingMessages = true; // Whatever this Unity says of such a file as it reads it
            AssetDatabase.ImportAsset(path, ImportAssetOptions.ForceUpdate);
            LogAssert.ignoreFailingMessages = false;
            StringAssert.DoesNotContain(guid, TextOf(path), "the file is without it, as one saved before the requirement");
        }

        static void OneIsMissing(string asset, string path)
        {
            var missing = PurrRequirements.Find();
            Assert.AreEqual(1, missing.Count, string.Join("\n", missing));
            Assert.AreEqual(asset, missing[0].asset);
            Assert.AreEqual(path, missing[0].path);
            Assert.AreEqual(typeof(Health), missing[0].needs);
            Assert.AreEqual(typeof(Poisoned), missing[0].by);
        }

        [Test, Timeout(900000)]
        public void APrefabMadeBeforeARequirementIsRefusedByTheBuildFoundAndRepaired()
        {
            const string path = "Assets/Lacking.prefab";
            var root = new GameObject("Lacking");
            var head = new GameObject("Head");
            head.transform.SetParent(root.transform, false);
            head.AddComponent<Poisoned>();
            Assert.IsNotNull(head.GetComponent<Health>(), "Unity adds what a simulated class requires as the class is added");
            try
            {
                PrefabUtility.SaveAsPrefabAsset(root, path);
                CollectionAssert.IsEmpty(PurrRequirements.Find(), "a prefab saved whole lacks nothing");
                Without(path, typeof(Health));
                // For the run's report: what Unity does of itself with such a file as it loads it. Its file is what
                // the build reads, and stays as it is either way.
                var loaded = AssetDatabase.LoadAssetAtPath<GameObject>(path).transform.Find("Head").GetComponent<Health>() != null;
                Debug.Log($"[measured] a prefab whose file lacks a required component, loaded by Unity {Application.unityVersion}: " +
                    (loaded ? "has it in memory (Unity adds it as it loads, and the file stays without it)" : "is without it in memory too"));
                OneIsMissing(path, "Lacking/Head");
                // The build refuses the prefab, at the prefab, and its error says what adds the component: a batch
                // run holds the project to the files it has
                LogAssert.Expect(LogType.Error, new Regex(@"^purr: Assets/Lacking\.prefab: error: .*Poisoned, which needs .*Health on the same object"));
                Assert.IsFalse(PurrBuild.Now(), "a prefab whose file is without what its class requires fails the build");
                var error = PurrBuild.Messages.FirstOrDefault(m => m.error);
                Assert.AreEqual(path, error.file, error.text);
                StringAssert.Contains("Open the project in the Unity editor to add it, then commit the prefabs and scenes it saves", error.text);
                StringAssert.DoesNotContain(HealthGuid, TextOf(path), "and nothing was written");

                Assert.AreEqual(1, PurrRequirements.Add());
                StringAssert.Contains(HealthGuid, TextOf(path), "the prefab's file has it now");
                var repaired = AssetDatabase.LoadAssetAtPath<GameObject>(path).transform.Find("Head");
                Assert.AreEqual(1, repaired.GetComponents<Health>().Length, "once");
                Assert.AreEqual(1, repaired.GetComponents<Poisoned>().Length);
                CollectionAssert.IsEmpty(PurrRequirements.Find());
                Assert.AreEqual(0, PurrRequirements.Add(), "nothing is added twice");
                Assert.IsTrue(PurrBuild.Now(), "repaired, it builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            }
            finally
            {
                Object.DestroyImmediate(root);
                AssetDatabase.DeleteAsset(path);
            }
            Assert.IsTrue(PurrBuild.Now(), "without it, it builds again: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // A prefab and a closed scene that lack a component, built as the editor builds: the files get it, the game
        // builds, and nothing is said of it
        [Test, Timeout(900000)]
        public void TheEditorsBuildAddsWhatIsMissingAndBuildsAgain()
        {
            const string prefab = "Assets/LackingBuilt.prefab", scene = "Assets/LackingBuilt.unity";
            PurrBuild.AsEditor = true;
            try
            {
                LackingPrefab(prefab);
                LackingScene(scene);
                Assert.AreEqual(2, PurrRequirements.Find().Count);
                Assert.IsTrue(PurrBuild.Now(), string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
                CollectionAssert.IsEmpty(PurrBuild.Messages.Where(m => m.error));
                StringAssert.Contains(HealthGuid, TextOf(prefab));
                StringAssert.Contains(HealthGuid, TextOf(scene));
            }
            finally
            {
                PurrBuild.AsEditor = false;
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                AssetDatabase.DeleteAsset(scene);
                AssetDatabase.DeleteAsset(prefab);
            }
        }

        // Play pressed before the editor has built: the build Play makes adds what is missing, and Play starts
        [UnityTest, Timeout(900000)]
        public IEnumerator PlayAddsWhatIsMissingAndStarts()
        {
            const string prefab = "Assets/LackingPlayed.prefab", scene = "Assets/LackingPlayed.unity";
            // The C# an earlier test's build wrote is loaded first, and what this one's writes after it: a load of the
            // scripts ends what a test knows
            Assert.IsTrue(PurrBuild.Now(), string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            if (HintTests.Compiling) yield return new WaitForDomainReload();
            EditorApplication.LockReloadAssemblies();
            var enabled = EditorSettings.enterPlayModeOptionsEnabled;
            var options = EditorSettings.enterPlayModeOptions;
            EditorSettings.enterPlayModeOptionsEnabled = true;
            EditorSettings.enterPlayModeOptions = EnterPlayModeOptions.DisableDomainReload | EnterPlayModeOptions.DisableSceneReload;
            PurrBuild.AsEditor = true;
            try
            {
                LackingPrefab(prefab);
                LackingScene(scene);
                yield return new EnterPlayMode();
                Assert.IsTrue(EditorApplication.isPlaying);
                Assert.IsFalse(PurrBuild.HasErrors, string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
                StringAssert.Contains(HealthGuid, TextOf(prefab));
                StringAssert.Contains(HealthGuid, TextOf(scene));
                Assert.AreEqual(1, SceneManager.sceneCount, "the scene that wasn't open isn't in Play");
                yield return new ExitPlayMode();
            }
            finally
            {
                PurrBuild.AsEditor = false;
                EditorSettings.enterPlayModeOptions = options;
                EditorSettings.enterPlayModeOptionsEnabled = enabled;
                if (!EditorApplication.isPlaying) EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                AssetDatabase.DeleteAsset(scene);
                AssetDatabase.DeleteAsset(prefab);
                EditorApplication.UnlockReloadAssemblies();
            }
        }

        [Test]
        public void APrefabNestedInAnotherIsRepairedInItsOwnFileAlone()
        {
            const string inner = "Assets/LackingInner.prefab", outer = "Assets/LackingOuter.prefab", saved = "Assets/LackingSaved.prefab";
            var sick = new GameObject("Sick");
            sick.AddComponent<Poisoned>();
            var around = new GameObject("Around");
            try
            {
                var innerAsset = PrefabUtility.SaveAsPrefabAsset(sick, inner);
                var nested = (GameObject)PrefabUtility.InstantiatePrefab(innerAsset);
                nested.transform.SetParent(around.transform, false);
                PrefabUtility.SaveAsPrefabAsset(around, outer);
                Without(inner, typeof(Health));
                // The nested prefab's own file lacks it, and the one around it is not asked twice. Unity names a
                // prefab's root after its file.
                OneIsMissing(inner, "LackingInner");
                // What the editor's command stands on: a prefab around one whose file lacks, saved meanwhile, is
                // written without what the nested one lacks, whatever its loaded objects have. Were it given the
                // component as an addition of its own, the nested prefab's repair would make that a second one, and
                // the command would have to save the nested files first.
                Assert.IsTrue(AssetDatabase.CopyAsset(outer, saved));
                var contents = PrefabUtility.LoadPrefabContents(saved);
                var nestedOne = contents.transform.Find("LackingInner");
                Assert.AreEqual(1, nestedOne.GetComponents<Poisoned>().Length);
                Debug.Log($"[measured] the loaded object of a prefab nested in another, whose own file lacks a required component, Unity {Application.unityVersion}: " +
                    (nestedOne.GetComponent<Health>() != null ? "has it in memory" : "is without it in memory too"));
                PrefabUtility.SaveAsPrefabAsset(contents, saved);
                PrefabUtility.UnloadPrefabContents(contents);
                StringAssert.DoesNotContain(HealthGuid, TextOf(saved), $"Unity {Application.unityVersion} writes a prefab around a lacking one without the component");
                AssetDatabase.DeleteAsset(saved);
                OneIsMissing(inner, "LackingInner");
                var outerBefore = TextOf(outer);
                Assert.AreEqual(1, PurrRequirements.Add());
                StringAssert.Contains(HealthGuid, TextOf(inner));
                Assert.AreEqual(outerBefore, TextOf(outer), "the prefab around it is left as it was");
                Assert.AreEqual(1, AssetDatabase.LoadAssetAtPath<GameObject>(outer).transform.Find("LackingInner").GetComponents<Health>().Length, "and has it from the one nested in it");
                CollectionAssert.IsEmpty(PurrRequirements.Find());
            }
            finally
            {
                Object.DestroyImmediate(around);
                Object.DestroyImmediate(sick);
                AssetDatabase.DeleteAsset(saved);
                AssetDatabase.DeleteAsset(outer);
                AssetDatabase.DeleteAsset(inner);
            }
        }

        // A class added to an object of a prefab nested in another (as a variant adds one to its base's object) is
        // written in the file that added it, and so is what it requires: the nested prefab's own object has neither
        [Test, Timeout(900000)]
        public void AClassAddedToANestedPrefabsObjectIsRepairedInTheFileThatAddedIt()
        {
            const string plain = "Assets/LackingPlain.prefab", around = "Assets/LackingAround.prefab";
            var body = new GameObject("Body");
            new GameObject("Arm").transform.SetParent(body.transform, false);
            var outer = new GameObject("Around");
            try
            {
                var plainAsset = PrefabUtility.SaveAsPrefabAsset(body, plain);
                var nested = (GameObject)PrefabUtility.InstantiatePrefab(plainAsset);
                nested.transform.SetParent(outer.transform, false);
                nested.transform.Find("Arm").gameObject.AddComponent<Poisoned>();
                PrefabUtility.SaveAsPrefabAsset(outer, around);
                CollectionAssert.IsEmpty(PurrRequirements.Find(), "saved whole, it lacks nothing");
                Without(around, typeof(Health));
                StringAssert.Contains(AssetDatabase.AssetPathToGUID("Assets/Game/Poisoned.cs"), TextOf(around), "the class is written in the file that added it");
                OneIsMissing(around, "LackingPlain/Arm");
                LogAssert.Expect(LogType.Error, new Regex(@"^purr: Assets/LackingAround\.prefab: error: .*Poisoned, which needs .*Health on the same object"));
                Assert.IsFalse(PurrBuild.Now(), "the build refuses it as it refuses a prefab's own object");

                var plainBefore = TextOf(plain);
                Assert.AreEqual(1, PurrRequirements.Add());
                StringAssert.Contains(HealthGuid, TextOf(around), "the file that added the class has what it requires");
                Assert.AreEqual(plainBefore, TextOf(plain), "the nested prefab's own file is as it was");
                var arm = AssetDatabase.LoadAssetAtPath<GameObject>(around).transform.Find("LackingPlain/Arm");
                Assert.AreEqual(1, arm.GetComponents<Health>().Length, "once");
                Assert.AreEqual(1, arm.GetComponents<Poisoned>().Length);
                Assert.IsNull(AssetDatabase.LoadAssetAtPath<GameObject>(plain).transform.Find("Arm").GetComponent<Health>());
                CollectionAssert.IsEmpty(PurrRequirements.Find());
                Assert.AreEqual(0, PurrRequirements.Add(), "nothing is added twice");
                Assert.IsTrue(PurrBuild.Now(), "repaired, it builds: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
            }
            finally
            {
                Object.DestroyImmediate(outer);
                Object.DestroyImmediate(body);
                AssetDatabase.DeleteAsset(around);
                AssetDatabase.DeleteAsset(plain);
            }
            Assert.IsTrue(PurrBuild.Now(), "without it, it builds again: " + string.Join("\n", PurrBuild.Messages.Select(m => m.text)));
        }

        // A prefab whose file lacks what its class requires
        static void LackingPrefab(string path)
        {
            var sick = new GameObject("Sick");
            sick.AddComponent<Poisoned>();
            PrefabUtility.SaveAsPrefabAsset(sick, path);
            Object.DestroyImmediate(sick);
            Without(path, typeof(Health));
        }

        // A scene that lacks what one of its objects' classes requires, saved and closed
        static void LackingScene(string path)
        {
            var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            new GameObject("Sick").AddComponent<Poisoned>();
            Assert.IsTrue(EditorSceneManager.SaveScene(scene, path));
            EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
            Without(path, typeof(Health));
        }

        [Test]
        public void ASceneThatIsNotOpenIsOpenedSavedAndClosedAgain()
        {
            const string path = "Assets/LackingClosed.unity";
            try
            {
                LackingScene(path);
                OneIsMissing(path, "Sick");
                var open = SceneManager.sceneCount;
                var active = SceneManager.GetActiveScene();
                Assert.AreEqual(1, PurrRequirements.Add());
                StringAssert.Contains(HealthGuid, TextOf(path), "the scene's file has it now");
                Assert.AreEqual(open, SceneManager.sceneCount, "the scene is closed again");
                Assert.AreEqual(active, SceneManager.GetActiveScene(), "and the one that was being worked on still is");
                CollectionAssert.IsEmpty(PurrRequirements.Find());
                Assert.AreEqual(0, PurrRequirements.Add(), "nothing is added twice");
            }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                AssetDatabase.DeleteAsset(path);
            }
        }

        [Test]
        public void ASceneThatIsOpenIsSavedAndOneWithChangesIsLeftToItsOwner()
        {
            const string path = "Assets/LackingOpen.unity";
            try
            {
                // Open, and as its file has it: saved where it is
                LackingScene(path);
                var scene = EditorSceneManager.OpenScene(path, OpenSceneMode.Single);
                Debug.Log($"[measured] a scene whose file lacks a required component, opened by Unity {Application.unityVersion}: " +
                    (scene.GetRootGameObjects().Single(item => item.name == "Sick").GetComponent<Health>() != null ? "has it in memory" : "is without it in memory too") +
                    (scene.isDirty ? ", and counts as changed" : ", and counts as unchanged"));
                Assert.IsFalse(scene.isDirty, "a scene just opened has no changes of its owner's");
                OneIsMissing(path, "Sick");
                Assert.AreEqual(1, PurrRequirements.Add());
                StringAssert.Contains(HealthGuid, TextOf(path), "the scene's file has it now");
                Assert.IsTrue(scene.IsValid() && scene.isLoaded, "and the scene is still open");
                Assert.IsFalse(scene.isDirty);
                Assert.AreEqual(1, scene.GetRootGameObjects().Single(item => item.name == "Sick").GetComponents<Health>().Length);

                // Open with changes that aren't saved: its objects get what they lack, and its file is its owner's to write
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                Without(path, typeof(Health));
                scene = EditorSceneManager.OpenScene(path, OpenSceneMode.Single);
                new GameObject("Unsaved");
                EditorSceneManager.MarkSceneDirty(scene);
                Assert.IsTrue(scene.isDirty);
                OneIsMissing(path, "Sick");
                Assert.AreEqual(0, PurrRequirements.Add(), "nothing is written");
                StringAssert.DoesNotContain(HealthGuid, TextOf(path), "its file isn't written");
                StringAssert.DoesNotContain("Unsaved", TextOf(path));
                Assert.IsTrue(scene.isDirty);
                Assert.AreEqual(1, scene.GetRootGameObjects().Single(item => item.name == "Sick").GetComponents<Health>().Length, "the open object has it");
                OneIsMissing(path, "Sick");
                Assert.IsTrue(EditorSceneManager.SaveScene(scene), "saved by its owner");
                StringAssert.Contains(HealthGuid, TextOf(path));
                StringAssert.Contains("Unsaved", TextOf(path));
                CollectionAssert.IsEmpty(PurrRequirements.Find());
            }
            finally
            {
                EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                AssetDatabase.DeleteAsset(path);
            }
        }
    }
}
